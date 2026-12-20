struct ParametricEQ {
    static constexpr int count=6, hp=0, lp=5;
    static constexpr float defaults[count]={80,100,400,2000,8000,12000};
    static bool cut(int i) { return i==hp || i==lp; }
    enum Shape { Bell, LowShelf, HighShelf };
    struct Settings {
        bool on=false;
        float hz=1000, gain=0, q=1;
        int shape=Bell, stages=1;
    };
    struct Band {
        std::atomic<bool> on{false};
        std::atomic<float> hz{1000}, gain{0}, q{1};
        std::atomic<int> shape{Bell}, stages{1};
        Settings read() const {
            return {on.load(),hz.load(),gain.load(),q.load(),shape.load(),stages.load()};
        }
        void set(Settings s) {
            hz=s.hz; gain=s.gain; q=s.q; shape=s.shape; stages=s.stages; on=s.on;
        }
    } bands[count];

    // The graph and DSP use the same normalized biquads.
    using Coeff=std::array<double,6>;
    static Coeff coefficients(int index,Settings s,double sr,int section) {
        using Factory=dsp::IIR::ArrayCoefficients<double>;
        double f=jlimit(1.,.49*sr,double(s.hz));
        Coeff c;
        if (cut(index)) {
            // Butterworth pole pairs keep the combined cutoff at -3 dB at every slope.
            double q=.5/std::cos(MathConstants<double>::pi*(2*section+1)/(4*s.stages));
            c=index==hp ? Factory::makeHighPass(sr,f,q) : Factory::makeLowPass(sr,f,q);
        } else {
            auto gain=Decibels::decibelsToGain(double(s.gain));
            if (s.shape==LowShelf) c=Factory::makeLowShelf(sr,f,s.q,gain);
            else if (s.shape==HighShelf) c=Factory::makeHighShelf(sr,f,s.q,gain);
            else c=Factory::makePeakFilter(sr,f,s.q,gain);
        }
        const double scale=1/c[3];
        for (auto& v:c) v*=scale;
        return c;
    }
    struct State {
        double x1=0,x2=0,y1=0,y2=0;
        double tick(const Coeff& c,double x) {
            double y=c[0]*x+c[1]*x1+c[2]*x2-c[4]*y1-c[5]*y2;
            x2=x1; x1=x; y2=y1; y1=y;
            return y;
        }
    };
    struct Filter {
        State memory[4][2];
        Settings current;
        bool ready=false;
        void apply(dsp::AudioBlock<float> audio,int index,Settings target,double sr) {
            if (!target.on) { ready=false; return; }
            if (!ready || current.shape!=target.shape || current.stages!=target.stages) {
                *this={};
                current=target;
                ready=true;
            }
            int n=int(audio.getNumSamples());
            for (int start=0;start<n;) {
                bool moving=current.hz!=target.hz || current.gain!=target.gain || current.q!=target.q;
                int end=moving ? jmin(start+16,n) : n;
                if (moving) {
                    float blend=float(1-std::exp(-(end-start)/(.008*sr)));
                    auto approach=[blend](float& x,float goal) {
                        float next=x+blend*(goal-x);
                        x=(next==x || std::abs(next-goal)<.0001f) ? goal : next;
                    };
                    approach(current.hz,target.hz);
                    approach(current.gain,target.gain);
                    approach(current.q,target.q);
                }
                for (int j=0;j<current.stages;++j) {
                    auto c=coefficients(index,current,sr,j);
                    for (int ch=0;ch<2;++ch) {
                        auto* samples=audio.getChannelPointer(ch);
                        for (int k=start;k<end;++k)
                            samples[k]=float(memory[j][ch].tick(c,samples[k]));
                    }
                }
                start=end;
            }
        }
    } filters[count];
    std::atomic<double> sampleRate{48000};
    ParametricEQ() {
        for (int i=0;i<count;++i) {
            bands[i].hz=defaults[i];
            bands[i].on=!cut(i);
        }
    }
    void prepare(double sr) {
        sampleRate=sr;
        for (auto& f:filters) f={};
    }
    void process(dsp::AudioBlock<float> audio,double sr) {
        for (int i=0;i<count;++i) filters[i].apply(audio,i,bands[i].read(),sr);
    }
    void save(XmlElement& block) const {
        block.setAttribute("eqVersion",2);
        for (int i=0;i<count;++i) {
            auto s=bands[i].read();
            if (i==1) {
                block.setAttribute("value",double(s.hz));
                block.setAttribute("extra",double(s.gain));
                block.setAttribute("q",double(s.q));
            }
            auto* x=block.createNewChildElement("Band");
            x->setAttribute("id",i);
            x->setAttribute("active",s.on);
            x->setAttribute("hz",double(s.hz));
            x->setAttribute("gain",double(s.gain));
            x->setAttribute("q",double(s.q));
            x->setAttribute("type",s.shape);
            x->setAttribute("slope",s.stages);
        }
    }
    void load(const XmlElement& block) {
        auto number=[](const XmlElement& x,const char* key,float lo,float hi,float fallback) {
            float v=float(x.getDoubleAttribute(key,fallback));
            return std::isfinite(v) ? jlimit(lo,hi,v) : fallback;
        };
        int version=block.getIntAttribute("eqVersion");
        if (!version) {
            bands[1].hz=number(block,"value",20,20000,1000);
            bands[1].gain=number(block,"extra",-18,18,0);
            bands[1].q=number(block,"q",.1f,12,1);
            return;
        }
        int next=1;
        bool taken[count]{};
        for (auto* x:block.getChildWithTagNameIterator("Band")) {
            int i=x->getIntAttribute("id",-1);
            int type=x->getIntAttribute("type");
            if (version==1) {
                // Preserve supported static bands from the previous 2.2 preview.
                if (type==3) i=hp;
                else if (type==4) i=lp;
                else if (type>=Bell && type<=HighShelf && next<lp) i=next++;
                else continue;
            }
            if (!isPositiveAndBelow(i,count) || taken[i]) continue;
            taken[i]=true;
            Settings s;
            s.on=x->getBoolAttribute("active",true);
            s.hz=number(*x,"hz",20,20000,defaults[i]);
            if (cut(i)) s.stages=jlimit(1,4,x->getIntAttribute("slope",1));
            else {
                s.gain=number(*x,"gain",-18,18,0);
                s.q=number(*x,"q",.1f,12,1);
                s.shape=jlimit(0,int(HighShelf),type);
            }
            bands[i].set(s);
        }
    }
};
