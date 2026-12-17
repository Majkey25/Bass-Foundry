#pragma once
#include "Engine.h"
#include <complex>

namespace bf {
// The editor models the linear section between the envelope filter and echo.
// Use a private set of coefficients so the UI never reads the running filters.
class ToneResponse {
    Engine eq;
    struct Bands {
        std::complex<double> low, band, high;
    };
    static Bands response(const Svf &f, double frequency) {
        const std::complex<double> s(0, frequency / f.g);
        const auto low = 1.0 / (1.0 + double(f.k) * s + s * s);
        return {low, double(f.k) * s * low, s * s * low};
    }

  public:
    ToneResponse(const Values &v, float sampleRate) {
        eq.rate = sampleRate;
        eq.update(v);
    }

    float magnitude(float hz) const {
        const double w = std::tan(double(pi) * hz / eq.rate);
        const auto bass = response(eq.bassEq, w), treble = response(eq.airEq, w);
        const auto a = 1.0 + double(eq.bass) * bass.low + double(eq.lowSlope) * bass.band;
        const auto b = 1.0 + double(eq.body) * response(eq.bodyEq, w).band;
        const auto c = 1.0 + double(eq.bite) * response(eq.biteEq, w).band;
        const auto d = 1.0 + double(eq.treble) * treble.high + double(eq.highSlope) * treble.band;
        const double air = eq.p[Air] * .01;
        const auto cab = air + (1.0 - air) * response(eq.cab, w).low;
        return db(float(std::abs(a * b * c * d * cab)));
    }
};
} // namespace bf
