#pragma once
#include "Bank.h"
#include <algorithm>
#include <cmath>

namespace bf {
constexpr float pi = 3.14159265359f;
inline float gain(float db) noexcept {
    return std::exp2(db / 6.02059991f);
}
inline float db(float v) noexcept {
    return 6.02059991f * std::log2(std::max(v, 1.e-7f));
}
inline float ceiling(float x) noexcept {
    const float a = std::abs(x);
    return a <= .70f ? x : std::copysign(.70f + .18f * std::tanh((a - .70f) / .18f), x);
}
// Topology-preserving state-variable filter. Coefficients change at control rate.
struct Svf {
    float g = 0, k = 1.414214f, a = 1, s1 = 0, s2 = 0, high = 0, peak = 0;
    void set(float hz, float rate, float damp = 1.414214f) {
        g = std::tan(pi * std::min(.455f, hz / rate));
        k = damp;
        a = 1 / (1 + g * (g + k));
    }
    float run(float x) noexcept {
        float v1 = (s1 + g * (x - s2)) * a;
        float v2 = s2 + g * v1;
        s1 = 2 * v1 - s1;
        s2 = 2 * v2 - s2;
        peak = k * v1;
        high = x - v2 - peak;
        return v2;
    }
};
struct Line {
    std::vector<float> data;
    int pos = 0;
    void init(float rate, float seconds = .36f) {
        resize(size_t(rate * seconds) + 8);
    }
    void resize(size_t samples) {
        data.assign(samples, 0);
        pos = 0;
    }
    float oldest() const noexcept {
        return data[size_t(pos)];
    }
    float read(float offset) const noexcept {
        // All taps are shorter than the allocated delay. Wrap integer indices only.
        // Adding a tiny negative fraction to a large float can round to size().
        const int whole = int(offset);
        const int length = int(data.size());
        const float fraction = offset - float(whole);
        int recent = pos - whole;
        if (recent < 0)
            recent += length;
        const int previous = (recent == 0 ? length : recent) - 1;
        return std::lerp(data[size_t(recent)], data[size_t(previous)], fraction);
    }
    void push(float v) noexcept {
        data[size_t(pos)] = v;
        if (++pos == int(data.size()))
            pos = 0;
    }
};
// Crossfade two stationary taps. A moving read head can pitch-bend the repeats
// or stop on one sample during automation.
struct EchoTap {
    float current = 0, target = 0, mix = 1;
    float read(const Line &line, float offset, float step) noexcept {
        if (current == 0)
            current = offset;
        if (mix >= 1 && current != offset) {
            target = offset;
            mix = 0;
        }
        const float a = line.read(current);
        if (mix >= 1)
            return a;
        mix = std::min(1.f, mix + step);
        if (mix == 1)
            current = target;
        return std::lerp(a, line.read(target), mix);
    }
};

// Four damped, orthogonally mixed delay lines. The side signal has no
// direct feed, so summing the room to mono keeps the initial attack.
struct Room {
    struct Path {
        Line delay;
        float samples = 0, damping = 0, feedback = 0;
    };
    std::array<Path, 4> paths;
    float pole = 0, rate = 0, lastDecay = 0;
    void init(float sr) {
        rate = sr;
        pole = 1 - std::exp(-2 * pi * 4600 / sr);
        constexpr float times[]{.0297f, .0371f, .0411f, .0533f};
        for (size_t i = 0; i < paths.size(); ++i) {
            // Room taps are fixed at whole samples. The next write replaces the exact delayed sample.
            paths[i].samples = std::max(1.f, std::round(sr * times[i]));
            paths[i].delay.resize(size_t(paths[i].samples));
        }
    }
    void setDecay(float seconds) noexcept {
        if (rate == 0 || std::abs(seconds - lastDecay) < .001f)
            return;
        lastDecay = seconds;
        for (auto &p : paths)
            p.feedback = gain(-60 * p.samples / (rate * seconds));
    }
    std::pair<float, float> run(float x) noexcept {
        float sum = 0;
        for (auto &p : paths) {
            p.damping += pole * (p.delay.oldest() - p.damping);
            sum += p.damping;
        }
        for (auto &p : paths)
            p.delay.push(.5f * x + p.feedback * (p.damping - .5f * sum));
        return {.5f * sum, paths[0].damping + paths[2].damping - .5f * sum};
    }
};
struct Engine {
    float rate = 48000, gateLevel = 0, open = 1, detector = 0, reduction = 0, ampEnv = 0, prev = 0, phase = 0;
    float atk = 0, rel = 0, inGain = 1, outGain = 1, pressure = 0, drive = 1, norm = 1, blend = 0;
    float lowSlope = 0, highSlope = 0, bass = 0, body = 0, bite = 0, treble = 0, octaveDC = 0, slew = 0,
          smooth = 0, fast = 0, slow = 0;
    Values p{};
    std::array<float, 6> weights{};
    int tick = 0;
    bool first = true;
    Svf rumble, split, low2, high2, tight, bassEq, bodyEq, biteEq, airEq, cab, autoWah, upper, aa1, aa2, dc,
        regen, octIn;
    Line space, echo;
    EchoTap echoTap;
    Room room;
    Svf subIn, subTone, phaseIn;
    std::array<float, 4> allpass{};
    float slowEnv = 0, divisor = 1, lfoPhase = 0, lfo = 0, sweep = 0, lowGain = 1, echoOffset = 0;
    float lfoStep = 0;
    bool armed = false;
    void init(float sr) {
        *this = Engine{};
        rate = sr;
        space.init(sr);
        echo.init(sr, .76f);
        room.init(sr);
        subIn.set(200, sr);
        subTone.set(110, sr);
        phaseIn.set(190, sr);
        dc.set(16, sr);
        aa1.set(0.39f * sr, sr * 4, 1.84776f);
        aa2.set(.39f * sr, sr * 4, .76537f);
        upper.set(430, sr);
        regen.set(3500, sr);
        octIn.set(800, sr);
        fast = 1 - std::exp(-1 / (.002f * sr));
        slow = 1 - std::exp(-1 / (.062f * sr));
        slew = 1 - std::exp(-1 / (.012f * sr));
        smooth = 1 - std::exp(-16 / (.011f * sr));
    }
    void update(const Values &v) noexcept {
        const float a = first ? 1.f : smooth;
        for (int i = 0; i < Count; ++i)
            p[i] += a * (v[i] - p[i]);
        for (int i = 0; i < 6; ++i)
            weights[i] += a * ((int(v[Model]) == i ? 1.f : 0.f) - weights[i]);
        first = false;
        atk = 1 - std::exp(-1000 / (rate * p[Attack]));
        rel = 1 - std::exp(-1000 / (rate * p[Release]));
        pressure = p[Compress] * .01f;
        inGain = gain(p[Input]);
        outGain = gain(p[Output] + pressure * 5);
        drive = gain(p[Drive] * .34f);
        norm = 1 / std::pow(drive, .68f);
        blend = p[Blend] * .01f;
        rumble.set(p[Rumble], rate);
        split.set(p[Split], rate);
        low2.set(p[Split], rate);
        high2.set(p[Split], rate);
        tight.set(p[Split] * 2.3f, rate);
        // Retain the exact 1.2 coefficients at the original settings.
        const auto damping = [&](Key k, float original) {
            return std::abs(p[k] - spec[k].normal) < .0001f ? original : 1.f / p[k];
        };
        bodyEq.set(p[BodyHz], rate, damping(BodyQ, 1.2f));
        biteEq.set(p[BiteHz], rate, damping(BiteQ, 1.25f));
        cab.set(p[Cab], rate);
        // Use the band-pass term to keep each shelf monotonic through its corner.
        bassEq.set(95 / gain(.25f * p[Bass]), rate, 2);
        airEq.set(2800 * gain(.25f * p[High]), rate, 2);
        lowSlope = gain(.5f * p[Bass]) - 1;
        highSlope = gain(.5f * p[High]) - 1;
        bass = gain(p[Bass]) - 1;
        body = gain(p[Body]) - 1;
        bite = gain(p[Bite]) - 1;
        treble = gain(p[High]) - 1;
        autoWah.set(220 + 2950 * std::min(1.f, ampEnv * 9.f), rate, damping(WahQ, .56f));
        lowGain = gain(p[LowDrive] * .26f);
        lfoStep = (std::sin(2 * pi * lfoPhase) - lfo) / 16;
        lfoPhase += 16 * p[MotionRate] / rate;
        if (lfoPhase >= 1)
            lfoPhase -= 1;
        const float g = std::tan(pi * std::min(.43f, 740.f * std::exp2(1.75f * lfo) / rate));
        sweep = (1 - g) / (1 + g);
        room.setDecay(p[Decay]);
        echoOffset = rate * (v[EchoTime] == 320.f ? .320f : v[EchoTime] / 1000.f);
    }
    float distort(float x) const noexcept {
        const float d = drive * x, b = p[Bias] * .004f;
        float sum = 0;
        if (weights[0] > .0001f)
            sum += weights[0] * d / std::sqrt(1 + d * d);
        if (weights[1] > .0001f)
            sum += weights[1] * (std::tanh(d + b) - std::tanh(b));
        if (weights[2] > .0001f)
            sum += weights[2] * std::tanh(d * (1.9f + std::copysign(b, d)));
        if (weights[3] > .0001f)
            sum += weights[3] * .91f * std::tanh(5 * d + 1.5f * b * std::abs(d));
        if (weights[4] > .0001f)
            sum += weights[4] * std::sin(3.35f * std::tanh(d * 1.6f));
        if (weights[5] > .0001f)
            sum += weights[5] * (std::tanh(7 * d) - .47f * std::tanh(d));
        return sum * norm;
    }
    std::pair<float, float> run(float input, const Values &settings) noexcept {
        if ((tick++ & 15) == 0)
            update(settings);
        tick &= 15;
        float x = input * inGain;
        rumble.run(x);
        x = rumble.high;
        const float mag = std::abs(x);
        gateLevel += (mag - gateLevel) * (mag > gateLevel ? fast : slow);
        const float gateTarget =
            p[Gate] < -89.5f ? 1.f : std::clamp(gateLevel / gain(p[Gate]) - .32f, 0.f, 1.f);
        open += (gateTarget - open) * (gateTarget > open ? fast : slew);
        detector += (mag - detector) * (mag > detector ? fast : slow);
        const float excess = std::max(0.f, db(detector) + 4 + 49 * pressure);
        const float target = excess * (1 - 1 / p[Ratio]) * std::min(1.f, pressure * 5);
        reduction += (target - reduction) * (target > reduction ? atk : rel);
        x *= open * gain(-reduction);
        ampEnv += (std::abs(x) - ampEnv) * (std::abs(x) > ampEnv ? fast : slow);
        slowEnv += slow * (std::abs(x) - slowEnv);
        const float attack = std::clamp((ampEnv - slowEnv) / (.003f + ampEnv), 0.f, 1.f);
        x *= 1 + .009f * p[Punch] * attack;
        // A Schmitt trigger toggles once per positive cycle. Filter both
        // the detector and the divided square wave for single-note bass.
        const float fundamental = subIn.run(x);
        const float threshold = .0001f + .18f * ampEnv;
        if (fundamental < -threshold)
            armed = true;
        if (armed && fundamental > threshold) {
            divisor = -divisor;
            armed = false;
        }
        const float sub = subTone.run(divisor * ampEnv);
        // Phase-aligned fourth-order Linkwitz-Riley bands preserve the fundamental.
        float low = low2.run(split.run(x));
        if (p[LowDrive] > .0001f)
            low += p[LowDrive] * .01f * (.38f * std::tanh(lowGain * low) - low);
        high2.run(split.high);
        const float hi = high2.high;
        const float feed = hi - .008f * p[Tight] * tight.run(hi);
        float sat = 0;
        for (int i = 1; i <= 4; ++i)
            sat = aa2.run(aa1.run(distort(prev + (feed - prev) * (.25f * i))));
        prev = feed;
        const float octaveInput = octIn.run(x);
        const float rect = std::abs(octaveInput);
        octaveDC += fast * .17f * (rect - octaveDC);
        const float synth = std::tanh(4 * octaveInput / (.004f + ampEnv)) * ampEnv;
        float y = low * (.01f * p[Low]) + hi * (1 - blend) + sat * blend +
                  (rect - octaveDC) * p[Octave] * .015f + synth * p[Synth] * .012f;
        y += sub * p[Sub] * .012f;
        dc.run(y);
        y = dc.high;
        const float wah = autoWah.run(y);
        y += p[Filter] * .01f * (wah + .62f * autoWah.peak - y);
        const float bottom = bassEq.run(y);
        y += bass * bottom + lowSlope * bassEq.peak;
        bodyEq.run(y);
        y += body * bodyEq.peak;
        biteEq.run(y);
        y += bite * biteEq.peak;
        airEq.run(y);
        y += treble * airEq.high + highSlope * airEq.peak;
        const float voiced = cab.run(y);
        y = voiced + (y - voiced) * p[Air] * .01f;
        // Echo feedback is confined to its own line. Width is side-only above 430 Hz.
        phaseIn.run(y);
        float shifted = phaseIn.high;
        for (auto &z : allpass) {
            const float output = z - sweep * shifted;
            z = shifted + sweep * output;
            shifted = output;
        }
        y += p[Phaser] * .005f * (shifted - phaseIn.high);
        lfo += lfoStep;
        y *= 1 - p[Tremolo] * .005f * (1 - lfo);
        const float tap = echoTap.read(echo, echoOffset, 1.f / (.025f * rate));
        echo.push(regen.run(y + tap * p[Feedback] * .01f));
        y += tap * p[Echo] * .006f;
        phase += p[Speed] / rate;
        if (phase >= 1)
            phase -= 1;
        upper.run(y);
        float delayed = space.read(rate * (.013f + .0026f * std::sin(phase * 2 * pi)));
        float side = (space.read(rate * .0083f) - space.read(rate * .0157f)) * .005f * p[Width];
        space.push(upper.high);
        y += delayed * p[Chorus] * .0055f;
        const auto [reflections, spread] = room.run(upper.high);
        y += reflections * p[RoomMix] * .0035f;
        side += spread * p[RoomMix] * .0025f;
        return {(y + side) * outGain, (y - side) * outGain};
    }
};
} // namespace bf
