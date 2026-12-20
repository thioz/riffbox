struct EqualizerPanel : Component {
    using EQ=ParametricEQ;
    Editor& owner;
    TextButton expand{"Expand"};
    bool expanded=false;
    Node block;
    int dragging=-1;
    struct Power : ToggleButton {
        void paintButton(Graphics& g,bool over,bool down) override {
            auto c=findColour(ToggleButton::tickColourId);
            g.setColour(getToggleState() || over || down ? c : Colour(0xff8894a3));
            Path ring;
            ring.addCentredArc(12,14,7,7,0,.65f,MathConstants<float>::twoPi-.65f,true);
            g.strokePath(ring,PathStrokeType(1.7f));
            g.drawLine(12,5,12,14,1.8f);
            g.setFont(FontOptions(14.f));
            g.drawText(getButtonText(),25,0,getWidth()-25,getHeight(),Justification::centredLeft);
        }
    };
    struct Strip {
        Power power;
        ComboBox mode;
        Slider frequency,gain,q;
    } strips[EQ::count];
    static Colour colour(int i) {
        constexpr uint32 colours[]={0xff8bc4ef,0xff65d4fc,0xff63e0b0,0xffffbf66,0xfffd869b,0xffbe9aff};
        return Colour(colours[i]);
    }
    EQ::Band& band(int i) const { return block->equalizer->bands[i]; }
    void enable(int i) {
        band(i).on=true;
        strips[i].power.setToggleState(true,dontSendNotification);
        repaint();
    }
    explicit EqualizerPanel(Editor& e) : owner(e) {
        addAndMakeVisible(expand);
        expand.onClick=[this] {
            expanded=!expanded;
            expand.setButtonText(expanded ? "Collapse" : "Expand");
            owner.resized();
        };
        const char* labels[]={"High-pass","Low","Lo Mid","Hi Mid","High","Low-pass"};
        for (int i=0;i<EQ::count;++i) {
            auto& s=strips[i];
            addAndMakeVisible(s.power);
            s.power.setButtonText(labels[i]);
            s.power.setColour(ToggleButton::tickColourId,colour(i));
            s.power.onClick=[this,i] {
                band(i).on=strips[i].power.getToggleState();
                repaint();
            };
            addAndMakeVisible(s.mode);
            if (EQ::cut(i)) s.mode.addItemList({"12 dB/oct","24 dB/oct","36 dB/oct","48 dB/oct"},1);
            else s.mode.addItemList({"Bell","Low shelf","High shelf"},1);
            s.mode.onChange=[this,i] {
                int id=strips[i].mode.getSelectedId();
                if (id<=0 || !block) return;
                if (EQ::cut(i)) band(i).stages=id;
                else band(i).shape=id-1;
                enable(i);
            };
            for (auto* dial : {&s.frequency,&s.gain,&s.q}) {
                if (EQ::cut(i) && dial!=&s.frequency) continue;
                addAndMakeVisible(dial);
                dial->setSliderStyle(Slider::RotaryHorizontalVerticalDrag);
                dial->setColour(Slider::rotarySliderFillColourId,colour(i));
                dial->setTextBoxStyle(Slider::TextBoxBelow,false,62,20);
            }
            s.frequency.setRange(20,20000,1);
            s.frequency.setSkewFactorFromMidPoint(700);
            s.frequency.setDoubleClickReturnValue(true,EQ::defaults[i]);
            s.frequency.onValueChange=[this,i] {
                band(i).hz=float(strips[i].frequency.getValue());
                enable(i);
            };
            if (EQ::cut(i)) {
                s.frequency.setTextValueSuffix(" Hz");
                s.frequency.setTextBoxStyle(Slider::TextBoxBelow,false,90,19);
                continue;
            }
            s.gain.setRange(-18,18,.1);
            s.gain.setDoubleClickReturnValue(true,0);
            s.gain.onValueChange=[this,i] {
                band(i).gain=float(strips[i].gain.getValue());
                enable(i);
            };
            s.q.setRange(.1,12,.01);
            s.q.setSkewFactorFromMidPoint(1);
            s.q.setDoubleClickReturnValue(true,1);
            s.q.onValueChange=[this,i] {
                band(i).q=float(strips[i].q.getValue());
                enable(i);
            };
        }
    }
    void attach(Node next) {
        if (block==next) return;
        block=next;
        dragging=-1;
        if (!block) return;
        for (int i=0;i<EQ::count;++i) {
            auto& s=strips[i];
            auto p=band(i).read();
            s.power.setToggleState(p.on,dontSendNotification);
            s.mode.setSelectedId(EQ::cut(i) ? p.stages : p.shape+1,dontSendNotification);
            s.frequency.setValue(p.hz,dontSendNotification);
            if (!EQ::cut(i)) {
                s.gain.setValue(p.gain,dontSendNotification);
                s.q.setValue(p.q,dontSendNotification);
            }
        }
        repaint();
    }
    int base() const { return getHeight()-134; }
    Rectangle<int> strip(int i) const {
        int edge=122, width=getWidth()-2*edge;
        int x=i==0 ? 0 : edge+width*(i-1)/4;
        int end=i==5 ? getWidth() : edge+width*i/4;
        return {x,base(),end-x,134};
    }
    void resized() override {
        expand.setBounds(getWidth()-142,3,87,26);
        for (int i=0;i<EQ::count;++i) {
            auto area=strip(i).reduced(5,3);
            auto& s=strips[i];
            auto header=area.removeFromTop(28);
            if (EQ::cut(i)) {
                s.power.setBounds(header);
                s.mode.setBounds(area.removeFromBottom(26).reduced(3,0));
                s.frequency.setBounds(area.reduced(0,2));
            } else {
                s.power.setBounds(header.removeFromLeft(76));
                s.mode.setBounds(header.reduced(2,1));
                area.removeFromTop(18);
                int width=area.getWidth()/3;
                s.frequency.setBounds(area.removeFromLeft(width));
                s.gain.setBounds(area.removeFromLeft(width));
                s.q.setBounds(area);
            }
        }
    }
    Rectangle<float> graph() const { return {42,35,float(getWidth()-76),float(base()-58)}; }
    float xAt(float hz) const { return graph().getX()+graph().getWidth()*std::log10(hz/20)/3; }
    float yAt(float db) const { return graph().getCentreY()-db*graph().getHeight()/36; }
    Point<float> point(int i) const {
        auto s=band(i).read();
        return {xAt(s.hz),yAt(EQ::cut(i) ? -3.f : s.gain)};
    }
    int hit(Point<float> pos) const {
        float distance=14;
        int result=-1;
        for (int i=0;i<EQ::count;++i) {
            float d=point(i).getDistanceFrom(pos);
            if (d<distance) { distance=d; result=i; }
        }
        return result;
    }
    void mouseMove(const MouseEvent& e) override {
        setMouseCursor(hit(e.position)>=0 ? MouseCursor::DraggingHandCursor : MouseCursor::NormalCursor);
    }
    void mouseDown(const MouseEvent& e) override { dragging=hit(e.position); }
    void mouseUp(const MouseEvent&) override { dragging=-1; }
    void mouseDrag(const MouseEvent& e) override {
        if (dragging<0) return;
        auto& s=strips[dragging];
        auto area=graph();
        float x=jlimit(0.f,1.f,(e.position.x-area.getX())/area.getWidth());
        s.frequency.setValue(20*std::pow(1000.f,x),sendNotificationSync);
        if (!EQ::cut(dragging))
            s.gain.setValue(36*(area.getCentreY()-e.position.y)/area.getHeight(),sendNotificationSync);
        enable(dragging);
    }
    void mouseWheelMove(const MouseEvent& e,const MouseWheelDetails& wheel) override {
        int i=hit(e.position);
        if (i>=0 && !EQ::cut(i)) {
            auto& q=strips[i].q;
            q.setValue(q.getValue()*std::exp(1.6f*wheel.deltaY),sendNotificationSync);
        }
    }
    void response(Graphics& g) const {
        auto area=graph();
        Graphics::ScopedSaveState save(g);
        g.reduceClipRegion(area.toNearestInt());
        double sr=block->equalizer->sampleRate.load();
        std::array<EQ::Coeff,12> stages;
        int count=0;
        for (int i=0;i<EQ::count;++i) {
            auto s=band(i).read();
            if (s.on) for (int j=0;j<s.stages;++j)
                stages[count++]=EQ::coefficients(i,s,sr,j);
        }
        Path path;
        for (int j=0;j<=640;++j) {
            double hz=20*std::pow(1000.,j/640.);
            auto z=std::polar(1.,-MathConstants<double>::twoPi*jmin(hz,.499*sr)/sr);
            double mag=1;
            for (int k=0;k<count;++k) {
                auto& c=stages[k];
                mag*=std::abs((c[0]+z*(c[1]+z*c[2]))/(1.+z*(c[4]+z*c[5])));
            }
            float x=area.getX()+area.getWidth()*j/640;
            float y=yAt(float(Decibels::gainToDecibels(mag,-90.)));
            if (j==0) path.startNewSubPath(x,y);
            else path.lineTo(x,y);
        }
        g.setColour(Colour(0xff9edbff));
        g.strokePath(path,PathStrokeType(2.f,PathStrokeType::curved));
        path.lineTo(area.getRight(),yAt(0));
        path.lineTo(area.getX(),yAt(0));
        path.closeSubPath();
        g.setColour(Colour(0x355397de));
        g.fillPath(path);
    }
    void paint(Graphics& g) override {
        if (!block) return;
        g.fillAll(Colour(0xff141820));
        g.setColour(Colours::white);
        g.setFont(owner.uiFont(17));
        g.drawText("Parametric EQ",17,0,160,32,Justification::centredLeft);
        g.setColour(Colour(0xffaebcd0));
        g.setFont(owner.uiFont(13));
        g.drawText(block->bypass ? "Block bypassed" : "Drag a point to adjust frequency and gain     /     Scroll for Q",
                   174,0,getWidth()-332,32,Justification::centredRight);
        auto area=graph();
        g.setColour(Colour(0xff0a1018));
        g.fillRect(area);
        for (int db=-18;db<=18;db+=expanded ? 3 : 9) {
            int y=roundToInt(yAt(float(db)));
            g.setColour(Colours::white.withAlpha(db==0 ? .35f : .11f));
            g.drawHorizontalLine(y,area.getX(),area.getRight());
            g.setColour(Colour(0xffb0bfd0));
            g.drawText(String(db),1,y-9,33,18,Justification::centredRight);
        }
        for (int hz : {20,50,100,200,500,1000,2000,5000,10000,20000}) {
            int x=roundToInt(xAt(float(hz)));
            g.setColour(Colours::white.withAlpha(.12f));
            g.drawVerticalLine(x,area.getY(),area.getBottom());
            g.setColour(Colour(0xffb0bfd0));
            g.drawText(hz>=1000 ? String(hz/1000)+"k" : String(hz),x-22,base()-22,44,19,Justification::centred);
        }
        response(g);
        for (int i=0;i<EQ::count;++i) {
            auto p=point(i);
            bool on=band(i).on;
            auto c=colour(i);
            g.setColour(on ? c : Colour(0xff303846));
            g.fillEllipse(p.x-10,p.y-10,20,20);
            g.setColour(on ? Colour(0xff0b1118) : Colours::lightgrey);
            g.drawText(i==0 ? "HP" : i==5 ? "LP" : String(i),roundToInt(p.x)-12,roundToInt(p.y)-9,24,18,Justification::centred);
            auto box=strip(i);
            g.setColour(c.withAlpha(on ? .09f : .025f));
            g.fillRect(box.reduced(1,0));
            g.setColour(c.withAlpha(on ? .9f : .25f));
            g.fillRect(box.getX()+1,box.getY(),box.getWidth()-2,2);
            if (!EQ::cut(i)) {
                auto& s=strips[i];
                g.setColour(Colour(0xffcbd4df));
                g.drawText("Hz",s.frequency.getX(),base()+32,s.frequency.getWidth(),18,Justification::centred);
                g.drawText("dB",s.gain.getX(),base()+32,s.gain.getWidth(),18,Justification::centred);
                g.drawText("Q",s.q.getX(),base()+32,s.q.getWidth(),18,Justification::centred);
            }
        }
    }
} equalizerPanel{*this};
