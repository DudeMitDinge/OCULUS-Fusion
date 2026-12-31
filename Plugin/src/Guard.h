#pragma once
#include "Contour.h"
#include "PhaseBand.h"
#include <atomic>

namespace fusion {
using Stereo = std::array<double, 2>;

// One owner (audio thread). The UI and state writer read a single coherent word.
// Signed decihertz indicates a reinforcing (+) or opposing (-) relationship.
struct PhaseMemory {
    static constexpr int pack(int count,int pitch) noexcept {return count*10000+pitch;}
    static constexpr int hits(int v) noexcept {return (v+5000)/10000;}
    static constexpr int tone(int v) noexcept {return v-hits(v)*10000;}
    static constexpr bool valid(int v) noexcept {
        return v==0 || (v>=7000 && v<=43000 && hits(v)<=4 &&
                        std::abs(tone(v))>=240 && std::abs(tone(v))<=2150);
    }
    std::atomic<int> display{0},pending{0};
    int state=0;
    bool enabled=false;
    void select(bool on,int restore=-1) noexcept {
        if (enabled==on && restore<0) return;
        enabled=on;
        state=on && valid(restore) ? restore : 0;
        display.store(state);
    }
    bool allow(int pitch) noexcept {
        if (!enabled) return pitch<0;
        auto n=hits(state), f=tone(state);
        // A stored decision is only a permission. Every hit has to pass
        // the live test as well, even after a project has been reloaded.
        const bool same=pitch && n && std::abs(f-pitch)<=std::abs(f)*.085;
        if (n==4) return same && pitch<0;
        if (!same) n=0;
        state=pitch ? pack(n+1,(n*f+pitch)/(n+1)) : 0;
        display.store(state);
        return false;
    }
};

// Phase of the live fundamental. Coefficients describe cosine and sine
// components at the newest sample of a decimated observation.
struct Observation {
    struct Frame { double x=0, k=0; };
    static constexpr int capacity=192;
    std::array<Frame,capacity> ring{};
    double ms=.25,step=0;
    int pos=0,count=0,n=0,size=0;
    Frame part{};
    Stereo xx{}, kk{}, xk{};
    double lr=0, sk=0, change=0, prev=0;
    int samples=0;
    void start(double rate) noexcept {
        pos=count=n=0;
        size=std::max(1,int(std::round(rate*.00025)));
        step=1000./rate;
        ms=size*step;
        part={};
        clear();
    }
    void clear() noexcept {
        xx={};kk={};xk={};lr=sk=change=prev=0;samples=0;
    }
    bool push(Stereo x,Stereo k,bool observe) noexcept {
        const auto mid=.5*(x[0]+x[1]);
        if (observe) {
            for (size_t c=0;c<2;++c) {
                xx[c]+=x[c]*x[c];kk[c]+=k[c]*k[c];xk[c]+=x[c]*k[c];
            }
            lr+=x[0]*x[1];sk+=k[0]*k[1];
            if (samples++) change+=(mid-prev)*(mid-prev);
            prev=mid;
        }
        part.x+=mid;part.k+=.5*(k[0]+k[1]);
        if (++n<size) return false;
        ring[pos]={part.x/size,part.k/size};
        pos=(pos+1)%capacity;
        count=std::min(count+1,capacity);part={};n=0;
        return true;
    }
    const Frame& at(int ago) const noexcept {
        return ring[(pos+capacity-1-ago)%capacity];
    }
    double pitch(int length,int lag,double Frame::*field,double tolerance) const noexcept {
        if (length>count || lag<1 || length<=2*lag) return 0;
        double a=0,b=0,c=0;
        for (int j=lag;j<length-lag;++j) {
            double mid=at(j).*field;
            double outer=.5*(at(j-lag).*field+at(j+lag).*field);
            a+=mid*mid; b+=mid*outer; c+=outer*outer;
        }
        if (a<1.e-6 || std::abs(b)>=a || c-b*b/a>tolerance*a) return 0;
        return std::acos(b/a)*1000/(2*pi*lag*ms);
    }
    struct Tone {
        double i=0,q=0;
        double energy() const noexcept {return i*i+q*q;}
        void turn(double c,double s) noexcept {
            const double tmp=i*c-q*s;
            q=q*c+i*s;i=tmp;
        }
    };
    struct Fit {
        std::array<Tone,3> bass{};
        Tone key{};
        double residual=1;
    };

    // Solve at most six columns (three partials) on a bounded, past-only
    // window. The same normal equations fit the bass and the key.
    Fit fit(int length,double omega,bool harmonics,double ar1=0,double ar2=0) const noexcept {
        const int dim=harmonics?6:2;
        double gram[6][8]{},power=0;
        const double a=omega*ms;
        const double cs=std::cos(a),sn=std::sin(a);
        Tone basis{1,0};
        for (int j=0;j<length;++j) {
            auto v=at(j);
            if (ar2!=0.) v.x-=ar1*at(j+1).x+ar2*at(j+2).x;
            const auto c=basis.i,s=basis.q;
            const double b[]{c,s,c*c-s*s,2*c*s,c*(1-4*s*s),s*(4*c*c-1)};
            for (int r=0;r<dim;++r) {
                for (int l=0;l<dim;++l) gram[r][l]+=b[r]*b[l];
                gram[r][6]+=b[r]*v.x;
                gram[r][7]+=b[r]*v.k;
            }
            power+=v.x*v.x;
            basis.turn(cs,sn);
        }
        if (power<1.e-6) return {};
        double rhs[6]{};
        for (int j=0;j<dim;++j) rhs[j]=gram[j][6];
        for (int r=0;r<dim;++r) {
            if (!(gram[r][r]>(harmonics && length<=12 ? 3.e-9 : 1.e-6))) return {};
            const double scale=1./gram[r][r];
            for (int j=r;j<8;++j) gram[r][j]*=scale;
            for (int i=0;i<dim;++i) if (i!=r) {
                const double factor=gram[i][r];
                for (int j=r;j<8;++j) gram[i][j]-=factor*gram[r][j];
            }
        }
        Fit out;
        out.key={gram[0][7],gram[1][7]};
        for (int r=0;r<dim;r+=2) out.bass[r/2]={gram[r][6],gram[r+1][6]};
        for (int j=0;j<dim;++j) out.residual-=rhs[j]*gram[j][6]/power;
        for (int j=0;j<dim/2;++j) {
            const double b=.5*omega*(ms-step)*(j+1);
            const double z=.5*a*(j+1);
            const double sinc=z/std::sin(z);
            out.bass[j].turn(sinc*std::cos(b),sinc*std::sin(b));
            if (!j) out.key.turn(sinc*std::cos(b),sinc*std::sin(b));
            if (ar2!=0.) {
                const double x=a*(j+1);
                const double u=1-ar1*std::cos(x)-ar2*std::cos(2*x);
                const double v=ar1*std::sin(x)+ar2*std::sin(2*x);
                const double inv=1./(u*u+v*v);
                out.bass[j].turn(u*inv,-v*inv);
            }
        }
        return out;
    }
    // A decaying bright partial obeys a two-pole recurrence. Estimate it
    // from the residual after annihilating the three tonal pairs. The
    // regression is on the raw observation; only its analysis is whitened.
    // No fixed attack frequency or precomputed example is used here.
    Fit transient(int length,double omega) const noexcept {
        if (length<11 || length>40 || length>count) return {};
        double v[40]{};
        for (int j=0;j<length;++j) v[j]=at(j).x;
        int n=length;
        for (int h=1;h<=3;++h) {
            const double a=2*std::cos(h*omega*ms);
            n-=2;
            for (int j=0;j<n;++j) v[j]=v[j]+v[j+2]-a*v[j+1];
        }
        double xx=0,yy=0,xy=0,xz=0,yz=0,zz=0;
        for (int j=2;j<n;++j) {
            const double x=v[j-1],y=v[j-2],z=v[j];
            xx+=x*x;yy+=y*y;xy+=x*y;xz+=x*z;yz+=y*z;zz+=z*z;
        }
        const double det=xx*yy-xy*xy;
        if (det<1.e-14 || zz<1.e-8) return {};
        const double a=(xz*yy-yz*xy)/det,b=(yz*xx-xz*xy)/det;
        if (b> -1.018 || b< -1.54 || a*a> -3.64*b ||
            zz-a*xz-b*yz>zz*.000025) return {};
        // Ring indexing runs from newest to oldest. Invert the recurrence.
        return fit(length-2,omega,true,-a/b,1./b);
    }
};

// Four causal moving averages only on the correction signal. The dry path
// never enters this buffer. At the measured fundamental the group delay and
// passband droop are compensated in the I/Q coefficients, not by reading ahead.
struct CorrectionFilter {
    static constexpr int maxLength=512;
    std::array<std::array<Stereo,maxLength>,4> memory{};
    std::array<Stereo,4> sum{};
    int pos=0,used=0,n=1;
    double delay=0,scale=1,inverse=1;
    void start(double step,double omega) noexcept {
        n=std::clamp(int(std::round(1.20/step)),1,maxLength);
        delay=2.*(n-1)*step;
        scale=1./n;
        const double a=.5*omega*step;
        inverse=std::pow(n*std::sin(a)/std::sin(n*a),4.);
        pos=used=0;sum={};
    }
    Stereo run(Stereo x) noexcept {
        for (size_t j=0;j<memory.size();++j) {
            auto& past=memory[j][pos];
            for (size_t c=0;c<2;++c) {
                sum[j][c]+=x[c]-(used>=n?past[c]:0.);
                past[c]=x[c];
                x[c]=sum[j][c]*scale;
            }
        }
        if (++pos==n) {pos=0;used=n;}
        return x;
    }
};

// This history is short-lived analysis data, never a saved permission.
// Phasors are relative to the live key, so transport phase need not repeat.
struct RollHistory {
    int count=0;
    double hz=0,i=0,q=0;
    long long last=0;
    void begin(long long now,double beat) noexcept {
        if (count && (now-last<.70*beat || now-last>1.30*beat)) *this={};
        last=now;
    }
    bool agrees(double f) const noexcept {
        return count && std::abs(hz-f)<.038*hz;
    }
    bool learn(double f,double& angle) noexcept {
        const double a=std::cos(angle),b=std::sin(angle);
        if (!agrees(f) || a*i+b*q<.945 || count<1) {
            hz=f;i=a;q=b;count=1;return false;
        }
        count=std::min(count+1,5);
        const double alpha=1./count;
        i+=alpha*(a-i);q+=alpha*(b-q);hz+=alpha*(f-hz);
        // Current phase must agree. Give it at least 40% of the final vote.
        angle=std::atan2(.25*b+.75*q,.25*a+.75*i);
        return count>=3;
    }
};

// Three matched moving averages per channel before fundamental estimation.
// The ring contains only *complete* filtered observations. No unfiltered
// attack, pre-note silence or future bass enters the fitting interval.
struct SubAnalysis {
    Observation low;
    std::array<Observation::Frame,16> first{},second{};
    int span=1,pos=0;
    void start(double rate) noexcept {
        low.start(rate);
        span=std::clamp(int(std::round(1.95/low.ms)),3,16);
        pos=0;
    }
    void push(const Observation& o) noexcept {
        if (o.count<span) return;
        Observation::Frame mean{},z{};
        for (int j=0;j<span;++j) {
            const auto v=o.at(j);mean.x+=v.x;mean.k+=v.k;
        }
        first[pos]=mean;
        if (o.count>=2*span-1) {
            for (int j=0;j<span;++j) {z.x+=first[j].x;z.k+=first[j].k;}
            second[pos]=z;
        }
        pos=(pos+1)%span;
        if (o.count<3*span-2) return;
        z={};
        for (int j=0;j<span;++j) {z.x+=second[j].x;z.k+=second[j].k;}
        const double scale=1./(span*span*span);
        low.ring[low.pos]={z.x*scale,z.k*scale};
        low.pos=(low.pos+1)%Observation::capacity;
        low.count=std::min(low.count+1,Observation::capacity);
    }
    Observation::Fit solve(int n,double omega) const noexcept {
        auto fit=low.fit(n,omega,true);
        // Undo the matched FIR group delay and droop separately at each
        // partial. Observation::fit already accounts for decimation.
        for (int j=0;j<3;++j) {
            const double a=omega*(j+1)*low.ms;
            const double f=span*std::sin(.5*a)/std::sin(.5*span*a);
            const double c=f*f*f*std::cos(1.5*a*(span-1)),s=f*f*f*std::sin(1.5*a*(span-1));
            fit.bass[j].turn(c,s);
            if (!j) fit.key.turn(c,s);
        }
        return fit;
    }
};

// Spectral calibration of one completed note, never audio to be replayed.
// Both key and bass must independently reconfirm the onset. The profile
// stores no verdict. Learn & Lock and the MEMORY vote are separate gates.
struct SpectralProfile {
    using Fit=Observation::Fit;
    struct Signature {
        std::array<double,8> key{};
        std::array<double,12> bass{},liveKey{};
        double x=0,xx=0,kk=0,xk=0;
        int n=0;
        void push(double u,double k) noexcept {
            if (n>=12) return;
            liveKey[n]=k;bass[n++]=u;x+=u;xx+=u*u;kk+=k*k;xk+=u*k;
        }
    };
    Signature previous{},now{};
    Fit model{};
    long long last=0;
    double hz=0,phaseRef=0,anchor=0,start=0,noteEnd=0,overlap=0;
    bool valid=false,matched=false,captured=false,requested=false;
    bool confirmed=false;
    void reset() noexcept { valid=matched=captured=requested=false; }
    void begin(long long clock,double beat,double onset) noexcept {
        valid=valid && captured && clock-last>.70*beat && clock-last<1.30*beat &&
              std::abs(onset-start)<.15;
        if (!valid) noteEnd=0;
        confirmed=captured=matched=requested=false;
        now={};last=clock;start=onset;
    }
    static double distance(const auto& a,const auto& b,double& ratio,size_t n=0) noexcept {
        double aa=0,bb=0,ab=0;
        for (size_t j=0;j<(n?n:a.size());++j) {
            aa+=a[j]*a[j];bb+=b[j]*b[j];ab+=a[j]*b[j];
        }
        ratio=ab/std::max(bb,1.e-12);
        if (ratio<.87 || ratio>1.15 || aa<.00005) return 1.;
        return 1.-ratio*ab/aa;
    }
    bool collect(const Observation& o,double t) noexcept {
        if (now.n==0) {
            anchor=t;
            if (o.count<58) valid=false;
            else for (int j=0;j<8;++j) now.key[j]=o.at(1+7*j).k;
        }
        const auto z=o.at(0);
        now.push(z.x,z.k);
        if (!valid || requested || (now.n<3 || (now.n>6 && now.n!=12))) return false;
        requested=now.n==12 || (now.n==6 && overlap>=35.);
        double scale=0;
        // Before a millisecond has elapsed require an exceptionally
        // close match of both signed attacks. For a plain tone wait
        // for independent pitch curvature instead.
        if (now.n<5 && (model.bass[1].energy()+model.bass[2].energy()<.0001*model.bass[0].energy() ||
                      distance(now.key,previous.key,scale)>.000005 ||
                      distance(now.liveKey,previous.liveKey,scale,now.n)>.000005 ||
                      distance(now.bass,previous.bass,scale,now.n)>.000005)) return false;
        if (now.n==5 && (distance(now.key,previous.key,scale)>.00008 ||
                        distance(now.bass,previous.bass,scale,now.n)>.00008)) return false;
        if (distance(now.key,previous.key,scale)>.0009 ||
            distance(now.bass,previous.bass,scale,now.n)>.001 || now.kk<.0001) return false;
        // The broadband product may be positive on just the first few
        // samples of a swept tail. In this case require a second, longer
        // signed comparison of both live sources before trusting the
        // spectral projection. The stored spectrum carries no permission.
        confirmed=now.n==12 && overlap<35. &&
            distance(now.bass,previous.bass,scale)<.00015 &&
            distance(now.key,previous.key,scale)<.00015 &&
            distance(now.liveKey,previous.liveKey,scale)<.00015;
        if (!confirmed && now.xk>-(overlap<35.?.32:.67)*std::sqrt(now.xx*now.kk)) return false;
        // A nearly sinusoidal onset can initially match the same polarity
        // at a different frequency. Verify local curvature independently.
        if (model.bass[1].energy()+model.bass[2].energy()<.0001*model.bass[0].energy()) {
            const double pitch=o.pitch(3,1,&Observation::Frame::x,1.e-9);
            if (pitch>=20. && pitch<=180. && std::abs(pitch-hz)>.06*hz) return false;
        }
        return true;
    }
    Fit project(double elapsed) const noexcept {
        auto fit=model;
        double amp=0,key=0;
        distance(now.bass,previous.bass,amp,now.n);
        distance(now.key,previous.key,key);
        const double a=(elapsed-anchor-phaseRef)*hz*2*pi*.001;
        for (int j=0;j<3;++j) {
            const double b=a*(j+1);
            fit.bass[j].turn(amp*std::cos(b),amp*std::sin(b));
        }
        fit.key.turn(key*std::cos(a),key*std::sin(a));
        return fit;
    }
    void finish(const Observation& o,const SubAnalysis& sub,double t,double f,double low,double high) noexcept {
        captured=true;valid=false;
        // The fit uses the steady part of the bass. The kick projection
        // includes its falling tail, instead of extrapolating the higher
        // attack pitch to the end of B1.
        const int length=std::min(sub.low.count,int((t-anchor-9.)/o.ms));
        const int keyLength=std::min(o.count,int((t-anchor)/o.ms));
        if (length<48 || now.n!=12 || keyLength<length) return;
        // Fit over the part in which the two sources actually coexisted.
        // A trailing string of zeros biases both the angle and magnitude.
        int gap=0;
        while (gap<keyLength && std::abs(o.at(gap).k)<.001) ++gap;
        if (gap*o.ms<1.5) gap=0;
        overlap=(keyLength-gap)*o.ms;
        if (overlap<7.) return;
        if (gap && (f<low || f>high || sub.low.fit(length,2*pi*f*.001,true).residual>.0005)) {
            // A short key may have ended before a live vote was possible.
            // Estimate only the completed bass for calibration. A following
            // hit still has to re-establish pitch, sign and live overlap.
            double best=1.e10;
            auto cost=[&](double h){return sub.low.fit(length,2*pi*h*.001,true).residual;};
            const double step=(high-low)/10.;
            for (int j=0;j<=10 && step>0.;++j) {
                const double h=low+j*step,err=cost(h);
                if (err<best) {best=err;f=h;}
            }
            const double l=cost(f-step),r=cost(f+step);
            f+=step*std::clamp(.5*(l-r)/std::max(l+r-2*best,1.e-10),-.7,.7);
        }
        if (f<low || f>high) return;
        const double w=2*pi*f*.001;
        double hzFit=f;
        const auto signal=sub.low.fit(length,w,true);
        if (signal.residual>2.e-8) {
            const double e0=signal.residual;
            const double h=1.8;
            const double a=sub.low.fit(length,w-2*pi*h*.001,true).residual;
            const double b=sub.low.fit(length,w+2*pi*h*.001,true).residual;
            hzFit+=h*std::clamp(.5*(a-b)/std::max(1.e-12,a+b-2*e0),-1.,1.);
        }
        const double omega=2*pi*hzFit*.001;
        auto fit=sub.solve(length,omega);
        if (gap) {
            double cc=0,ss=0,cs=0,ck=0,sk=0;
            Observation::Tone phase{std::cos(gap*omega*o.ms),std::sin(gap*omega*o.ms)};
            const double c=std::cos(omega*o.ms),s=std::sin(omega*o.ms);
            for (int j=gap;j<keyLength;++j) {
                cc+=phase.i*phase.i;ss+=phase.q*phase.q;cs+=phase.i*phase.q;
                ck+=phase.i*o.at(j).k;sk+=phase.q*o.at(j).k;
                phase.turn(c,s);
            }
            const double det=cc*ss-cs*cs;
            if (det<.02*(cc+ss)*(cc+ss)) return;
            fit.key={(ck*ss-sk*cs)/det,(sk*cc-ck*cs)/det};
            const double a=.5*omega*(o.ms-o.step);
            fit.key.turn(std::cos(a),std::sin(a));
        } else fit.key=o.fit(keyLength,omega,false).key;
        auto b=fit.bass[0], k=fit.key;
        if (fit.residual>.00055 || std::min(b.energy(),k.energy())<.00015 ||
            (fit.bass[1].energy()+fit.bass[2].energy())>.6*b.energy()) return;
        const auto prev=sub.solve(length-18,omega).bass[0];
        if (std::hypot(prev.i-b.i,prev.q-b.q)>.018*std::sqrt(b.energy())) return;
        hz=hzFit;phaseRef=t-anchor;model=fit;
        previous=now;valid=true;
    }
};

struct Rotation {
    CorrectionFilter smooth;
    bool filtered=false,selective=false;
    using Tone=Observation::Tone;
    double step=0,age=0,begin=0,attack=0,end=0,release=0,theta=0;
    double ci=0,cq=0,coeff=0,quiet=0,weak=0,peak=0,weight=0;
    double forcedEnd=1.e12,forcedTime=1;
    double cs=0,sn=0;
    Stereo balance{},quad{};
    Tone reference{},keyRef{};
    bool following=false,keyFade=false,settled=false;
    double fadingKey=0;
    double directI=0,directQ=0,keyPeak=0,falling=0;
    std::array<Tone,3> model{};
    bool on=false,held=false,partials=false;
    void stop(double ms) noexcept {
        if (!on) return;
        held=false;
        // Never restart the natural return at unity on an interrupted fade.
        if (forcedEnd>=1.e11) {forcedEnd=age+ms;forcedTime=ms;}
        else if (keyFade && forcedEnd>age+ms) {
            // Compress only the remaining time. Keep the gain continuous.
            forcedTime*=ms/(forcedEnd-age);forcedEnd=age+ms;
        }
    }
    void arm(const Observation::Fit& fit,const Observation& o,double omega,double angle,
             double t,double limit,bool sustain,bool continuous,bool rich,bool natural,bool subOnly=false,
             bool pastAttack=false) noexcept {
        settled=pastAttack;
        selective=subOnly;
        following=continuous && !sustain;
        keyRef=fit.key;keyFade=false;fadingKey=0;
        keyPeak=std::sqrt(fit.key.energy());
        const auto b=fit.bass[0];
        theta=angle;
        forcedEnd=1.e12;
        step=o.step;
        const double w=omega*step;
        coeff=(std::tan(.5*w)-1)/(std::tan(.5*w)+1);
        ci=std::cos(theta)-1; cq=-std::sin(theta);
        cs=std::cos(w);sn=std::sin(w);
        model=fit.bass;
        for (size_t c=0;c<2;++c) {
            balance[c]=2*std::sqrt(o.xx[c])/(std::sqrt(o.xx[0])+std::sqrt(o.xx[1]));
            quad[c]=(b.q-coeff*b.i)*balance[c];
        }
        peak=std::sqrt(b.energy());
        on=true;held=sustain;partials=rich;age=0;quiet=weak=0;weight=0;
        // A fixed rotation with a continuous, twice differentiable handoff
        // where incoming and rotated fundamentals have the same value.
        const double period=pi/omega;
        const double x=(-std::atan2(b.q,b.i)-.5*angle)/omega;
        const double minLead=selective ? -.75 : rich && !continuous && t<4. ? -.18 : .47;
        const double zero=x+period*std::ceil((minLead-x)/period);
        double radius=std::min({zero,period*.235,2.4});
        begin=zero-radius;attack=2*radius;
        if (continuous && !selective) {
            radius=std::min({zero,period*.35,3.8});
            begin=zero-radius;attack=2*radius;
        }
        if (selective) {
            begin=0.;attack=continuous?(sustain?5.95:(t<2.?7.7:6.25)):4.8;
        }
        filtered=!continuous;
        if (selective) {
            // The analytic reference starts at the latest observation. Smooth
            // only deviations from it. This avoids the FIR start-up transient
            // and keeps the crossfade centred at the actual shared crossing.
            filtered=true;
            reference=b;falling=0;
            directI=ci;directQ=cq;
            smooth.start(step,omega);
            const double advance=omega*smooth.delay;
            ci=(directI*std::cos(advance)+directQ*std::sin(advance))*smooth.inverse;
            cq=(directQ*std::cos(advance)-directI*std::sin(advance))*smooth.inverse;
            if (held) {end=1.e12;release=4.;return;}
            end=(natural ? std::min(limit,59.95) : limit)-t;
            release=natural?6.60:5.60;
            if (continuous) {
                const double r=std::min(3.8,.35*period);
                const double last=x+period*std::floor((end-r-x)/period);
                if (last-r>begin+attack) {end=last+r;release=2*r;}
            }
            if (end-release<=begin+attack) on=false;
            return;
        }
        if (held) {end=1.e12;release=4.;return;}
        if (continuous) {
            radius=std::min(3.8,.35*period);
            const double last=x+period*std::floor(((natural?std::min(37.,limit-radius):limit-radius)-t-x)/period);
            end=last+radius;release=2*radius;
        } else {
            // Let the natural gate close. With legato notes or a short
            // sixteenth the hard upper bound still protects the next B2.
            smooth.start(step,omega);
            const double advance=omega*smooth.delay;
            const double a=ci;
            ci=(a*std::cos(advance)+cq*std::sin(advance))*smooth.inverse;
            cq=(cq*std::cos(advance)-a*std::sin(advance))*smooth.inverse;
            attack=std::min(1.35,period*.35);
            begin=std::max(0.,zero-smooth.delay-.5*attack);
            end=(natural ? std::min(limit,59.95) : limit)-t;
            release=6.4;
        }
        if (end-release<=begin+attack) on=false;
    }
    // Normalised integral of x^6 (1-x)^6. Six continuous derivatives,
    // a symmetric crossover and no pre-response.
    static double taper(double x) noexcept {
        if (x<=0.) return 0.;
        if (x>=1.) return 1.;
        const double a=std::min(x,1.-x),b=a*a;
        const double s=a*b*b*b*(1716+a*(-9009+a*(20020+a*(-24024+a*(16380+a*(-6006+924*a))))));
        return x<.5?s:1.-s;
    }
    static double blend(double v) noexcept {
        v=unit(v);
        return v*v*v*(10+v*(6*v-15));
    }
    // Integrated symmetric tapers. The coefficients minimise weighted
    // out-of-band transition energy (v070/window_design.py). Use z=x(1-x)
    // to retain symmetry and avoid cancellation on high polynomial powers.
    static double edge(double x,bool shortEdge=false) noexcept {
        if (x<=0.) return 0.;
        if (x>=1.) return 1.;
        constexpr double smooth[]{8.4911558336,57.955805882,-297.66271081,2942.9028351,-11542.651706,26985.012079,-24868.335925};
        constexpr double quick[]{6.9761028452,89.808836033,-763.55749302,6284.9139566,-25926.723787,59083.428293,-54906.755527};
        const auto* c=shortEdge?quick:smooth;
        const auto z=x*(1.-x);
        double p=c[6];
        for (int i=5;i>=0;--i) p=c[i]+z*p;
        return x+(2*x-1)*z*(1+z*(3+z*p));
    }
    static double leave(double v) noexcept {
        v=unit(v);
        // Flat through the fourth derivative at both ends.
        return v*v*v*v*v*(126+v*(-420+v*(540+v*(-315+70*v))));
    }
    void followKey(Stereo key) noexcept {
        if (!following || !on || held || forcedEnd<1.e11) return;
        // A falling level is measurable before complete key silence. For a
        // continuous carrier use that lead to return gently inside the
        // original window. Never extend the old silent-key deadline.
        const auto predicted=std::abs(keyRef.i);
        const auto observed=std::abs(.5*(key[0]+key[1]));
        keyRef.turn(cs,sn);
        fadingKey=observed<.944*predicted && predicted>.28*keyPeak ? fadingKey+step : 0.;
        if (fadingKey>.32 && age>attack && end-age>9.) {
            keyFade=true;stop(10.85);
        }
    }
    void process(Stereo dry,Stereo& y) noexcept {
        weight=0;
        if (!on || age>=end || age>=forcedEnd) {on=false;held=false;return;}
        const double mid=.5*(dry[0]+dry[1]);
        const double upper=partials ? model[1].i+model[2].i : 0.;
        const double err=mid-model[0].i-upper;
        quiet=std::max(std::abs(dry[0]),std::abs(dry[1]))<.00005?quiet+step:0;
        if (quiet>.20) {
            if (filtered) stop(1.);
            else {on=false;held=false;return;}
        }
        if (selective) {
            // Drive the correction with the estimated fundamental only. The
            // input, its high partials and the side channel stay in place.
            // Track the signal actually reaching PHASE after SPACE.
            // After a complete filtered observation the transient has
            // already passed. Track the live partials immediately. Applying
            // a second blanking interval here would lose drifting notes.
            const double innovation=.5*(y[0]+y[1])-mid+(settled?1.:leave(age/10.))*err;
            // Do not let an oscillator carry the correction through the
            // decay of a short note inside a long Offbeat/Free window.
            const double expected=std::abs(model[0].i+upper);
            falling=(expected>.30*peak && std::abs(mid)<std::min(.53*peak,.75*expected))
                ? falling+step : 0.;
            if (age>4. && falling>(settled?1.18:.48) && end-age>release) stop(2.8);
            weak+=step*.65*(std::abs(err)/peak-weak);
            if (weak>.48 && age>2. && end-age>release) stop(2.5);
            const auto entrance=edge((age-begin)/attack,attack<6.);
            const auto exit=edge((end-age)/release)*edge((forcedEnd-age)/forcedTime,!keyFade);
            weight=entrance*exit;
            const double d=ci*(model[0].i-reference.i)+cq*(model[0].q-reference.q);
            const double corr=directI*reference.i+directQ*reference.q+smooth.run({d,d})[0];
            for (size_t c=0;c<2;++c) y[c]+=weight*balance[c]*corr;
            reference.turn(cs,sn);
            const double c2=cs*cs-sn*sn, s2=2*sn*cs;
            model[0].i+=innovation*step*.25;
            model[1].i+=innovation*step*.22;
            model[2].i+=innovation*step*.22;
            model[0].turn(cs,sn);
            model[1].turn(c2,s2);model[2].turn(c2*cs-s2*sn,c2*sn+s2*cs);
            age+=step;
            return;
        }
        if (held && std::abs(err)>.15*peak) stop(2.);
        if (partials) {
            // Decay or drift of a partial drives its own tracking error.
            // Stop subtracting harmonic estimates once the note collapses.
            weak+=step*(std::abs(err)/peak-weak);
            if (weak>.20 && end-age>release) stop(3.5);
        }
        const auto entrance=filtered?blend((age-begin)/attack):taper((age-begin)/attack);
        const auto exit=(filtered?leave((end-age)/release):taper((end-age)/release))*
            (keyFade?taper((forcedEnd-age)/forcedTime):leave((forcedEnd-age)/forcedTime));
        weight=entrance*exit;
        Stereo diff{};
        for (size_t c=0;c<2;++c) {
            const double sub=y[c]-upper*balance[c];
            const double q=coeff*sub+quad[c];
            quad[c]=sub-coeff*q;
            diff[c]=entrance*(ci*sub+cq*q);
        }
        if (filtered) diff=smooth.run(diff);
        for (size_t c=0;c<2;++c) y[c]+=exit*diff[c];
        model[0].i+=err*step*.32;
        model[0].turn(cs,sn);
        if (partials) {
            const double c2=cs*cs-sn*sn, s2=2*sn*cs;
            model[1].i+=err*step*.27;
            model[2].i+=err*step*.27;
            model[1].turn(c2,s2);model[2].turn(c2*cs-s2*sn,c2*sn+s2*cs);
        }
        age+=step;
    }
};

struct Guard {
    Observation obs;
    Rotation rot;
    SubAnalysis sub;
    SpectralProfile profile;
    RollHistory history;
    bool learning=false;
    double tailQuiet=0;
    void forget() noexcept {history={};profile.reset();learning=false;}
    int strategy=0;
    void select(int next) noexcept {
        if (strategy==next) return;
        strategy=next;
        forget();done=true;rot.stop(2.5);
    }
    bool tracking=false,continuous=false,done=false,mayHold=false;
    double elapsed=0,limit=0,b1=0,expiry=0,frequency=0;
    PhaseBand band;
    double strength=0,reinforcing=0;
    int seen=0,verdict=0,attempt=0,sweepAttempt=0;
    bool natural=true,arrived=false,heldTail=false;
    double entry=0,keyGap=0,priorEnd=0;
    // Rotation carried across a retrigger is bounded by the previous hit's
    // own deadline. A sustained decision is the only explicit exception.
    double remaining() const noexcept {
        if (!rot.on || rot.held) return 0.;
        return std::max(0.,std::min({2.5,rot.end-rot.age,rot.forcedEnd-rot.age,b1+limit-elapsed}));
    }
    void start(double rate,double onset,double duration,double quarter,double mid,double span,double amount,bool hold,bool regular,long long now) noexcept {
        start(rate,onset,duration,quarter,PhaseBand::make(mid,span),amount,hold,regular,now);
    }
    void start(double rate,double onset,double duration,double quarter,PhaseBand requested,double amount,bool hold,bool regular,long long now) noexcept {
        if ((band.radius>0 || requested.radius>0) &&
            (band.search.low!=requested.search.low || band.search.high!=requested.search.high)) {
            forget();
            if (rot.held) rot.stop(2.5);
        }
        band=requested;
        if (strategy) {
            if (!done || amount<=0) profile.reset();
            profile.begin(now,4*quarter*rate*.001,onset);
        }
        learning=false;tailQuiet=0;
        if (strategy==2) {
            if (!done || amount<=0) history={};
            history.begin(now,4*quarter*rate*.001);
            if (!history.count) rot.stop(2.5);
        }
        if (strategy && amount>0) sub.start(rate);
        heldTail=rot.held;
        priorEnd=remaining();
        if (rot.held) priorEnd=(!hold || amount<=0) ? 2.5 : onset;
        if (!hold || amount<=0 || !rot.held) rot.stop(2.5);
        natural=regular;
        verdict=0;
        arrived=false;entry=keyGap=0;
        mayHold=hold;
        tracking=amount>0;
        strength=amount;
        b1=onset;limit=duration;
        elapsed=0;expiry=std::max(4*quarter,b1+limit)+.5;reinforcing=0;
        obs.start(rate);
        done=continuous=false;
        frequency=0;seen=attempt=sweepAttempt=0;
    }
    // The recurrence measures cos(2*pi*f*lag*dt). Its inverse must stay
    // unambiguous through the top of the selected band. At 48 kHz an
    // eleven-frame lag folds tones above 181.82 Hz back into the bass.
    // Keep the full fitting interval and only shorten an ambiguous lag.
    int keyLag(int requested) const noexcept {
        const double step=band.search.high*obs.ms;
        return requested*step<500. ? requested : std::max(1,int(450./step));
    }
    bool inBand(double f) const noexcept {
        return band.contains(f);
    }
    bool verify(int length,bool rich,double t,PhaseMemory& mem) noexcept {
        const double omega=2*pi*frequency*.001;
        if (!inBand(frequency) || length>obs.count || obs.samples<4) return false;
        if (obs.lr<=0 || obs.sk<=0 || obs.lr*obs.lr<.99999*obs.xx[0]*obs.xx[1] ||
            obs.sk*obs.sk<.996*obs.kk[0]*obs.kk[1]) return false;
        if (!rich) {
            const int d=std::max(1,length/4);
            // A harmonic mixture can have the correct mean curvature for
            // a few samples. Require the individual lags to agree as well.
            const double hz=obs.pitch(length,d,&Observation::Frame::x,length<=4?1.e-8:1.e-6);
            if (std::abs(hz-frequency)>std::max(.65,.018*frequency)) return false;
        }
        if (rich) {
            const double f=obs.pitch(length,length/4,&Observation::Frame::x,1.e-9);
            if (f && std::abs(f-frequency)>.028*frequency) return false;
        }
        const auto fit=obs.fit(length,omega,rich);
        const auto b=fit.bass[0], k=fit.key;
        if (rich && length*obs.ms*frequency<550.) {
            const auto back=obs.fit(length-2,omega,true);
            if (fit.residual>.00002 || std::hypot(b.i-back.bass[0].i,b.q-back.bass[0].q)>
                .035*std::sqrt(b.energy())) return false;
            // A short partial fit can be ill-conditioned. Only admit it
            // if two nested observations resolve the same complex partials.
            if (length<=12) {
                if (fit.residual>1.e-8 || back.residual>1.e-8 ||
                    fit.bass[1].energy()+fit.bass[2].energy()<.0025*b.energy()) return false;
                for (int j=0;j<3;++j) {
                    const auto u=fit.bass[j],v=back.bass[j];
                    if (std::hypot(u.i-v.i,u.q-v.q)>.012*std::sqrt(b.energy())) return false;
                }
            }
        }
        const double bb=b.energy(),kk=k.energy();
        if (fit.residual>(rich?.008:.00003) || std::min(bb,kk)<.000024 ||
            std::min(bb,kk)<.05*std::max(bb,kk) ||
            fit.bass[1].energy()+fit.bass[2].energy()>.21*bb) return false;
        if (obs.change>3*bb*obs.samples*omega*omega*obs.step*obs.step) return false;
        const double dot=b.i*k.i+b.q*k.q, cross=b.i*k.q-b.q*k.i;
        if (std::abs(dot)<(.998-.135*strength)*std::sqrt(bb*kk)) return false;
        for (size_t c=0;c<2;++c) {
            const double a=obs.xx[c],v=obs.kk[c];
            if (std::min(a,v)<1.e-6*obs.samples ||
                obs.xk[c]*(dot<0?-1:1)<.40*std::sqrt(a*v)) return false;
        }
        done=true;verdict=dot<0?-1:1;
        const int pitch=int(std::round(frequency*10))*(dot<0?-1:1);
        if (!mem.allow(pitch) || t>limit-9) {rot.stop(2.5);return true;}
        const double theta=std::abs(cross)<.0001*std::abs(dot)?pi:std::atan2(cross,dot);
        const bool sustain=continuous && mayHold && !rich;
        if (sustain && rot.held && std::cos(rot.theta-theta)>.9998) return true;
        if (rot.held) {rot.stop(2.5);return true;}
        rot.arm(fit,obs,omega,theta,t,limit,sustain,continuous,rich,natural);
        return true;
    }
    // Single-hit short observation. The key must already have a stable
    // measured pitch underneath the kick. Validate a nested estimate before
    // permitting a short harmonic projection on a coloured attack.
    bool earlyTone(double t,double hz,PhaseMemory& mem,bool fast) noexcept {
        const double a=t-entry;
        if (continuous || b1<18. || keyGap>.4 || a<1.90 || a>7.5 || !inBand(hz)) return false;
        const double omega=hz*2*pi*.001;
        const int n=int((a-.82)/obs.ms);
        if (n<4 || n>24 || n>obs.count || n<=attempt) return false;
        attempt=n;
        if (n!=4 && n!=6 && n!=10 && n!=12 && n!=15 && n!=19 && n!=23) return false;
        const double keyNow=obs.pitch(22,5,&Observation::Frame::k,.000002);
        if (std::abs(keyNow-hz)>.009*hz) return false;
        Observation::Fit fit;
        if (n<10) {
            if (fast) return false;
            fit=obs.fit(n,omega,false);
            if (fit.residual>1.e-10) return false;
        } else {
            // Three partials can interpolate a short, pure, unrelated
            // sinusoid. Test the single-tone recurrence separately before
            // using a richer fit on the same samples.
            const double pitch=obs.pitch(n,n/4,&Observation::Frame::x,1.e-9);
            if (pitch && std::abs(pitch-hz)>.028*hz) return false;
            auto projected=[&](int size) {
                if (fast) return obs.transient(size,omega);
                auto x=obs.fit(size,omega,true);
                return x.residual<(size<15?1.e-12:1.e-10) ? x : obs.transient(size,omega);
            };
            fit=projected(n);
            const auto back=projected(n-1);
            if (fit.residual>2.e-8 || back.residual>2.e-8) return false;
            for (int j=0;j<3;++j) {
                const auto p=fit.bass[j],q=back.bass[j];
                if (std::hypot(p.i-q.i,p.q-q.q)>.018*std::sqrt(fit.bass[0].energy())) return false;
            }
        }
        fit.key=obs.fit(24,omega,false).key;
        return approve(fit,t,hz,mem);
    }
    bool sweepVote(double t,PhaseMemory& mem) noexcept {
        const double a=t-entry;
        if (continuous || b1<18. || a<4.2 || a>17.5 || keyGap>.4) return false;
        const int n=int((a-1.10)/obs.ms);
        if (n<=sweepAttempt || n>obs.count || (n!=15 && n!=19 && n!=24 && n!=32 && n!=40 && n!=52 && n!=64)) return false;
        sweepAttempt=n;
        double current=strategy ? sub.low.pitch(56,keyLag(10),&Observation::Frame::k,.006)
                                : obs.pitch(48,keyLag(10),&Observation::Frame::k,.004);
        const double near=obs.pitch(27,6,&Observation::Frame::k,.0005);
        if (near && (!current || std::abs(near-current)>.025*current)) current=near;
        if (!current || current>210 || std::abs(current-frequency)<.022*frequency) return false;
        // The moving key no longer determines the bass pitch. Fit the
        // locally stationary input harmonics first, then project the actual
        // kick onto just that fundamental. Reject ambiguous fits.
        const double low=std::max(band.search.low,current*.55);
        const double high=std::min({155.,band.search.high,current*1.25});
        if (high-low<2.) return false;
        // A decaying higher partial can coexist with a falling key. Check
        // its pole pair independently of the fundamental search.
        const bool fading=n>=19 && obs.transient(n,2*pi*current*.001).residual<.02;
        auto project=[&](int size,double f) {
            return fading ? obs.transient(size,2*pi*f*.001) : obs.fit(size,2*pi*f*.001,true);
        };
        auto cost=[&](double f){return project(n,f).residual;};
        double stride=(high-low)/10.;
        double best=1.e10,hz=0;
        for (int j=0;j<=10;++j) {
            const double f=low+j*stride,r=cost(f);
            if (r<best) {best=r;hz=f;}
        }
        for (int i=0;i<3;++i) {
            const double l=cost(hz-stride),r=cost(hz+stride);
            hz+=stride*std::clamp(.5*(l-r)/std::max(1.e-17,l+r-2*best),-.6,.6);
            stride*=.25;best=cost(hz);
        }
        const double tolerance=n>40?.00025:.000002;
        if (hz<low || hz>high || best>(n<24?(fading?1.e-9:2.e-11):tolerance)) return false;
        auto fit=project(n,hz);
        const auto prev=project(n-2,hz);
        if (prev.residual>tolerance ||
            std::hypot(prev.bass[0].i-fit.bass[0].i,prev.bass[0].q-fit.bass[0].q)>
                (n<24?.009:.028)*std::sqrt(fit.bass[0].energy()))
            return false;
        fit.key=obs.fit(n,hz*2*pi*.001,false).key;
        // A short, chirping key gives a biased angular estimate. If the
        // difference from exact opposition is inside its pitch uncertainty,
        // favour a pure polarity change of the fundamental.
        const auto b=fit.bass[0];
        if (b.i*fit.key.i+b.q*fit.key.q<-.965*std::sqrt(b.energy()*fit.key.energy())) {
            const double scale=-std::sqrt(fit.key.energy()/b.energy());
            fit.key={b.i*scale,b.q*scale};
        }
        return approve(fit,t,hz,mem);
    }
    bool subVote(double t,int n,PhaseMemory& mem) noexcept {
        if (n>sub.low.count || n<12 || keyGap>.4 || obs.samples<8) return false;
        // Do not open a new fade on a tail that is already disappearing.
        // A short conditional fit avoids interpreting a zero crossing as
        // a drop in level.
        if (t-entry>11. && obs.count>=40) {
            const auto prior=obs.fit(40,frequency*2*pi*.001,false).key;
            const auto present=obs.fit(10,frequency*2*pi*.001,false).key;
            if (present.energy()<.36*prior.energy()) return false;
        }
        // The correction uses a linked mid estimate only where both channels
        // have essentially the same phase. Preserve independent stereo dry.
        if (obs.lr<=0 || obs.sk<=0 || obs.lr*obs.lr<.99999*obs.xx[0]*obs.xx[1] ||
            obs.sk*obs.sk<.996*obs.kk[0]*obs.kk[1]) return false;
        // A kick sweeps down into its tail. Re-evaluate the *current* key
        // over the most recent 15 ms. When the initial pitch has moved,
        // minimise the bass-model residual near this local frequency. This
        // is the same sub estimator for SUB and MEMORY, with a bounded
        // search (nine points and one quadratic refinement).
        double trackedHz=frequency;
        const double live=sub.low.pitch(60,keyLag(11),&Observation::Frame::k,.005);
        if (live && std::abs(live-frequency)>.035*frequency) {
            if (!inBand(live) || n*obs.ms*live<400.) return false;
            double error[9]{};
            int best=0;
            for (int j=0;j<9;++j) {
                const double test=live*(.80+.05*j);
                error[j]=sub.low.fit(n,2*pi*test*.001,true).residual;
                if (error[j]<error[best]) best=j;
            }
            if (!best || best==8) return false;
            const double a=error[best-1],b=error[best],c=error[best+1];
            const double adjustment=.5*(a-c)/std::max(1.e-16,a+c-2*b);
            trackedHz=live*(.8+.05*(best+std::clamp(adjustment,-.5,.5)));
            if (!inBand(trackedHz)) return false;
        }
        const double omega=2*pi*trackedHz*.001;
        const auto fit=sub.solve(n,omega);
        return approve(fit,t,trackedHz,mem,n);
    }
    bool closing(double f) const noexcept {
        // A persistent amplitude break in a smooth tonal key can precede
        // complete silence by several milliseconds. Distinguish it from a
        // regular crossing by testing local slope and curvature separately.
        if (obs.count<26) return false;
        const double a=2*pi*.001*f*obs.ms;
        double peak=0.;
        for (int j=0;j<26;++j) peak=std::max(peak,std::abs(obs.at(j).k));
        if (peak<.004) return true;
        const double in=obs.at(0).k;
        const double quad=(obs.at(4).k-in*std::cos(a*4))/std::sin(a*4);
        if (in*in+quad*quad<.28*peak*peak) return true;
        const double c=2*std::cos(a);
        const auto err=[&](int i){return obs.at(i).k-c*obs.at(i+1).k+obs.at(i+2).k;};
        for (int j=0;j<19;++j) {
            double change=err(j)-.5*(err(j+2)+err(j+3));
            if (change*obs.at(j+1).k<-.006*peak*peak && std::abs(change)>.012*peak) return true;
        }
        return false;
    }
    bool approve(const Observation::Fit& fit,double t,double trackedHz,PhaseMemory& mem,int n=0,bool calibrated=false) noexcept {
        if (obs.samples<6 || !inBand(trackedHz) || keyGap>.4 ||
            obs.lr<=0 || obs.sk<=0 || obs.lr*obs.lr<.99999*obs.xx[0]*obs.xx[1] ||
            obs.sk*obs.sk<.996*obs.kk[0]*obs.kk[1]) return false;
        const double omega=2*pi*trackedHz*.001;
        const auto b=fit.bass[0], k=fit.key;
        const double bb=b.energy(),kk=k.energy();
        if (fit.residual>.013 || std::min(bb,kk)<.000024 ||
            std::min(bb,kk)<.05*std::max(bb,kk) ||
            fit.bass[1].energy()+fit.bass[2].energy()>.65*bb) return false;
        if (n>0) {
            const auto back=sub.solve(n-3,omega);
            const auto prev=back.bass[0];
            const double cycles=n*obs.ms*trackedHz*.001;
            const bool familiar=strategy==2 && history.count>=2 && history.agrees(frequency);
            const double drift=std::hypot(b.i-prev.i,b.q-prev.q);
            if (drift>(cycles<.5?.024:.065)*std::sqrt(bb) ||
                (cycles<.5 && fit.residual>(familiar?.000002:.00000035))) return false;
        }
        const double dot=b.i*k.i+b.q*k.q, cross=b.i*k.q-b.q*k.i;
        if (std::abs(dot)<(.998-.135*strength)*std::sqrt(bb*kk)) return false;
        for (size_t c=0;c<2;++c) {
            const double a=obs.xx[c],v=obs.kk[c];
            if (std::min(a,v)<1.e-6*obs.samples ||
                (!calibrated && obs.xk[c]*(dot<0?-1:1)<.25*std::sqrt(a*v))) return false;
        }
        if (dot<0 && !continuous && t-entry>=4.5 && b1>=18. && closing(trackedHz)) return false;
        done=true;verdict=dot<0?-1:1;
        frequency=trackedHz;
        learning=strategy && dot<0 && !continuous && b1>16 && limit-entry>=41.5;
        if (strategy && !learning) profile.reset();
        double theta=std::atan2(cross,dot);
        bool ready=true;
        if (strategy==2) {
            if (dot>=0) history={};
            else ready=history.learn(frequency,theta);
        }
        const int pitch=int(std::round(frequency*10))*verdict;
        if (!mem.allow(pitch) || !ready || t>limit-9.) {rot.stop(2.5);return true;}
        const bool sustain=continuous && mayHold;
        if (sustain && rot.held && std::cos(rot.theta-theta)>.9998) return true;
        if (rot.held) {rot.stop(2.5);return true;}
        rot.arm(fit,obs,omega,theta,t,limit,sustain,continuous,true,natural,true,n>0 && !continuous);
        return true;
    }
    void examineSub(double t,PhaseMemory& mem) noexcept {
        const double age=t-entry;
        if (b1>16. && profile.collect(obs,t) && !continuous && age<3.5 &&
            std::abs(t-profile.anchor)<3.3 && std::abs(profile.start-b1)<.15) {
            const auto prior=profile.project(t);
            if (approve(prior,t,profile.hz,mem,0,profile.confirmed)) {
                profile.matched=true;
                if (rot.on && !rot.held && profile.noteEnd>t+15.)
                    rot.end=std::min(rot.end,profile.noteEnd-t);
                return;
            }
        }
        const auto& low=sub.low;
        if (age>34 || t>limit-9.) {
            done=true;history={};rot.stop(2.5);mem.allow(0);
            learning=!continuous && b1>16 && limit-entry>=41.5 && age>33 && keyGap>1.5;
            return;
        }
        // Estimate the key independently of the bass, including the key
        // history under the kick. At Free 0 both must accumulate in real time.
        if (!frequency && low.count>=28 && (low.count>=56 || low.count%4==0)) {
            const int len=std::min(60,low.count-4);
            const int d=keyLag(std::min(11,len/5));
            const double candidate=low.pitch(len,d,&Observation::Frame::k,len>=48?.005:.0001);
            if (inBand(candidate)) {
                frequency=candidate;
                if (strategy==2 && rot.held && !history.agrees(frequency)) rot.stop(2.5);
                const auto f=low.pitch(len,d,&Observation::Frame::x,.001);
                continuous=entry==0 && std::abs(f-frequency)<.03*frequency;
            }
        }
        if ((frequency && earlyTone(t,frequency,mem,false)) || sweepVote(t,mem) || !frequency) return;
        // Avoid fitting the onset across the FIR support. Short clean fits
        // must agree extremely closely. Later attempts move past the attack.
        const auto count=[&](double cycles) {
            return std::clamp(int(std::ceil(cycles*1000./(obs.ms*frequency))),12,104);
        };
        // For a genuinely unbroken carrier the FIR has an observed history
        // already. Confirm the post-entry samples independently before using
        // it. No samples before a trigger exist in this analysis.
        const int ready=int(std::floor((age-1.10)/obs.ms))-3*(sub.span-1);
        if (continuous && b1>18. && age>=1.05 && age<1.55+obs.ms) {
            const int live=std::max(4,int(std::min(1.3,age)/obs.ms));
            const auto pitch=obs.pitch(live,live/4,&Observation::Frame::x,.00001);
            if (std::abs(pitch-frequency)<.025*frequency &&
                subVote(t,count(.78),mem)) return;
        }
        const bool known=strategy==2 && history.count>=2 && history.agrees(frequency);
        const int quick=count(known?.255:.28), normal=count(.515), full=count(.735);
        if (ready<quick || ready<=seen) return;
        seen=ready;
        if (ready==quick || ready==count(.35) || ready==normal || ready==full || ready==full+12 || ready==full+24)
            subVote(t,std::min(ready,full),mem);
    }
    void examine(Stereo x,Stereo k,double t,PhaseMemory& mem) noexcept {
        // Wait inside the permission interval for the actual bass. Starting
        // at zero is legal, but estimating a frequency takes past samples.
        if (t>=0 && !arrived && std::max(std::abs(x[0]),std::abs(x[1]))>.002) {
            arrived=true;
            entry=t<.75 ? 0. : t;
            obs.clear();
        }
        if (!obs.push(x,k,arrived && t-entry>=(strategy && profile.valid?.31:.8))) return;
        if (strategy) sub.push(obs);
        if (t<0) {
            // If carrying across a true sustained tone, recheck the new key
            // under the kick, well before B1. Gaps never inherit the lock.
            if (strategy && rot.held && elapsed>12 && elapsed<13 && sub.low.count>=24) {
                const auto f=sub.low.pitch(24,5,&Observation::Frame::k,.0001);
                if (!inBand(f) || (strategy==2 && !history.agrees(f))) {
                    history={};rot.stop(2.5);
                }
            }
            if (rot.held && elapsed>18 && elapsed<19 && obs.count>=60) {
                double xx=0,kk=0,xk=0;
                for (int i=0;i<60;++i) {
                    auto z=obs.at(i);xx+=z.x*z.x;kk+=z.k*z.k;xk+=z.x*z.k;
                }
                if (xk>=-.86*std::sqrt(xx*kk) || kk<1.e-4) rot.stop(3.);
            }
            return;
        }
        if (!arrived) return;
        if (strategy) {examineSub(t,mem);return;}
        if (!frequency) {
            if (obs.count<28) return;
            const int length=obs.count>=64 ? 64 : 24;
            const int lag=keyLag(length==64 ? 11 : 5);
            frequency=obs.pitch(length,lag,&Observation::Frame::k,length==64?.004:.00002);
            const double dryPitch=obs.pitch(length,lag,&Observation::Frame::x,.0001);
            continuous=frequency>0 && std::abs(dryPitch-frequency)<.03*frequency;
            if (!inBand(frequency)) {
                frequency=0;
                if (t-entry>=26. || t>=limit-9.) {done=true;rot.stop(3.);mem.allow(0);}
                return;
            }
        }
        if (keyGap>.65 || t-entry<.75+obs.ms) return;
        if (earlyTone(t,frequency,mem,true) || sweepVote(t,mem)) return;
        ++seen;
        if (seen==4 || seen==6 || seen==8 || seen==10 || seen==14 || seen==22 || seen==30) {
            if (verify(std::min(seen,seen<=10?4:seen<16?6:14),false,t,mem)) return;
        }
        if (!continuous && (seen==8 || seen==10 || seen==12) &&
            seen*obs.ms*frequency>=76 && verify(seen,true,t,mem)) return;
        const int early=std::clamp(int(std::ceil(365./(frequency*obs.ms))),16,80);
        if (seen==early && verify(early,true,t,mem)) return;
        const auto need=std::clamp(int(std::ceil(650./(frequency*obs.ms))),24,94);
        if (seen==need || seen==need+10) {
            if (verify(seen,true,t,mem)) return;
        }
        if (seen>=need+10 || t-entry>29.) {done=true;rot.stop(3.);mem.allow(0);}
    }
    double process(Stereo dry,Stereo key,Stereo& y,PhaseMemory& memory) noexcept {
        if (!tracking && !rot.on) return 0.;
        keyGap=std::max(std::abs(key[0]),std::abs(key[1]))<.0005 ? keyGap+obs.step : 0.;
        if (rot.held) heldTail=true;
        if (rot.on && (rot.selective || rot.held || !natural)) {
            // A strong constructive segment vetoes an old decision under the
            // kick. Allow brief sign disagreement around a shared crossing.
            const double dot=.5*(dry[0]*key[0]+dry[1]*key[1]);
            // Bright partials can temporarily invert the broadband sign near
            // a zero of the sub. Require both sources to have real level.
            const bool clear=rot.selective ?
                dot>0 && std::abs(dry[0]+dry[1])>.86*rot.peak &&
                         std::abs(key[0]+key[1])>1.10*rot.keyPeak :
                dot>.12*rot.peak*rot.peak;
            reinforcing=clear ? reinforcing+obs.step : 0.;
            if (reinforcing>=.55) {rot.stop(2.5);forget();}
        }
        if (elapsed>=b1+limit) {
            if (!done && tracking) {history={};memory.allow(0);rot.stop(2.5);}
            done=true;
            if (!heldTail && !rot.held && elapsed>=priorEnd) {tracking=rot.on=false;rot.weight=0;return 0.;}
        }
        if (tracking && !done) examine(dry,key,elapsed-b1,memory);
        else if (learning && obs.push(dry,key,false)) {
            sub.push(obs);
            if (profile.now.n<12) profile.now.push(obs.at(0).x,obs.at(0).k);
            if (elapsed-b1-entry>=41.) {
                profile.finish(obs,sub,elapsed-b1,frequency,band.search.low,std::min(160.,band.search.high));
                learning=false;
            }
        }
        if (!heldTail && !rot.held && elapsed<b1 && elapsed>=priorEnd) rot.on=false;
        rot.followKey(key);
        if (!rot.held && rot.on && keyGap>(rot.selective && !continuous?.33:.8) && rot.end-rot.age>9.) {
            if (rot.age<=rot.begin) rot.on=false;
            else rot.stop(rot.selective && !continuous?4.4:4.);
        }
        if (elapsed>expiry) rot.stop(3.);
        rot.process(dry,y);
        // In a long window, remember the last fully observed note length
        // only as an upper bound on the next verified handoff.
        const bool measureEnd=strategy && profile.captured && profile.valid && !rot.held &&
                              !profile.noteEnd && elapsed<b1+std::min(limit,165.);
        if (measureEnd) {
            tailQuiet=std::max(std::abs(dry[0]),std::abs(dry[1]))<.00005 ? tailQuiet+obs.step : 0.;
            if (tailQuiet>.28) profile.noteEnd=elapsed-b1-tailQuiet;
        }
        if (!rot.on) heldTail=false;
        elapsed+=obs.step;
        if (done && !rot.on && !learning && !measureEnd) tracking=false;
        return rot.weight;
    }
};
} // namespace fusion
