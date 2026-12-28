#pragma once
#include <iostream>
#include <stdexcept>
#include <string>
#include "Response.h"
// Compare the display to the actual processor with the non-linear
// and time-varying stages disabled. Both paths see identical crossovers.
inline void checkResponse() {
    using namespace bf;
    for (float rate : {44100.f, 48000.f, 96000.f}) {
        for (int side : {0, 1}) {
            auto test = bank(side)[0].values;
            test[Input] = test[Output] = test[Compress] = test[Blend] = 0;
            test[Gate] = -90;
            test[Air] = side ? 22.f : 0.f;
            if (side) {
                test[BodyQ] = 3.2f;
                test[BiteQ] = .45f;
            }
            const ToneResponse response(test, rate);
            auto flat = test;
            flat[Bass] = flat[High] = flat[Body] = flat[Bite] = 0;
            flat[Air] = 100;
            for (float hz : {50.f, 200.f, 600.f, 1600.f, 3400.f, 8000.f, 14000.f}) {
                Engine tone, reference;
                tone.init(rate);
                reference.init(rate);
                double a = 0, b = 0;
                for (int n = 0; n < int(rate * .2f); ++n) {
                    const float x = float(.01 * std::sin(6.283185307179586 * n * hz / rate));
                    const float wet = tone.run(x, test).first;
                    const float dry = reference.run(x, flat).first;
                    if (n >= int(rate * .1f)) {
                        a += wet * wet;
                        b += dry * dry;
                    }
                }
                const auto error = std::abs(10 * std::log10(a / b) - response.magnitude(hz));
                if (!std::isfinite(error) || error > .02)
                    throw std::runtime_error("EQ plot disagrees with measured filter gain");
            }
        }
    }
    std::cout << "EQ and cabinet response passed at 42 test points." << std::endl;
}

inline void checkVoices() {
    using namespace bf;
    constexpr int sr = 48000;
    auto defaults = bank(0)[0].values;
    defaults[Filter] = 45;
    defaults[Phaser] = 42;
    defaults[Tremolo] = 25;
    defaults[Echo] = 60;
    defaults[RoomMix] = 55;
    for (int k = legacyCount; k < Count; ++k) {
        Engine a, b;
        a.init(sr);
        b.init(sr);
        auto v = defaults;
        v[k] = spec[k].hi;
        double energy = 0;
        for (int n = 0; n < sr; ++n) {
            const float x = n < sr / 3 ? .13f * std::sin(n * .012f) + .04f * std::sin(n * .143f) : 0;
            const float delta = a.run(x, defaults).first - b.run(x, v).first;
            energy += delta * delta;
        }
        if (!std::isfinite(energy) || energy < .001)
            throw std::runtime_error(std::string("inactive control: ") + spec[k].id);
    }
    // Measure the divider in isolation against a known 110 Hz input.
    auto sub = bank(0)[1].values;
    sub[Sub] = 100;
    sub[Low] = 0;
    sub[Blend] = 0;
    sub[Split] = 480;
    Engine engine;
    engine.init(sr);
    std::complex<double> fundamental{}, down{};
    for (int n = 0; n < sr * 2; ++n) {
        const double phase = n * 2.0 * pi * 55 / sr;
        const double y = engine.run(float(.18 * std::sin(2 * phase)), sub).first;
        if (n >= sr) {
            down += y * std::polar(1.0, phase);
            fundamental += y * std::polar(1.0, 2 * phase);
        }
    }
    if (!(std::abs(down) > 100 && std::abs(down) > std::abs(fundamental) * 4))
        throw std::runtime_error("sub octave tracking");
    std::cout << "All twelve voicing and motion controls changed the signal. Octave divider passed.\n";
}

inline void checkRoom() {
    constexpr float seconds[]{.0297f, .0371f, .0411f, .0533f};
    for (float rate : {44100.f, 48000.f, 88200.f, 96000.f, 192000.f}) {
        bf::Room room;
        room.init(rate);
        // Before setting feedback, each path receives half the input impulse exactly once.
        for (int n = 0; n < int(rate * .054f); ++n) {
            room.run(n == 0 ? 1.f : 0.f);
            for (size_t i = 0; i < room.paths.size(); ++i) {
                const int tap = int(std::round(rate * seconds[i]));
                if (n <= tap && room.paths[i].damping != (n == tap ? .5f * room.pole : 0.f))
                    throw std::runtime_error("incorrect room delay");
            }
        }
    }
    std::cout << "Room impulse timing passed at five sample rates.\n";
}

inline void checkDsp() {
    checkResponse();
    checkVoices();
    checkRoom();
}
