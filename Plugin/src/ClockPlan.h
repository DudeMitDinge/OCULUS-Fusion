#pragma once
#include "Contour.h"
#include <cstdint>

namespace fusion {
// A single snapshot per trigger. Time origin is always that trigger. The
// three processors only share the host clock and the audio input.
struct ClockPlan {
    double bpm=207, bar=4, q=15000./207, start=15000./207, end=start+60;
    double period=4*q, spaceStart=q,spaceScale=1,spaceDuration=56;
    double prior=0;
    Timing duck{};
    int timing=0, window=0, phase=0, spaceMode=0;
    bool sustain=false;
    uint64_t stamp=0;
    // Both audio and preset thumbnails use the selected division with the
    // current transport, fade and offset. A quarter keeps the original B1.
    void setDuckTiming(int mode,double freeMs,double offset,double fadeMs) noexcept {
        const double rates[]{q,2*q,4*q,8*q,4*q*bar,freeMs};
        period=rates[mode];
        const double scale=period/(mode==5 ? 60000./207 : 4*q);
        const double base=period*.25;
        const double entry=base+std::clamp(offset,-.8*base,.8*base);
        duck={entry,std::min(entry*.45,fadeMs),std::min(scale,(2*base-entry)/60.)};
    }
    double length() const noexcept {return end-start;}
    double span() const noexcept {return std::max(q*4,end);}
    double spacePosition(double elapsed) const noexcept {return (elapsed-spaceStart)/spaceScale;}
    bool matches(const ClockPlan& b) const noexcept {
        return stamp==b.stamp && std::abs(bpm-b.bpm)<.0001 && std::abs(bar-b.bar)<.0001 &&
            std::abs(start-b.start)<.0001 && std::abs(end-b.end)<.0001 &&
            std::abs(duck.b1-b.duck.b1)<.0001;
    }
};
} // namespace fusion
