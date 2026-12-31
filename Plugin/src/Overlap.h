#pragma once
#include "Guard.h"

namespace fusion {
inline double power(Stereo x) noexcept {return .5*(x[0]*x[0]+x[1]*x[1]);}

// Unity-peak band-pass with a zero at DC and Nyquist. Stable for fixed
// coefficients, designed once per hit. No changes to the dry path.
struct Band {
    double b=0, a1=0, a2=0;
    struct State {double s1=0, s2=0;};
    std::array<State,2> key{}, bass{};

    void tune(double hz, double q, double rate) noexcept {
        const double w=2*pi*hz/rate, alpha=std::sin(w)/(2*q);
        b=alpha/(1+alpha);
        a1=-2*std::cos(w)/(1+alpha);
        a2=(1-alpha)/(1+alpha);
    }
    Stereo run(Stereo in, std::array<State,2>& state) noexcept {
        for (size_t c=0;c<2;++c) {
            const double x=in[c];
            auto& s=state[c];
            double y=b*x+s.s1;
            s.s1=s.s2-a1*y;
            s.s2=-b*x-a2*y;
            in[c]=y;
        }
        return in;
    }
};

struct OverlapSettings {
    int phaseMode=0;
    double angle=0, centre=60, width=46, phaseAmount=1;
    double spaceAmount=0, low=32, high=130, release=12;
};

struct Overlap {
    // The overlap detector and the applied cut have different bandwidths.
    // Narrow analysis selects a region; the wider synthesis path settles in B1.
    struct Cell {
        Band probe, bell;
        double keyPower=0,bassPower=0,weight=0,target=0;
    };
    std::array<Cell,16> cells {};
    Band sub;
    Stereo history{};
    double coeff=0, rise=0, fall=0, energy=0, dryFollow=0;
    double keyTail=0, bassTail=0;
    int keyQuiet=0,bassQuiet=0,hold=0,interval=0,next=0;
    double phase=0, space=0;
    OverlapSettings setting{};

    void start(OverlapSettings params, double rate) noexcept {
        *this = {};
        setting=params;
        if (!params.phaseMode && !params.spaceAmount) return;
        auto smooth = [rate](double ms){return 1-std::exp(-1000/(ms*rate));};
        rise=smooth(1.8);
        fall=smooth(params.release);
        energy=smooth(6.);
        dryFollow=smooth(.55);
        interval=std::max(1,int(rate*.0005));
        hold=interval;
        if (params.phaseMode==1) {
            sub.tune(params.centre,params.centre/params.width,rate);
            const double tangent=std::tan(pi*params.centre/rate);
            coeff=(tangent-1)/(tangent+1);
        }
        if (params.spaceAmount) {
            const double ratio=std::pow(params.high/params.low,1./(cells.size()-1));
            double f=params.low;
            for (auto& cell:cells) {
                cell.probe.tune(f,4.8,rate);
                cell.bell.tune(f,2.4,rate);
                f*=ratio;
            }
        }
    }

    void focus() noexcept {
        double pk=1.e-12,pb=1.e-12;
        for (auto& cell:cells) {
            pk=std::max(pk,cell.keyPower);
            pb=std::max(pb,cell.bassPower);
        }
        // Shared peak evidence falls quickly when the spectral peaks diverge.
        // Normalise the sum, so adjacent cells cannot each apply a full cut.
        double total=0,best=0;
        for (auto& cell:cells) {
            const double match=(cell.keyPower/pk)*(cell.bassPower/pb);
            best=std::max(best,match);
            cell.target=match*match*match;
            total+=cell.target;
        }
        const double common=std::min(pk,pb);
        const double scale=fade((best-.16)/.68)*common/(common+.00012)/std::max(total,1.e-8);
        for (auto& cell:cells) cell.target*=scale;
    }

    void reduce(Stereo& y,Stereo key,double window) noexcept {
        // Raw activity limits the tail from the first silent key samples.
        // Internal analysis ringing must not keep recharging the release.
        auto activity=[this](Stereo v,int& quiet,double& tail,double release) {
            if (power(v)>1.e-6) quiet=0;
            else if (quiet<=hold) ++quiet;
            tail+=(quiet<=hold ? rise*(1.-tail) : -release*tail);
        };
        activity(key,keyQuiet,keyTail,fall);
        activity(y,bassQuiet,bassTail,dryFollow);
        Stereo diff{};
        double amount=0;
        for (auto& cell:cells) {
            const auto k=cell.probe.run(key,cell.probe.key);
            const auto x=cell.probe.run(y,cell.probe.bass);
            cell.keyPower+=energy*(power(k)-cell.keyPower);
            cell.bassPower+=energy*(power(x)-cell.bassPower);
            cell.weight+=rise*(cell.target-cell.weight);
            amount+=cell.weight;
            const auto part=cell.bell.run(y,cell.bell.bass);
            for (size_t c=0;c<2;++c) diff[c]+=cell.weight*part[c];
        }
        if (--next<=0) {
            if (keyQuiet<=hold) focus();
            next=interval;
        }
        const double cut=.95*setting.spaceAmount*window*keyTail*bassTail;
        space=cut*amount;
        for (size_t c=0;c<2;++c) y[c]-=cut*diff[c];
    }

    Stereo spacePath(Stereo dry,Stereo key,double t,double length) noexcept {
        space=0;
        if (setting.spaceAmount && t<length)
            reduce(dry,key,fade(t/4)*fade((length-t)/12));
        return dry;
    }
    Stereo manual(Stereo dry,double t,double length) noexcept {
        phase=0;
        auto y=dry;
        if (setting.phaseMode==1 && t<length) {
            const double window=fade(t/std::min(4.,length*.25))*fade((length-t)/std::min(12.,length*.4));
            const auto part=sub.run(dry,sub.bass);
            double mix=window*setting.phaseAmount;
            const double radians=mix*setting.angle*pi/180.;
            const double rotI=std::cos(radians)-1, rotQ=-std::sin(radians);
            // The one-pole allpass gives -90 degrees only at the centre.
            // Mix the *difference*, never an entire delayed bass track.
            for (size_t c=0;c<2;++c) {
                const double quad=coeff*part[c]+history[c];
                history[c]=part[c]-coeff*quad;
                y[c]+=rotI*part[c]+rotQ*quad;
            }
            if (setting.angle!=0) phase=mix;
        }
        return y;
    }
};
} // namespace fusion
