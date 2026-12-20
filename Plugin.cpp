#include <juce_audio_utils/juce_audio_utils.h>
#include <juce_dsp/juce_dsp.h>
#include <NAM/get_dsp.h>
#include <NAM/slimmable.h>
#include <RiffboxFonts.h>
#include <complex>

namespace rb {
using namespace juce;
#include "Effects.h"
#include "Parametric.h"
#include "Tuner.h"

struct Doubler {
    std::atomic<bool> enabled{false};
    std::vector<float> history;
    SmoothedValue<float> mix, delay, level;
    Random random{190};
    int write=0, remaining=0;
    double rate=0;

    void prepare(double sr) {
        rate=sr;
        history.assign(size_t(sr*.04)+2,0.f);
        write=remaining=0;
        mix.reset(sr,.015);
        mix.setCurrentAndTargetValue(enabled.load() ? 1.f : 0.f);
        delay.setCurrentAndTargetValue(float(sr*.019));
        level.setCurrentAndTargetValue(.95f);
    }

    void process(AudioBuffer<float>& audio) {
        mix.setTargetValue(enabled.load() ? 1.f : 0.f);
        auto* left=audio.getWritePointer(0);
        auto* right=audio.getWritePointer(1);
        const int size=int(history.size());
        for (int i=0;i<audio.getNumSamples();++i) {
            const float mid=.5f*(left[i]+right[i]);
            history[write]=mid;
            const int current=write;
            if (++write==size) write=0;
            const float wet=mix.getNextValue();
            if (wet==0) continue;

            // A wandering fractional delay gives the second take small pitch
            // and timing differences without a repeating chorus cycle.
            if (remaining==0) {
                remaining=roundToInt(rate*(.35+.4*random.nextFloat()));
                delay.reset(remaining);
                level.reset(remaining);
                delay.setTargetValue(float(rate*(.017+.004*random.nextFloat())));
                level.setTargetValue(.9f+.1f*random.nextFloat());
            }
            --remaining;
            const float samples=delay.getNextValue();
            int a=current-int(samples);
            if (a<0) a+=size;
            const int b=a==0 ? size-1 : a-1;
            float take=history[a]+(samples-int(samples))*(history[b]-history[a]);
            // Keep some of the original stereo ambience around both takes.
            float side=.25f*(left[i]-right[i]);
            left[i]+=wet*(mid+side-left[i]);
            right[i]+=wet*(take*level.getNextValue()-side-right[i]);
        }
    }
};

struct Block {
    int k;
    std::atomic<float> bands[10]{};
    std::unique_ptr<ParametricEQ> equalizer;
    Peak filters[10]{};
    ColourStage stage;
    bool isVerb() const { return (k>=Spring && k<=Hall) || k==Room || k==Plate; }
    bool hallDelay() const { return k==HallDelay || k==MindHallDelay; }
    bool isDelay() const { return k==Digital || k==Ping || k==Slap || k==Tape || hallDelay(); }
    String path, error;
    StringArray details;
    bool lite=false, switchable=false;
    static void runModel(nam::DSP& model,float* in,float* out,int n) {
        model.process(&in,&out,n);
    }
    std::atomic<float> value, extra, delayMix{38};
    std::atomic<float> space{50};
    std::atomic<float> pan{0};
    SmoothedValue<float> balance;
    std::atomic<bool> bypass{false};
    std::unique_ptr<nam::DSP> models[2];
    bool drive() const { return k==Klon || k==Screamer || k==TS9 || k==SD1 || k==OCD; }
    double ratio=1;
    struct Converter {
        double fraction=0;
        float previous=0, older=0, latest=0;
        std::vector<float> input, output;
        void run(nam::DSP& model,float* x,int n,double step) {
            double start=fraction;
            int count=0;
            for (int i=0;i<n;++i) {
                fraction+=step;
                while (fraction>=1) {
                    fraction-=1;
                    input[count++]=x[i]+float(fraction/step)*(previous-x[i]);
                }
                previous=x[i];
            }
            if (count) runModel(model,input.data(),output.data(),count);
            // Replay the same clock, interpolating one model frame behind.
            int pos=0;
            for (int i=0;i<n;++i) {
                start+=step;
                while (start>=1) {
                    start-=1;
                    older=latest;
                    latest=output[pos++];
                }
                x[i]=older+float(start)*(latest-older);
            }
        }
    } converters[2];
    std::unique_ptr<dsp::Convolution> ir;
    std::atomic<float> highPass{0}, lowPass{20000};
    dsp::StateVariableTPTFilter<float> hp,lp;
    void copyCutoffs(const Block& other) {
        highPass=other.highPass.load();
        lowPass=other.lowPass.load();
    }
    dsp::NoiseGate<float> gate;
    dsp::Phaser<float> phaser;
    dsp::Chorus<float> chorus;
    Reverb verb;
    AudioBuffer<float> ring, wet;
    int head = 0;
    double phase = 0, rate = 48000;
    explicit Block(int kind) : k(kind), value(effects[k].initial), extra(effects[k].start) {
        if (kind==Parametric) equalizer=std::make_unique<ParametricEQ>();
        if (kind==MindHallDelay) space=70;
    }

    void prepare(double sr) {
        stage={};
        if (equalizer) equalizer->prepare(sr);
        for (auto& filter:filters) filter={};
        rate = sr;
        balance.reset(sr,.01);
        balance.setCurrentAndTargetValue(pan.load()*.01f);
        head = 0;
        phase = 0;
        error.clear();
        details.clear();
        dsp::ProcessSpec spec{sr,512,2};
        wet.setSize(2,512);
        if (isDelay() || isVerb() || k==Pitch) {
            ring.setSize(2,int(sr*2));
            ring.clear();
        }
        if (k==Gate) {
            gate.prepare(spec);
            gate.setRatio(12);
            gate.setAttack(1);
            gate.setRelease(100);
        }
        if (k==Chorus || k==Flanger) {
            chorus.prepare(spec);
            if (k==Flanger) {
                chorus.setCentreDelay(2.f);
                chorus.setFeedback(.58f);
                chorus.setMix(.5f);
            }
        }
        if (k==Phaser) phaser.prepare(spec);
        if (isVerb() || hallDelay()) {
            Reverb::Parameters p;
            p.roomSize = k==HallDelay ? .72f : k==MindHallDelay ? .92f : extra.load()*.01f;
            p.width = k==Room ? .55f : 1.f;
            p.damping = k==Spring ? .12f : k==Room ? .72f : k==Plate ? .18f : .5f;
            p.dryLevel = 0;
            p.wetLevel = .33f;
            if (hallDelay()) {
                p.wetLevel=.5f;
                p.damping=k==MindHallDelay ? .65f : .4f;
            }
            verb.setParameters(p);
            // Initialise JUCE's gain smoothers at the wet-only targets.
            verb.setSampleRate(sr);
            verb.reset();
        }
        if (k!=Amp && k!=Cab) return;
        if (!File::isAbsolutePath(path) || !File(path).existsAsFile()) {
            error = path.isEmpty() ? "Choose file" : "Missing file";
            return;
        }
        try {
            if (k==Amp) {
                nam::dspData config;
                for (auto& m : models) {
                    nam::DspLoadOptions options;
                    options.prewarm=false;
                    m=(&m==&models[0]) ? nam::get_dsp(std::filesystem::u8path(path.toStdString()),config,options)
                                       : nam::get_dsp(config,options);
                    if (!m) { error="Unsupported NAM"; return; }
                    if (m->NumInputChannels()!=1 || m->NumOutputChannels()!=1) {
                        error="Expected a mono NAM capture";
                        return;
                    }
                    auto* slim=dynamic_cast<nam::SlimmableModel*>(m.get());
                    switchable=slim!=nullptr;
                    // Set a valid buffer size before activating another submodel.
                    double expected = m->GetExpectedSampleRate();
                    double modelRate=expected>0 ? expected : sr;
                    ratio=modelRate/sr;
                    if (!(ratio>0 && ratio<=32)) { error="Invalid NAM rate"; return; }
                    m->Reset(modelRate,int(std::ceil(512*ratio))+1);
                    if (slim) slim->SetSlimmableSize(lite ? 0.0 : 1.0);
                }
                details.add(String(config.architecture));
                details.add("NAM v"+String(config.version));
                if (config.expected_sample_rate>0)
                    details.add(String(config.expected_sample_rate,0)+" Hz");
                for (auto key : {"gear_make","gear_model","modeled_by"}) {
                    auto field=config.metadata.find(key);
                    if (field!=config.metadata.end() && field->is_string()) {
                        auto value=String(field->get<std::string>()).trim();
                        if (value.isNotEmpty()) details.add(value);
                    }
                }
                for (auto& converter:converters) {
                    converter={};
                    converter.input.resize(size_t(std::ceil(512*ratio))+1);
                    converter.output.resize(converter.input.size());
                }
            } else {
                AudioFormatManager formats;
                formats.registerBasicFormats();
                std::unique_ptr<AudioFormatReader> reader(formats.createReaderFor(File(path)));
                if (!reader || reader->lengthInSamples<1 || reader->lengthInSamples>1000000
                    || reader->numChannels<1 || reader->numChannels>2) {
                    error="Invalid or long IR";
                    return;
                }
                details.add(reader->getFormatName()+"  /  "+(reader->numChannels==1 ? "Mono" : "Stereo"));
                details.add(String(reader->sampleRate,0)+" Hz");
                details.add(String(int(reader->bitsPerSample))+"-bit"+(reader->usesFloatingPointData ? " float" : ""));
                details.add(String(reader->lengthInSamples)+" frames");
                details.add(String(1000.0*reader->lengthInSamples/reader->sampleRate,2)+" ms");
                AudioBuffer<float> impulse(int(reader->numChannels),int(reader->lengthInSamples));
                if (!reader->read(&impulse,0,impulse.getNumSamples(),0,true,true)) {
                    error="Unreadable IR";
                    return;
                }
                // Match JUCE's energy target before resampling. With normalisation
                // disabled the convolver compensates for the sample-rate ratio.
                float energy=0;
                for (int c=0;c<impulse.getNumChannels();++c) {
                    auto* samples=impulse.getReadPointer(c);
                    double sum=0;
                    for (int i=0;i<impulse.getNumSamples();++i) sum+=double(samples[i])*samples[i];
                    energy=jmax(energy,float(sum));
                }
                if (energy>=1.e-8f) impulse.applyGain(.125f/std::sqrt(energy));
                using C=dsp::Convolution;
                ir=std::make_unique<C>();
                ir->loadImpulseResponse(std::move(impulse),reader->sampleRate,
                    C::Stereo::yes,C::Trim::no,C::Normalise::no);
                ir->prepare(spec);
                hp.setType(dsp::StateVariableTPTFilterType::highpass);
                lp.setType(dsp::StateVariableTPTFilterType::lowpass);
                hp.prepare(spec);
                lp.prepare(spec);
            }
        } catch (const std::exception& e) {
            error=String::fromUTF8(e.what()).substring(0,120);
            if (error.isEmpty()) error="File load failed";
        } catch (...) { error="File load failed"; }
    }

    float tap(int c,int delay) const {
        return ring.getSample(c,(head+ring.getNumSamples()-delay)%ring.getNumSamples());
    }

    // Two overlapping delay ramps avoid a discontinuity at wraparound.
    float shifted(int c) const {
        auto read=[&](double p) {
            double d=2+p*rate*.055;
            int i=int(d);
            return tap(c,i)+float(d-i)*(tap(c,i+1)-tap(c,i));
        };
        float w=float(.5-.5*std::cos(MathConstants<double>::twoPi*phase));
        return w*read(phase)+(1-w)*read(phase<.5 ? phase+.5 : phase-.5);
    }

    void process(dsp::AudioBlock<float> audio) {
        if (bypass.load() || error.isNotEmpty()) return;
        float v=value.load(), amount=extra.load();
        if (isVerb()) {
            auto params=verb.getParameters();
            if (params.roomSize!=amount*.01f) {
                params.roomSize=amount*.01f;
                verb.setParameters(params);
            }
        }
        int n=int(audio.getNumSamples());
        auto l=audio.getChannelPointer(0), r=audio.getChannelPointer(1);
        dsp::ProcessContextReplacing<float> ctx(audio);
        switch (k) {
            case Amp:
                audio.multiplyBy(Decibels::decibelsToGain(v));
                for (int c=0;c<2;++c) {
                    if (ratio!=1) {
                        converters[c].run(*models[c],audio.getChannelPointer(c),n,ratio);
                        continue;
                    }
                    runModel(*models[c],audio.getChannelPointer(c),wet.getWritePointer(c),n);
                    FloatVectorOperations::copy(audio.getChannelPointer(c),wet.getReadPointer(c),n);
                }
                filters[0].apply(audio,rate,110,bands[0].load(),.65);
                filters[1].apply(audio,rate,750,bands[1].load(),.8);
                filters[2].apply(audio,rate,4000,bands[2].load(),.65);
                balance.setTargetValue(pan.load()*.01f);
                for (int i=0;i<n;++i) {
                    float position=balance.getNextValue();
                    l[i]*=1.f-jmax(0.f,position);
                    r[i]*=1.f+jmin(0.f,position);
                }
                return;
            case Output: case Input: case Boost: audio.multiplyBy(Decibels::decibelsToGain(v)); return;
            case Gate: gate.setRelease(amount); gate.setThreshold(v); gate.process(ctx); return;
            case Parametric: equalizer->process(audio,rate); return;
            case Graphic:
                for (int i=0;i<10;++i) filters[i].apply(audio,rate,centres[i],bands[i].load(),1.414);
                return;
            case Solid: case Fet: stage.compress(audio,k==Fet,v,amount,rate); return;
            case Klon: case Screamer: case TS9: case SD1: case OCD:
                stage.drive(audio,k,v,amount,rate);
                audio.multiplyBy(Decibels::decibelsToGain(bands[0].load(),-60.f));
                return;
            case Tremolo:
                for (int i=0;i<n;++i) {
                    float gain=1-.005f*amount*float(1-std::cos(MathConstants<double>::twoPi*phase));
                    l[i]*=gain;
                    r[i]*=gain;
                    phase+=v/rate;
                    phase-=std::floor(phase);
                }
                return;
            case Flanger: case Chorus: chorus.setDepth(amount*.01f); chorus.setRate(v); chorus.process(ctx); return;
            case Phaser: phaser.setDepth(amount*.01f); phaser.setRate(v); phaser.process(ctx); return;
            case Cab: {
                ir->process(ctx);
                float low=highPass.load(), high=lowPass.load();
                if (low>0) {
                    hp.setCutoffFrequency(jmin(low,float(.49*rate)));
                    hp.process(ctx);
                } else hp.reset();
                if (high<.5*rate) {
                    lp.setCutoffFrequency(jmin(high,float(.49*rate)));
                    lp.process(ctx);
                } else lp.reset();
                audio.multiplyBy(Decibels::decibelsToGain(v,-60.f));
                return;
            }
            default: break;
        }
        if (k==Pitch && v==0) return;
        const float echoGain=delayMix.load()*.01f;
        const float ambience=hallDelay() ? space.load()*.01f : 0.f;
        // Keep the original unity dry path at 38%, then fade to wet only.
        const float dryGain=jmin(1.f,(1.f-echoGain)/.62f);
        double step=(1-std::exp2(k==Pitch ? v/12.0 : 1.0))/(.055*rate);
        for (int i=0;i<n;++i) {
            if (isDelay()) {
                int d=int(rate*v*.001);
                float a=tap(0,d), b=tap(1,d);
                if (k==Tape) {
                    double time=rate*(v*.001+.0012*std::sin(phase*MathConstants<double>::twoPi));
                    phase+=.63/rate;
                    phase-=std::floor(phase);
                    auto echo=[&](int c) {
                        int t=int(time);
                        float sample=tap(c,t)+float(time-t)*(tap(c,t+1)-tap(c,t));
                        stage.tone[c]+=float(1-std::exp(-24000/rate))*(sample-stage.tone[c]);
                        return .8f*std::tanh(1.25f*stage.tone[c]);
                    };
                    a=echo(0);
                    b=echo(1);
                }
                // Feed only delayed audio to the hall, keeping its decay outside the feedback loop.
                if (k==HallDelay) {
                    wet.setSample(0,i,a);
                    wet.setSample(1,i,b);
                } else if (k==MindHallDelay) {
                    double drift=.002*std::sin(phase*MathConstants<double>::twoPi);
                    phase+=.31/rate;
                    phase-=std::floor(phase);
                    for (int c=0;c<2;++c) {
                        double pos=d+rate*(c ? .023-drift : .012+drift);
                        int t=int(pos);
                        float y=tap(c,t);
                        wet.setSample(c,i,y+float(pos-t)*(tap(c,t+1)-y));
                    }
                }
                ring.setSample(0,head,k==Ping ? .5f*(l[i]+r[i])+amount*.01f*b : l[i] + amount*.01f*a);
                ring.setSample(1,head,k==Ping ? amount*.01f*a : r[i] + amount*.01f*b);
                l[i]=dryGain*l[i]+echoGain*(1-ambience)*a;
                r[i]=dryGain*r[i]+echoGain*(1-ambience)*b;
            } else {
                for (int c=0;c<2;++c) {
                    auto& x=audio.getChannelPointer(c)[i];
                    float y=x;
                    if (k!=Hall) ring.setSample(c,head,x);
                    if (k==Pitch) x=shifted(c);
                    if (k==Shimmer) y+=.65f*shifted(c);
                    if (k==Plate) y=.8f*x+.35f*tap(c,int(rate*.013))-.22f*tap(c,int(rate*.019));
                    if (k==Room) y=.75f*x+.4f*tap(c,int(rate*(c ? .009 : .006)));
                    if (k==Spring) y=.55f*x+.6f*tap(c,int(rate*.027))-.35f*tap(c,int(rate*.041));
                    wet.setSample(c,i,y);
                }
                phase+=step;
                phase-=std::floor(phase);
            }
            if (k!=Hall) head=(head+1)%ring.getNumSamples();
        }
        if (hallDelay() || isVerb())
            verb.processStereo(wet.getWritePointer(0),wet.getWritePointer(1),n);
        if (hallDelay()) {
            for (int c=0;c<2;++c)
                FloatVectorOperations::addWithMultiply(audio.getChannelPointer(c),wet.getReadPointer(c),echoGain*ambience,n);
        } else if (isVerb()) {
            for (int c=0;c<2;++c)
                for (int i=0;i<n;++i) {
                    auto& x=audio.getChannelPointer(c)[i];
                    x+=.01f*v*(wet.getSample(c,i)-x);
                }
        }
    }
};

using Node=std::shared_ptr<Block>;
struct Chain : std::vector<Node> {
    // One entry per column. 'c' continues a pre-0.2 multi-column fork.
    std::string layout;
    Chain()=default;
    explicit Chain(size_t n) : std::vector<Node>(n),layout(n/2-1,'s') {}
    bool split(int i) const { return i>0 && i<int(size())-1 && layout[(i-1)/2]!='s'; }
    bool fork(int i) const { return split(i) && layout[(i-1)/2]=='f'; }
    void swap(Chain& other) noexcept {
        std::vector<Node>::swap(other);
        layout.swap(other.layout);
    }
    bool operator==(const Chain&) const = default;
};
struct Processor : AudioProcessor, ChangeBroadcaster {
    Tuner tuner;
    std::atomic<float> peaks[2]{};
    void measure(int side,const AudioBuffer<float>& buffer) {
        float peak=buffer.getMagnitude(0,buffer.getNumSamples());
        if (peak>peaks[side].load()) peaks[side].store(peak);
    }
    CriticalSection edit;
    SpinLock render;
    // Adjacent entries form a column (A then B), bookended by fixed gain stages.
    Chain chain = emptyChain(8);
    AudioBuffer<float> parallel{2,512};
    static Chain emptyChain(int columns) {
        Chain nodes(size_t(2*columns+2));
        nodes.front()=std::make_shared<Block>(Input);
        nodes.back()=std::make_shared<Block>(Output);
        return nodes;
    }
    static std::pair<int,int> span(const Chain& nodes) {
        int first=-1,last=-1;
        for (int i=2;i<int(nodes.size())-1;i+=2)
            if (nodes[i]) {
                if (first<0) first=i-1;
                last=i-1;
            }
        return {first,last};
    }
    double rate=48000, hostRate=48000;
    std::atomic<bool> mono{false};
    Doubler doubler;
    int stages=0;
    using Sampler=dsp::Oversampling<float>;
    std::unique_ptr<Sampler> sampler;

    void configure(Chain next,int power,bool fold) {
        double effective=hostRate*(1<<power);
        std::unique_ptr<Sampler> fresh;
        if (power) {
            fresh=std::make_unique<Sampler>(2,size_t(power),Sampler::filterHalfBandPolyphaseIIR,true,true);
            fresh->initProcessing(512);
            fresh->reset();
        }
        for (auto& node:next) if (node) node->prepare(effective);
        int latency=fresh ? roundToInt(fresh->getLatencyInSamples()) : 0;
        {
            SpinLock::ScopedLockType lock(render);
            chain.swap(next);
            sampler.swap(fresh);
            rate=effective;
            stages=power;
            mono=fold;
        }
        setLatencySamples(latency);
        sendChangeMessage();
    }
    void changeQuality(int power) {
        const ScopedLock lock(edit);
        if (power==stages) return;
        Chain next(chain.size());
        next.layout=chain.layout;
        for (size_t i=0;i<chain.size();++i) if (auto& old=chain[i]) {
            auto b=std::make_shared<Block>(old->k);
            b->path=old->path;
            b->lite=old->lite;
            b->copyCutoffs(*old);
            b->value=old->value.load();
            b->extra=old->extra.load();
            b->delayMix=old->delayMix.load();
            b->space=old->space.load();
            b->pan=old->pan.load();
            if (old->equalizer)
                for (int j=0;j<ParametricEQ::count;++j)
                    b->equalizer->bands[j].set(old->equalizer->bands[j].read());
            b->bypass=old->bypass.load();
            for (int j=0;j<10;++j) b->bands[j]=old->bands[j].load();
            next[i]=b;
        }
        configure(std::move(next),power,mono.load());
    }
    Processor() : AudioProcessor(BusesProperties()
        .withInput("Input",AudioChannelSet::stereo(),true)
        .withOutput("Output",AudioChannelSet::stereo(),true)) {}
    bool isBusesLayoutSupported(const BusesLayout& layout) const override {
        auto in=layout.getMainInputChannelSet();
        return (in==AudioChannelSet::mono() || in==AudioChannelSet::stereo())
            && layout.getMainOutputChannelSet()==AudioChannelSet::stereo();
    }
    void publish(Chain next) {
        SpinLock::ScopedLockType lock(render);
        chain.swap(next);
    }
    void prepareToPlay(double sr,int) override {
        const ScopedLock lock(edit);
        hostRate=sr;
        tuner.reset(sr);
        doubler.prepare(sr);
        configure(chain,stages,mono.load());
    }
    void processBlock(AudioBuffer<float>& buffer,MidiBuffer&) override {
        ScopedNoDenormals guard;
        int n=buffer.getNumSamples();
        if (!n) return;
        const bool fold=mono.load();
        if (fold && getTotalNumInputChannels()==2) {
            buffer.addFrom(0,0,buffer,1,0,n);
            buffer.applyGain(0,0,n,.5f);
        }
        if (fold || getTotalNumInputChannels()==1) buffer.copyFrom(1,0,buffer,0,0,n);
        measure(0,buffer);
        auto mode=tuner.mode.load();
        if (mode!=Tuner::closed) tuner.push(buffer);
        SpinLock::ScopedTryLockType lock(render);
        if (!lock.isLocked()) {
            if (mode==Tuner::muted) buffer.clear();
            return;
        }
        dsp::AudioBlock<float> audio(buffer);
        for (int pos=0;pos<n;pos+=512) {
            auto chunk=audio.getSubBlock(size_t(pos),size_t(jmin(512,n-pos)));
            if (sampler) {
                processChain(sampler->processSamplesUp(chunk));
                sampler->processSamplesDown(chunk);
            } else processChain(chunk);
        }
        doubler.process(buffer);
        if (mode==Tuner::muted) buffer.clear();
        measure(1,buffer);
    }
    void processChain(dsp::AudioBlock<float> audio) {
        // Each fork receives the preceding serial signal and rejoins before the next column.
        for (size_t pos=0;pos<audio.getNumSamples();pos+=512) {
            auto part=audio.getSubBlock(pos,jmin(size_t(512),audio.getNumSamples()-pos));
            auto branch=dsp::AudioBlock<float>(parallel).getSubBlock(0,part.getNumSamples());
            chain.front()->process(part);
            for (int i=1;i<int(chain.size())-1;i+=2) {
                if (chain.fork(i)) branch.copyFrom(part);
                if (chain[i]) chain[i]->process(part);
                if (chain[i+1]) chain[i+1]->process(branch);
                if (chain.split(i) && (!chain.split(i+2) || chain.fork(i+2))) {
                    part.add(branch);
                    part.multiplyBy(.5f);
                }
            }
            chain.back()->process(part);
        }
    }
    void getStateInformation(MemoryBlock& data) override {
        const ScopedLock lock(edit);
        XmlElement xml("Riffbox");
        xml.setAttribute("mono",int(mono.load()));
        xml.setAttribute("doubler",int(doubler.enabled.load()));
        xml.setAttribute("stages",stages);
        xml.setAttribute("columns",int(chain.size()/2)-1);
        xml.setAttribute("layout",String(chain.layout));
        for (int i=0;i<int(chain.size());++i) {
            auto& b=chain[i];
            if (!b) continue;
            auto* x=xml.createNewChildElement("Block");
            x->setAttribute("slot",i);
            x->setAttribute("kind",b->k);
            x->setAttribute("value",double(b->value.load()));
            if (b->k==Graphic || b->k==Amp || b->drive())
                for (int j=0;j<10;++j) x->setAttribute("band"+String(j),double(b->bands[j].load()));
            x->setAttribute("extra",double(b->extra.load()));
            if (b->equalizer) b->equalizer->save(*x);
            if (b->isDelay()) x->setAttribute("mix",double(b->delayMix.load()));
            if (b->hallDelay()) x->setAttribute("space",double(b->space.load()));
            x->setAttribute("off",int(b->bypass.load()));
            x->setAttribute("file",b->path);
            if (b->k==Amp) {
                x->setAttribute("lite",int(b->lite));
                x->setAttribute("pan",double(b->pan.load()));
            }
            if (b->k==Cab) {
                x->setAttribute("highPass",double(b->highPass.load()));
                x->setAttribute("lowPass",double(b->lowPass.load()));
            }
        }
        copyXmlToBinary(xml,data);
    }
    void setStateInformation(const void* data,int bytes) override {
        auto xml=getXmlFromBinary(data,bytes);
        if (!xml || !xml->hasTagName("Riffbox")) return;
        const ScopedLock lock(edit);
        bool legacy=!xml->hasAttribute("columns");
        int columns=xml->getIntAttribute("columns",jmax(8,xml->getNumChildElements()-1));
        if (columns<1 || columns>4096) return;
        Chain next=emptyChain(columns);
        bool oldLayout=!xml->hasAttribute("layout");
        if (!oldLayout) {
            next.layout=xml->getStringAttribute("layout").toStdString();
            if (next.layout.size()!=size_t(columns) || next.layout.find_first_not_of("sfc")!=std::string::npos
                || next.layout.front()=='c' || next.layout.find("sc")!=std::string::npos) return;
        }
        int ordinal=0;
        for (auto* x:xml->getChildIterator()) {
            int k=x->getIntAttribute("kind",-1);
            int slot=legacy ? jmax(0,2*ordinal-1) : x->getIntAttribute("slot",-1);
            ++ordinal;
            if (slot<0 || slot>=int(next.size()) || k<0 || k>=Count
                || (k==Input)!=(slot==0) || (k==Output)!=(slot==int(next.size())-1)) return;
            auto b=std::make_shared<Block>(k);
            b->path=x->getStringAttribute("file");
            b->lite=x->getBoolAttribute("lite");
            if (k==Amp) b->pan=jlimit(-100.f,100.f,float(x->getDoubleAttribute("pan",0)));
            if (k==Cab) {
                b->highPass=jlimit(0,20000,x->getIntAttribute("highPass",0));
                b->lowPass=jlimit(20,20000,x->getIntAttribute("lowPass",20000));
            }
            b->value=jlimit(effects[k].low,effects[k].high,float(x->getDoubleAttribute("value",effects[k].initial)));
            if (b->equalizer) b->equalizer->load(*x);
            if (k==Graphic || k==Amp || b->drive())
                for (int j=0;j<10;++j) b->bands[j]=jlimit(b->drive() ? -60.f : -18.f,18.f,float(x->getDoubleAttribute("band"+String(j))));
            b->extra=jlimit(effects[k].min2,effects[k].max2,
                            float(x->getDoubleAttribute("extra",effects[k].start)));
            if (b->isDelay()) b->delayMix=jlimit(0.f,100.f,float(x->getDoubleAttribute("mix",38)));
            if (b->hallDelay()) b->space=jlimit(0.f,100.f,float(x->getDoubleAttribute("space",b->space.load())));
            b->bypass=x->getBoolAttribute("off");
            if (oldLayout && k==Cab) {
                float wet=jlimit(0.f,1.f,float(x->getDoubleAttribute("value",100))*.01f);
                b->value=wet>0 ? Decibels::gainToDecibels(wet,-60.f) : 0.f;
                if (wet==0) b->bypass=true;
            }
            if (!oldLayout && slot>0 && slot%2==0 && !next.split(slot)) return;
            next[slot]=b;
        }
        if (oldLayout) {
            auto [first,last]=span(next);
            if (first>=0)
                for (int i=first;i<=last;i+=2) next.layout[i/2]=i==first ? 'f' : 'c';
        }
        doubler.enabled=xml->getBoolAttribute("doubler");
        configure(std::move(next),jlimit(0,3,xml->getIntAttribute("stages")),xml->getBoolAttribute("mono"));
    }
    void releaseResources() override {}
    const String getName() const override { return "Riffbox"; }
    bool acceptsMidi() const override { return false; }
    bool producesMidi() const override { return false; }
    double getTailLengthSeconds() const override { return 20; }
    int getNumPrograms() override { return 1; }
    int getCurrentProgram() override { return 0; }
    void setCurrentProgram(int) override {}
    const String getProgramName(int) override { return {}; }
    void changeProgramName(int,const String&) override {}
    bool hasEditor() const override { return true; }
    AudioProcessorEditor* createEditor() override;
};

#include "Editor.h"
}
juce::AudioProcessor* JUCE_CALLTYPE createPluginFilter() { return new rb::Processor(); }
