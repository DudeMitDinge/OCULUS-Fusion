#pragma once
#include "Scope.h"
#include <algorithm>
#include <array>
#include <cmath>

namespace fusion {
// The only full-rate work lives in TraceBuffer. Analysis below always runs
// on completed traces on the UI thread, once per new serial, never in paint.
struct PhaseTake {
    Trace raw;
    std::array<Trace::Sub,Trace::columns> filtered{};
    enum class Reading { ok, shortWindow, noOverlap, floor };
    Reading reading=Reading::shortWindow;
    double gainDb=0,from=0,to=0;
    static constexpr double cutoff=100.;
    static constexpr int pad=2048;
    static void lowpass(double* data,int n,double fs) noexcept {
        // Fourth-order Butterworth, both directions, common -3 dB at 100 Hz
        // after both passes. Zero extension at the captured hit boundaries.
        const double k=std::tan(3.141592653589793*cutoff/fs)*1.11646975004741;
        for (int pass:{1,-1}) for (double invQ:{1.84775906502257,.76536686473018}) {
            const double inv=1./(1.+k*invQ+k*k);
            const double b=k*k*inv,a1=2.*(k*k-1.)*inv,a2=(1.-k*invQ+k*k)*inv;
            double m=0,r=0;
            for (int i=pass>0?0:n-1;i>=0 && i<n;i+=pass) {
                const double x=data[i],y=b*x+m;
                m=2*b*x-a1*y+r;
                r=b*x-a2*y;
                data[i]=y;
            }
        }
    }
    void capture(const Trace& src) {
        raw=src;
        reading=Reading::shortWindow;
        gainDb=0;
        from=src.plan.start;to=std::min(src.duration,src.plan.end);
        if (!src.count || src.stepMs<=0) return;
        const double rate=1000./src.stepMs;
        const int ext=std::min(pad,int(std::ceil(.060*rate)));
        std::array<double,Trace::columns+2*pad> scratch;
        for (auto channel:{&Trace::Sub::key,&Trace::Sub::before,&Trace::Sub::after}) {
            std::fill_n(scratch.begin(),ext,0.);
            for (int i=0;i<src.count;++i) {
                const auto x=src.sub[i].*channel;
                scratch[i+ext]=std::isfinite(x)?x:0.;
            }
            std::fill_n(scratch.begin()+ext+src.count,ext,0.);
            lowpass(scratch.data(),src.count+2*ext,rate);
            for (int i=0;i<src.count;++i) {
                const float y=float(scratch[i+ext]);
                filtered[i].*channel=y;
            }
        }
        // Compare equal intervals in the mono sum. No gain compensation,
        // no substitution of raw input when DUCK or SPACE is active.
        if (to-from<8.) return;
        // Grid values represent bin centres. Match the first and last
        // actual sample centres in the host's half-open [from,to) window.
        auto boundary=[&](double ms) {return (std::ceil(ms/src.sampleMs-1.e-8)-.5)*src.sampleMs;};
        const auto lo=boundary(from), hi=boundary(to);
        double before=0,after=0,key=0,bass=0,both=0;
        for (int i=0;i<src.count;++i) {
            const double t=src.stepMs*i;
            const double span=std::min(to,t+src.stepMs)-std::max(from,t);
            if (span>0) both+=std::min(span,src.sub[i].overlap*src.sampleMs);
            const double dt=(i+1==src.count?hi:std::min(hi,t+.5*src.stepMs))-std::max(lo,t-.5*src.stepMs);
            if (dt<=0) continue;
            const auto& s=filtered[i];
            const double k=s.key,x=s.before,y=s.after;
            before+=dt*(k+x)*(k+x);
            after+=dt*(k+y)*(k+y);
            key+=dt*k*k;bass+=dt*x*x;
        }
        if (both<2. || std::min(key,bass)<1.e-8*(to-from)) {
            reading=Reading::noOverlap;return;
        }
        if (std::min(before,after)<1.e-8*(key+bass)) {reading=Reading::floor;return;}
        gainDb=10.*std::log10(after/before);
        reading=Reading::ok;
    }
};

// A private copy is also the freeze frame. Never pin a producer slot for
// review, even if the user spends several minutes on a stopped kick.
class PhaseReview {
    using Bank=std::array<PhaseTake,Scope::capacity>;
    std::unique_ptr<Bank> bank=std::make_unique<Bank>();
    int last=-1,first=0;
public:
    bool held=false,sub=false;
    int selected=-1;
    int size() const {return std::max(0,last-first+1);}
    const PhaseTake* at(int slot) const {
        const int serial=last+slot+1-Scope::capacity;
        if (slot<0 || slot>=Scope::capacity || serial<first || serial>last) return nullptr;
        const auto& take=(*bank)[serial%Scope::capacity];
        return take.raw.serial==serial?&take:nullptr;
    }
    const PhaseTake* current() const {return at(selected);}
    void update(Scope& source) {
        if (held) return;
        const int end=source.lastSerial(),start=std::max(source.firstSerial(),end+1-Scope::capacity);
        if (last==end && first==start) return;
        last=end;first=start;
        for (int i=start;i<=end;++i) {
            auto& dst=(*bank)[i%Scope::capacity];
            if (dst.raw.serial==i) continue;
            const auto& src=source.at(i);
            if (src.serial==i && src.count) dst.capture(src);
        }
        selected=size()?Scope::capacity-1:-1;
    }
    void select(int slot) {if (at(slot)) {selected=slot;held=true;}}
    void resume() {held=false;selected=size()?Scope::capacity-1:-1;}
};
} // namespace fusion
