// IDs are persisted in DAW sessions. Append new kinds after the existing ones.
enum Kind { Input, Amp, Digital, Ping, Spring, Shimmer, Hall, Gate, Phaser, Pitch,
    Chorus, Cab, Output, Flanger, Tremolo, Solid, Fet, Parametric, Graphic,
    Screamer, Klon, TS9, Slap, Tape, Plate, Room, SD1, OCD, Boost, HallDelay, MindHallDelay, Count };

struct Effect {
    const char *name, *unit;
    float low, high, initial;
    const char* second="";
    float start=0, min2=0, max2=100;
};
constexpr Effect effects[] = {
    {"Input","Gain dB",-60,24,0},
    {"NAM","Gain dB",-30,24,0},
    {"Digital delay","Time ms",10,1500,350,"Feedback %",40,0,95},
    {"Ping pong","Time ms",10,1500,420,"Feedback %",47,0,95},
    {"Spring","Mix %",0,100,28,"Room %",32},
    {"Shimmer","Mix %",0,100,32,"Room %",84},
    {"Hall","Mix %",0,100,30,"Room %",84},
    {"Basic noise gate","Threshold dB",-90,-5,-55,"Release ms",100,1,1000},
    {"Phaser","Rate Hz",.05f,5,.4f,"Depth %",50},
    {"Pitch shift","Semitones",-12,12,7},
    {"Chorus","Rate Hz",.05f,6,.8f,"Depth %",25},
    {"Cabinet IR","Level dB",-60,18,0},
    {"Output","Gain dB",-60,24,0},
    {"Flanger","Rate Hz",.05f,5,.3f,"Depth %",65},
    {"Tremolo","Rate Hz",.1f,15,4,"Depth %",60},
    {"Solid state","Threshold dB",-60,0,-24,"Ratio",4,1,20},
    {"1176","Threshold dB",-60,0,-18,"Ratio",8,1,20},
    {"Parametric","Frequency Hz",20,20000,1000,"Gain dB",0,-18,18},
    {"10 band","",0,1,0},
    {"Tube Screamer","Drive %",0,100,45,"Tone %",55},
    {"Klon","Drive %",0,100,35,"Tone %",60},
    {"TS9","Drive %",0,100,55,"Tone %",45},
    {"Slapback","Time ms",35,200,90,"Feedback %",8,0,95},
    {"Tape delay","Time ms",30,1500,380,"Feedback %",45,0,95},
    {"Plate","Mix %",0,100,28,"Room %",68},
    {"Room","Mix %",0,100,24,"Room %",27},
    {"ElHefe SD1","Drive %",0,100,35,"Tone %",50},
    {"MuchTone OCD","Drive %",0,100,35,"Tone %",50},
    {"Clean Boost","Boost dB",0,24,6},
    {"Hall Delay","Time ms",10,1500,350,"Feedback %",32,0,95},
    {"Mind Hall Delay","Time ms",10,1500,480,"Feedback %",42,0,95}
};
static_assert(std::size(effects)==Count);
constexpr float centres[]={31.25f,62.5f,125,250,500,1000,2000,4000,8000,16000};

struct Peak {
    double z1[2]{}, z2[2]{};
    void apply(dsp::AudioBlock<float> audio,double sr,double hz,double db,double q) {
        // RBJ peaking biquad, transposed direct form II.
        auto w=MathConstants<double>::twoPi*std::min(hz,.47*sr)/sr;
        auto a=std::pow(10.,db/40.), alpha=std::sin(w)/(2*q);
        auto norm=1/(1+alpha/a);
        auto b0=(1+alpha*a)*norm, b1=-2*std::cos(w)*norm;
        auto b2=(1-alpha*a)*norm, a2=(1-alpha/a)*norm;
        for (int c=0;c<2;++c) {
            auto x=audio.getChannelPointer(c);
            for (size_t i=0;i<audio.getNumSamples();++i) {
                double y=b0*x[i]+z1[c];
                z1[c]=b1*(x[i]-y)+z2[c];
                z2[c]=b2*x[i]-a2*y;
                x[i]=float(y);
            }
        }
    }
};

struct ColourStage {
    float bass[2]{}, tone[2]{}, dc[2]{}, envelope=0;
    void drive(dsp::AudioBlock<float> audio,int kind,float gain,float colour,double sr) {
        auto pole=[sr](double hz){ return float(1-std::exp(-MathConstants<double>::twoPi*hz/sr)); };
        float hp=pole(kind==Klon ? 320 : kind==TS9 ? 720 : kind==SD1 ? 780 : kind==OCD ? 125 : 620);
        float lp=pole(kind==OCD ? 1300+colour*75 : 850+colour*(kind==TS9 ? 40 : 55));
        float dcPole=pole(18);
        float amount=gain*.01f;
        for (int c=0;c<2;++c) {
            auto x=audio.getChannelPointer(c);
            for (size_t i=0;i<audio.getNumSamples();++i) {
                bass[c]+=hp*(x[i]-bass[c]);
                float mid=x[i]-bass[c];
                float y=0;
                if (kind==Klon)
                    y=(1-.7f*amount)*x[i]+(.15f+.5f*amount)*std::tanh(mid*(2+16*amount));
                else if (kind==TS9)
                    y=.45f*std::tanh(mid*(4+42*amount))+.22f*bass[c];
                else if (kind==SD1) {
                    // Unequal clipping thresholds and reduced bass in the driven path.
                    float limit=mid>0 ? .56f : .31f;
                    y=limit*std::tanh(mid*(2+28*amount)/limit)+.16f*x[i];
                    dc[c]+=dcPole*(y-dc[c]);
                    y-=dc[c];
                } else if (kind==OCD) {
                    // Wider bandwidth with a harder knee at higher drive.
                    float u=(mid+.45f*bass[c])*(1.5f+24*amount*amount);
                    y=.68f*jlimit(-1.f,1.f,u);
                } else {
                    float u=mid*(3+26*amount);
                    y=.6f*u/(1+std::abs(u))+.3f*bass[c];
                }
                tone[c]+=lp*(y-tone[c]);
                x[i]=tone[c];
            }
        }
    }
    void compress(dsp::AudioBlock<float> audio,bool fet,float threshold,float ratio,double sr) {
        float attack=float(std::exp(-1/(sr*(fet ? .00035 : .012))));
        float release=float(std::exp(-1/(sr*(fet ? .075 : .2))));
        auto l=audio.getChannelPointer(0), r=audio.getChannelPointer(1);
        for (size_t i=0;i<audio.getNumSamples();++i) {
            float peak=std::max(std::abs(l[i]),std::abs(r[i]));
            float coeff=peak>envelope ? attack : release;
            envelope=peak+coeff*(envelope-peak);
            float over=std::max(0.f,Decibels::gainToDecibels(envelope)-threshold);
            float gain=Decibels::decibelsToGain(over*(1/ratio-1));
            for (auto x:{l,r}) {
                x[i]*=gain;
                if (fet) x[i]=std::tanh(1.3f*x[i])/1.3f;
            }
        }
    }
};

