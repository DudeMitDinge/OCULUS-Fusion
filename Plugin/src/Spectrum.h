#pragma once
#include "SpaceMeter.h"
#include <complex>

namespace fusion::ui {
// Analysis and all spectral math run on the message thread. This is a
// stereo power display, so a wide/anti-phase bass cannot disappear in mono.
struct Spectrum {
    static constexpr int bins=481, size=4096;
    static constexpr double lo=20,hi=400;
    static double hz(double x) {return lo*std::pow(hi/lo,x);}
    static double position(double f) {return std::log(f/lo)/std::log(hi/lo);}
    using Values=std::array<float,bins>;
    using Z=std::complex<double>;
    struct Curve {
        Values db{};
        int index=0;
        float maxCut() const {return db[index];}
        double focus() const {return hz(index/double(bins-1));}
    };
    struct View {
        Values bass{},kick{};
        // live and peak always refer to real filter snapshots. The drawn
        // response has separate, bounded ballistics for the human eye.
        Curve live,peak,display;
        int interval=2;
        int serial=0;
        bool ready=false;
    };
    // Frozen-coefficient response of the actual parallel cuts, including
    // complex phase, not a row of unrelated bell shapes or an FFT ratio.
    struct Response {
        std::array<std::array<Z,bins>,16> basis{};
        double rate=0,low=0,high=0;
        void apply(const SpaceMeter::Bank& bank,double sr,std::array<Z,bins>& sum) {
            if (bank.low<=0) return;
            if (low!=bank.low || high!=bank.high || rate!=sr) {
                low=bank.low;high=bank.high;rate=sr;
                const double ratio=std::pow(high/low,1./15.);
                double centre=low;
                for (auto& row:basis) {
                    Band band;
                    band.tune(centre,2.4,sr);
                    for (int i=0;i<bins;++i) {
                        auto z=std::polar(1.,-2*pi*hz(i/double(bins-1))/sr);
                        row[i]=band.b*(1.-z*z)/(1.+band.a1*z+band.a2*z*z);
                    }
                    centre*=ratio;
                }
            }
            for (int b=0;b<16;++b) if (bank.depth[b]>1.e-10f)
                for (int i=0;i<bins;++i) sum[i]+=double(bank.depth[b])*basis[b][i];
        }
    };
    struct Motion {
        // Time here is elapsed audio, not the number of JUCE timer ticks.
        // Capture every 64-sample packet, even a dip between two paints.
        // A single measured curve fades as a whole. Separate peak holds
        // per bin drew spurious ridges when the bass changed pitch.
        Values profile{};
        float depth=0,age=0,crest=0;
        double elapsed=0;
        float takeover=1;
        int serial=-1;
        double ceilingAge=0;
        // A smoothstep reaches half depth at half its duration. This
        // belongs to the viewer. Only the dashed per-hit peak uses the beat.
        static constexpr double halfDepthMs=200.;
        static float release(float position) {
            return 1.f-position*position*(3.f-2.f*position);
        }
        void track(View& s,double dt) {
            age=std::min(1.f,age+float(dt/(2.*halfDepthMs)));
            const float db=s.live.maxCut();
            const bool fresh=db>=.05f && serial!=s.serial;
            float target=depth*release(age);
            if (fresh) {
                crest=0;elapsed=0;
                // Don't pull a still-visible dip towards zero on the
                // very first, near-silent packet of another attack.
                takeover=s.display.maxCut()>=.05f ? 0.f:1.f;
            }
            if (db>=target || fresh) {
                depth=target=db;
                age=0;
            }
            if (db>=.05f && db>=.70f*target) {
                serial=s.serial;
                const float scale=1.f/db;
                for (int i=0;i<bins;++i) profile[i]=s.live.db[i]*scale;
            }
            // Only interpolate measured shapes, never sweep a fictitious
            // centre frequency from one note to the next.
            takeover=std::min(1.f,takeover+float(dt/18.));
            const float alpha=float(-std::expm1(-dt*(1.-release(takeover))/14.));
            if (std::max(target,s.display.maxCut())<.0001f) s.display={};
            else {
                auto& out=s.display;
                out.index=0;
                for (int i=0;i<bins;++i) {
                    auto& v=out.db[i];
                    v+=alpha*(target*profile[i]-v);
                    if (v>out.maxCut()) out.index=i;
                }
            }
            // A brief hit can reach its visible crest several packets after
            // the measured maximum. Start the visual return at that crest.
            // A new hit cancels the hold, even when it is much quieter.
            const float drawn=s.display.maxCut();
            elapsed+=dt;
            const float floor=crest*release(float(std::min(1.,elapsed/(2.*halfDepthMs))));
            if (drawn>=floor && drawn<=depth && (drawn>=crest || drawn<=target)) {
                crest=drawn;
                elapsed=0;
            } else if (drawn<floor && floor>.0001f) {
                if (drawn>0) {
                    const auto ratio=floor/drawn;
                    for (auto& level:s.display.db) level*=ratio;
                } else {
                    for (int i=0;i<bins;++i) {
                        s.display.db[i]=profile[i]*floor;
                        if (s.display.db[i]>s.display.maxCut()) s.display.index=i;
                    }
                }
            }
            // Avoid re-scaling at every trigger when peaks straddle a tick.
            const float highest=std::max(s.peak.maxCut(),s.display.maxCut());
            if (highest>.05f) ceilingAge=0;else ceilingAge+=dt;
            if (ceilingAge>900) s.interval=2;
            s.interval=std::max(s.interval,int(std::ceil(highest/6.f)));
        }
        void clear(View& s) {
            *this={};s.display={};s.interval=2;
        }
    };
    Response main,tail;
    Curve response(const SpaceMeter::Cut& cut) {
        Curve r;
        if (!cut.active()) return r;
        std::array<Z,bins> sum{};
        main.apply(cut.now,cut.rate,sum);tail.apply(cut.prior,cut.rate,sum);
        for (int i=0;i<bins;++i) {
            r.db[i]=float(-10*std::log10(std::clamp(std::norm(1.-sum[i]),1.e-10,1.)));
            if (r.db[i]>r.maxCut()) r.index=i;
        }
        return r;
    }
private:
    // Four matched low-pass sections before decimation. 140 ms Hann
    // window, zero padded for a smooth log frequency axis.
    using Sample=std::array<double,4>;
    std::array<Sample,size/2> history{};
    std::array<std::array<Sample,64>,4> delay{};
    std::array<Sample,4> sum{};
    int stride=1,slot=0,head=0,count=0,revision=-1;
    double rate=0;
    int64_t peakAge=0,fftElapsed=0;
    Motion motion;
    bool dirty=false,slept=true;
    double quietMs=0;
    View working;
    void append(const std::array<float,4>& input) {
        for (int c=0;c<4;++c) {
            double x=input[c];
            for (int j=0;j<4;++j) {
                double& old=delay[j][slot][c];
                sum[j][c]+=x-old;old=x;
                x=sum[j][c]/stride;
            }
            history[head][c]=x;
        }
        if (++slot>=stride) {
            slot=0;head=(head+1)%(size/2);count=std::min(count+1,size/2-1);
        }
    }
    static void fft(std::array<Z,size>& a) {
        for (int i=1,j=0;i<size;++i) {
            int m=size>>1;
            for (;j&m;m>>=1) j^=m;
            j^=m;
            if (i<j) std::swap(a[i],a[j]);
        }
        for (int n=2;n<=size;n*=2) {
            const auto delta=std::polar(1.,-2*pi/n);
            for (int k=0;k<size;k+=n) {
                Z w=1.;
                for (int j=0;j<n/2;++j) {
                    auto b=a[k+j+n/2]*w;
                    a[k+j+n/2]=a[k+j]-b;
                    a[k+j]+=b;
                    w*=delta;
                }
            }
        }
    }
    void analyse() {
        const double fs=rate/stride;
        const int n=std::min(count,int(fs*.140));
        if (n<fs*.016) return;
        const double elapsed=fftElapsed*1000./rate;
        fftElapsed=0;
        const float rise=float(-std::expm1(-elapsed/26.));
        const float fall=float(-std::expm1(-elapsed/132.));
        std::array<double,size/2> win{};
        double scale=0;
        for (int i=0;i<n;++i) {
            win[i]=.5-.5*std::cos(2*pi*i/(n-1));
            scale+=win[i];
        }
        for (int track=0;track<2;++track) {
            // Real and imaginary parts are L and R. Averaging the mirrored
            // powers is equivalent to taking separate FFTs of both channels.
            std::array<Z,size> a{};
            for (int i=0;i<n;++i) {
                const auto& x=history[(head+size/2-n+i)%(size/2)];
                a[i]=win[i]*Z{x[2*track],x[2*track+1]};
            }
            fft(a);
            auto power=[&](int i){return (std::norm(a[i])+std::norm(a[(size-i)%size]))/(scale*scale);};
            Values& level=track?working.kick:working.bass;
            for (int i=0;i<bins;++i) {
                const double f=hz(i/double(bins-1)),p=size*f/fs;
                const int b=int(p+.5);
                const auto db=[&](int k) {return 10.*std::log10(std::max(1.e-14,power(k)));};
                const double x=p-b,first=db(b-1),middle=db(b),last=db(b+1);
                const double box=std::sin(pi*f/fs)/(stride*std::sin(pi*f/rate));
                const float target=float(middle+.5*x*(last-first+x*(last+first-2*middle))-80.*std::log10(box));
                // Interpolate in the visible dB range. Very low FFT bins
                // shouldn't yank adjacent visible parts to the floor.
                const float span=std::max(-66.f,target)-std::max(-66.f,level[i]);
                level[i]=working.ready && !slept && (target>-66 || level[i]>-66)
                    ?std::max(-66.f,level[i])+span*(span>0?rise:fall):target;
            }
        }
        working.ready=true;slept=false;
    }
    void reset(int id) {
        revision=id;working={};sum={};delay={};
        slot=head=count=0;rate=0;peakAge=fftElapsed=0;
        dirty=false;slept=true;motion={};quietMs=0;
    }
public:
    View shown;
    void update(SpaceMeter& tap,int rev,double beatMs,bool visible,bool freeze,bool enabled,double idleStepMs=0) {
        if (revision!=rev) reset(rev);
        bool changed=false;
        if (!tap.collect([&](const SpaceMeter::Packet& v){
            if (v.revision!=rev) return;
            if (v.cut.rate!=rate) {
                reset(rev);rate=v.cut.rate;stride=std::clamp(int(rate/6400),1,64);
            }
            for (auto& sample:v.wave) append(sample);
            if (working.serial!=v.cut.serial || (peakAge+=SpaceMeter::chunk)>=rate*beatMs*.001) {
                working.serial=v.cut.serial;
                working.peak={};peakAge=0;
            }
            working.live=response(v.cut);
            if (working.live.maxCut()>working.peak.maxCut()) working.peak=working.live;
            fftElapsed+=SpaceMeter::chunk;
            motion.track(working,1000.*SpaceMeter::chunk/rate);
            changed=true;
        })) {reset(rev);changed=false;}
        if (changed) {
            dirty=true;quietMs=0;
        } else if (rate && (quietMs+=idleStepMs)>120.) {
            // Some hosts suspend the audio callback when stopped. Let the
            // last display fade, then invalidate the FFT history.
            working.live={}; working.peak={};
            const double dt=std::min(idleStepMs,quietMs-120.);
            motion.track(working,dt);
            for (auto* values:{&working.bass,&working.kick})
                for (auto& level:*values) level-=float(dt*.21);
            if (quietMs>550.) reset(rev);
        }
        // A control can change between triggers. Keep a still audible
        // latched cut visible until the DSP releases it.
        if (!enabled && working.live.maxCut()<.05f) {
            working.peak={};motion.clear(working);
        }
        if (!visible || freeze) {slept=true;return;}
        if (rate && dirty) {analyse();dirty=false;}
        shown=working;
    }
};
} // namespace fusion::ui
