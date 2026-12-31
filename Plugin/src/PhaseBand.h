#pragma once
#include <algorithm>
#include <cmath>

namespace fusion {
struct PhaseBand {
    struct Edges {double low,high;};
    static constexpr double floorHz=24., ceilingHz=210.;
    double centre=60., width=46., radius=0.;
    Edges search{37.,83.};
    bool clipped=false;
    static PhaseBand make(double f,double hzWidth,double semitones=0.) noexcept {
        PhaseBand result;
        result.centre=f;
        result.radius=semitones;
        result.width=hzWidth;
        Edges e{f-.5*hzWidth,f+.5*hzWidth};
        if (semitones>0.) {
            const double ratio=std::exp2(semitones/12.);
            e={f/ratio,f*ratio};
            result.width=e.high-e.low; // manual filter Q uses the full span
        }
        result.search={std::max(floorHz,e.low),std::min(ceilingHz,e.high)};
        result.clipped=result.search.low!=e.low || result.search.high!=e.high;
        return result;
    }
    bool contains(double f) const noexcept {
        // Preserve the estimator tolerance and the exact existing Hz predicate.
        return f>=floorHz && f<=ceilingHz && (radius>0.
            ? f>=search.low-.02 && f<=search.high+.02
            : std::abs(f-centre)<=.5*width+.02);
    }
    // Half-power points of the manual band-pass, including bilinear warping.
    // These describe its response. Only Guard has a hard search interval.
    Edges manual(double sampleRate) const noexcept {
        constexpr double piValue=3.14159265358979323846;
        const double scale=(sampleRate>0?sampleRate:44100.)/piValue;
        const double t=std::tan(centre/scale);
        const double half=.5*width/centre;
        const double ratio=std::sqrt(1.+half*half)+half;
        return {scale*std::atan(t/ratio),scale*std::atan(t*ratio)};
    }
};
} // namespace fusion
