#pragma once
#include <algorithm>
#include <array>
#include <cmath>
#include <numbers>

namespace fusion {
constexpr double pi = std::numbers::pi_v<double>;
constexpr double unit(double x) noexcept { return std::clamp(x, 0., 1.); }
constexpr double fade(double x) noexcept {
    x = unit(x);
    return x * x * (3 - 2 * x);
}

// Only the non-trivial knots of the measured B1 gain. No audio in the preset.
// 40 ms and all subsequent samples are unity before the Fusion control.
constexpr std::array<double, 11> times {0, 2, 5, 8, 11, 15, 20, 25, 30, 35, 40};
using Curve = std::array<double, times.size() - 1>;
constexpr Curve dna { .2666423695459406, .3456330544996358, .45184020076863457,
    .5214315179964354, .6354224032251954, .7395517462400791, .8164974656516435,
    .8918369782479585, .9503015218765277, .9903697825416083 };

inline double recovery(double t, double amount, const Curve& shape) noexcept {
    if (t >= 58) return 1.;
    double base = 1.;
    for (size_t i = 0; i < shape.size(); ++i) {
        if (t < times[i+1]) {
            auto a = shape[i], b = i+1 < shape.size() ? shape[i+1] : 1.;
            base = a + (b-a)*unit((t-times[i])/(times[i+1]-times[i]));
            break;
        }
    }
    const double tight = t <= 30 ? .5 : .25*(1+std::cos(pi*(t-30)/28));
    return base * (1-(1-amount)*tight);
}

struct Timing {
    double b1 = 15000./207, attack = 2., scale = 1.;
    static Timing make(double bpm, double offset, double attackMs) noexcept {
        const double q = 15000. / bpm;
        // Never stretch the recovery into the second sixteenth.
        const double first = q + offset;
        return { first, std::min(first * .45, attackMs), std::min(1., (2*q-first)/60.) };
    }
    double position(double elapsed) const noexcept { return (elapsed-b1)/scale; }
    double gain(double elapsed, double amount, const Curve& shape, double start=1.) const noexcept {
        if (elapsed < 0) return 1.;
        if (elapsed < attack) return start * (1 - fade(elapsed / attack));
        // The recording has a MIDI gap here. This bridge is a design choice.
        if (elapsed < b1)
            return shape[0]*(.5+.5*amount)*fade(1-(b1-elapsed)/std::min(b1*.45,12.));
        return recovery(position(elapsed), amount, shape);
    }
};

struct Detector {
    int quiet = 0, inhibit = 0;
    bool ready = true;

    bool step(double level, double threshold, int quietSamples, int holdSamples) noexcept {
        if (inhibit > 0) --inhibit;
        if (level < threshold * .5) {
            if (quiet < quietSamples) ++quiet;
            if (quiet >= quietSamples) ready = true;
        } else quiet = 0;
        if (level < threshold || !ready) return false;
        // Consume a second peak even during holdoff. A sustained key is one hit.
        ready = false;
        if (inhibit) return false;
        inhibit = holdSamples;
        return true;
    }
};
} // namespace fusion
