// The audio thread only collects input. The editor estimates pitch from a
// private snapshot, so closing the editor stops all analysis.
struct Tuner {
    enum Mode { closed, muted, monitoring };
    std::atomic<Mode> mode{closed};

    static constexpr int size=1536;
    struct Window {
        float samples[2][size]{};
        int head=0, count=0;
        double rate=12000;
    } window;
    SpinLock lock;
    int stride=4, pending=0;
    float sum[2]{};

    void reset(double sampleRate=0) {
        SpinLock::ScopedLockType guard(lock);
        if (sampleRate>0) {
            stride=jmax(1,roundToInt(sampleRate/12000.0));
            window.rate=sampleRate/stride;
        }
        window.count=window.head=pending=0;
        sum[0]=sum[1]=0;
    }

    void push(const AudioBuffer<float>& input) {
        SpinLock::ScopedTryLockType guard(lock);
        if (!guard.isLocked()) return;
        auto* left=input.getReadPointer(0);
        auto* right=input.getReadPointer(1);
        for (int i=0;i<input.getNumSamples();++i) {
            sum[0]+=left[i];
            sum[1]+=right[i];
            if (++pending!=stride) continue;
            for (int c=0;c<2;++c) {
                window.samples[c][window.head]=sum[c]/stride;
                sum[c]=0;
            }
            pending=0;
            window.head=(window.head+1)%size;
            window.count=jmin(size,window.count+1);
        }
    }

    double frequency() {
        Window data;
        {
            SpinLock::ScopedLockType guard(lock);
            if (window.count<size) return 0;
            data=window;
        }
        // Pick the stronger input to avoid cancellation on stereo sources.
        auto energy=[&](int c) {
            double power=0;
            for (int i=1;i<=size/3;++i) {
                double v=data.samples[c][(data.head+size-i)%size];
                power+=v*v;
            }
            return power;
        };
        auto left=energy(0), right=energy(1);
        if (jmax(left,right)<size/3*1.e-7) return 0;
        float samples[size];
        auto* channel=data.samples[right>left ? 1 : 0];
        // Start with the newest samples so a change of note settles quickly.
        for (int i=0;i<size;++i) samples[i]=channel[(data.head+size-1-i)%size];

        // YIN cumulative mean normalized difference. Refine the first strong
        // minimum on the raw difference curve for sub-sample resolution.
        int last=jmin(size/2-1,int(data.rate/30));
        int first=jmax(2,int(data.rate/1500));
        double diff[size/2+1]{}, total=0;
        bool periodic=false;
        for (int lag=1;lag<=last+1;++lag) {
            double d=0;
            for (int i=0;i<size/2;++i) {
                double delta=samples[i]-samples[i+lag];
                d+=delta*delta;
            }
            diff[lag]=d;
            total+=d;
            if (periodic && d>=diff[lag-1]) {
                double a=diff[lag-2], b=diff[lag-1];
                double curvature=a-2*b+d;
                if (curvature<=0) return 0;
                double period=lag-1+.5*(a-d)/curvature;
                return data.rate/period;
            }
            periodic=lag>=first && total>0 && d*lag<.15*total;
        }
        return 0;
    }
};
