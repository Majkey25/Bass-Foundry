#pragma once
#include <random>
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

template <typename CheckHost>
void checkBank(const juce::AudioBuffer<float> &input, double sr, juce::File out, CheckHost checkHost) {
    using namespace juce;
    using namespace bf;
    auto require = [](bool ok, const char *why) {
        if (!ok)
            throw std::runtime_error(why);
    };
    checkResponse();
    checkVoices();
    Foundry p;
    p.prepareToPlay(sr, 128);
    MidiBuffer m;
    for (int s = 0; s < 2; s++) {
        Foundry::set(*p.state.getParameter("channel"), float(s));
        int id = 0;
        for (auto &patch : bank(s)) {
            p.factory(s, id);
            auto v = p.slot[s].values();
            for (int i = 0; i < Count; i++)
                require(std::abs(v[i] - patch.values[i]) < .01f, "preset changed");
            p.prepareToPlay(sr, 128);
            AudioBuffer<float> a;
            a.makeCopyOf(input);
            for (int n = 0; n < a.getNumSamples(); n += 128) {
                AudioBuffer<float> part(a.getArrayOfWritePointers(), 2, n,
                                        std::min(128, a.getNumSamples() - n));
                p.processBlock(part, m);
            }
            for (int c = 0; c < 2; ++c)
                for (int j = 0; j < a.getNumSamples(); ++j)
                    require(std::isfinite(a.getSample(c, j)) && std::abs(a.getSample(c, j)) <= .881f,
                            "invalid signal");
            require(a.getMagnitude(0, a.getNumSamples()) > .0001f, "silent factory preset");
            checkHost(p, s, a);
            std::cout << s << " " << id << " " << patch.name << " peak "
                      << bf::db(a.getMagnitude(0, a.getNumSamples())) << " rms "
                      << bf::db(a.getRMSLevel(0, 0, a.getNumSamples())) << std::endl;
            auto f = out.getChildFile(String(s) + "-" + String(id) + ".wav");
            f.deleteFile();
            std::unique_ptr<OutputStream> dest = f.createOutputStream();
            auto opts =
                AudioFormatWriter::Options{}.withBitsPerSample(24).withSampleRate(sr).withNumChannels(2);
            auto writer = WavAudioFormat().createWriterFor(dest, opts);
            require(writer && writer->writeFromAudioSampleBuffer(a, 0, a.getNumSamples()), "write preset");
            ++id;
        }
    }
    p.factory(0, 2);
    p.factory(1, 3);
    Foundry::set(*p.slot[0].params[Drive], 32);
    Foundry::set(*p.slot[1].params[Drive], 78);
    // Saving only the defaults would hide dropped fields during patch recall.
    for (int i = legacyCount; i < Count; ++i) {
        const auto &d = spec[i];
        Foundry::set(*p.slot[1].params[i], d.lo + (i - legacyCount + 7) * d.step);
        require(std::abs(p.slot[1].values()[i] - d.normal) > d.step * .5f, "default in patch test");
    }
    MemoryBlock state;
    p.getStateInformation(state);
    Foundry q;
    q.setStateInformation(state.getData(), int(state.getSize()));
    require(q.label(0) == p.label(0) && q.label(1) == p.label(1) && q.channel->load() == 1, "channel state");
    for (int s = 0; s < 2; s++)
        for (int i = 0; i < Count; i++) {
            const float a = p.slot[s].values()[i], b = q.slot[s].values()[i];
            if (a != b)
                std::cout << "recall " << s << " " << spec[i].name << " " << a << " " << b << " diff "
                          << (a - b) << std::endl;
            require(std::abs(a - b) < spec[i].step * .01f, "reloaded knobs");
        }
    auto name = "QA-" + Uuid().toString();
    auto temp = Foundry::library(1).getChildFile(name + ".bfpatch");
    require(p.store(1, "flying whales").failed(), "factory name collision");
    require(p.store(1, name).wasOk(), "save failed");
    require(p.store(1, name).failed(), "overwrote a patch");
    q.factory(1, 0);
    auto ok = q.recall(1, temp);
    require(temp.deleteFile(), "cleanup");
    require(ok.wasOk() && !q.isModified(1) && p.slot[1].values() == q.slot[1].values(), "user preset");
    Foundry legacy, migrated;
    for (int s : {0, 1}) {
        const auto &list = bank(s);
        const int factory = s ? 14 : 10;
        legacy.apply(s, list[size_t(factory)].name, list[1].values);
        require(legacy.factoryIndex(s) < 0 && !legacy.isModified(s), "same-name user preset");
        auto old = legacy.state.copyState().createCopy();
        old.removeProperty(s ? "dirtyUser" : "cleanUser", nullptr);
        const Identifier base(s ? "dirtyBase" : "cleanBase");
        auto text = old.getProperty(base).toString();
        int end = 0;
        for (int i = 0; i < legacyCount; ++i)
            end = text.indexOfChar(end, ',') + 1;
        old.setProperty(base, text.substring(0, end), nullptr);
        for (int i = legacyCount; i < Count; ++i) {
            const auto key = String(s ? "d_" : "c_") + spec[i].id;
            old.removeChild(old.getChildWithProperty("id", key), nullptr);
            Foundry::set(*migrated.slot[s].params[i], spec[i].hi);
        }
        AudioProcessor::copyXmlToBinary(*old.createXml(), state);
        migrated.setStateInformation(state.getData(), int(state.getSize()));
        require(migrated.factoryIndex(s) < 0 && !migrated.isModified(s), "1.1 user preset migration");
        for (int i = legacyCount; i < Count; ++i)
            require(std::abs(migrated.slot[s].values()[i] - spec[i].normal) < .001f, "stale parameter");
        migrated.factory(s, factory);
        migrated.getStateInformation(state);
        legacy.setStateInformation(state.getData(), int(state.getSize()));
        require(legacy.factoryIndex(s) == factory && !legacy.isModified(s),
                "same-name factory preset");
    }
    auto bad = out.getChildFile("bad.bfpatch");
    XmlElement patch("BASS_FOUNDRY");
    patch.setAttribute("version", 1);
    const auto legacyValues = bank(0)[0].values;
    for (int i = 0; i < legacyCount; ++i)
        patch.setAttribute(spec[i].id, double(legacyValues[i]));
    migrated.factory(0, int(bank(0).size()) - 1);
    require(patch.writeTo(bad) && migrated.recall(0, bad).wasOk() && !migrated.isModified(0),
            "legacy patch");
    for (int i = 0; i < Count; ++i)
        require(std::abs(migrated.slot[0].values()[i] - legacyValues[i]) < .001f, "legacy defaults");
    patch.setAttribute("version", 2);
    require(patch.writeTo(bad) && migrated.recall(0, bad).failed(), "accepted incomplete v2 patch");
    bad.replaceWithText("<BASS_FOUNDRY version=\"1\"/>");
    require(q.recall(1, bad).failed() && p.slot[1].values() == q.slot[1].values(), "bad preset");
    bad.deleteFile();
    // A fresh instance must reject a signal on the other interface channel.
    Foundry route;
    AudioBuffer<float> probe(2, 128);
    for (int channelIndex : {0, 1}) {
        Foundry::set(*route.state.getParameter("channel"), float(channelIndex));
        for (int sourceIndex : {0, 1}) {
            Foundry::set(*route.state.getParameter("source"), float(sourceIndex));
            route.prepareToPlay(sr, 128);
            for (int j = 0; j < 20; j++) {
                probe.clear();
                for (int i = 0; i < 128; i++)
                    probe.setSample(1 - sourceIndex, i, .3f * std::sin((j * 128 + i) * .047f));
                route.processBlock(probe, m);
                for (int c = 0; c < 2; ++c)
                    require(probe.getMagnitude(c, 0, 128) < 1.e-6f, "unselected input leaked");
            }
        }
    }
    Foundry::set(*route.state.getParameter("source"), 2.f);
    Foundry::set(*route.state.getParameter("dry"), 1.f);
    route.prepareToPlay(sr, 128);
    for (int i = 0; i < 128; i++) {
        probe.setSample(0, i, .125f);
        probe.setSample(1, i, .375f);
    }
    route.processBlock(probe, m);
    for (int c = 0; c < 2; ++c)
        for (int j = 0; j < 128; ++j)
            require(probe.getSample(c, j) == .25f, "dry sum");
    route.setPlayConfigDetails(1, 2, sr, 128);
    require(route.getTotalNumInputChannels() == 1 && route.getTotalNumOutputChannels() == 2, "mono layout");
    Foundry::set(*route.state.getParameter("source"), 1.f);
    route.prepareToPlay(sr, 128);
    for (int i = 0; i < 128; i++) {
        probe.setSample(0, i, i < 64 ? .1f : 3.f);
        probe.setSample(1, i, -.66f);
    }
    route.processBlock(probe, m);
    for (int c = 0; c < 2; ++c)
        for (int j = 0; j < 128; ++j)
            require(probe.getSample(c, j) == (j < 64 ? .1f : bf::ceiling(3.f)), "mono or dry guard");
    // Compare the transition against two continuously running single-channel instances.
    Foundry left, right, both;
    Foundry::set(*right.state.getParameter("channel"), 1.f);
    for (auto *host : {&left, &right, &both})
        host->prepareToPlay(sr, 128);
    AudioBuffer<float> a(2, 128), b(2, 128);
    for (int j = 0; j < 30; ++j) {
        if (j == 12)
            Foundry::set(*both.state.getParameter("channel"), 1.f);
        probe.clear();
        for (int i = 0; i < 128; i++)
            probe.setSample(0, i, .034f * std::sin((j * 128 + i) * .014f));
        a.makeCopyOf(probe);
        b.makeCopyOf(probe);
        left.processBlock(a, m);
        right.processBlock(b, m);
        both.processBlock(probe, m);
        for (int c = 0; c < 2; ++c)
            for (int i = 0; i < 128; ++i) {
                const auto u = std::clamp(float((j - 12) * 128 + i + 1) / float(.01 * sr), 0.f, 1.f);
                require(std::abs(probe.getSample(c, i) - std::lerp(a.getSample(c, i), b.getSample(c, i), u)) <
                            .00005f,
                        "channel crossfade");
            }
    }
    std::cout << "Input isolation, dry sum and 10 ms transition passed." << std::endl;

    require(!q.isModified(1), "unchanged user preset");
    Foundry::set(*q.slot[1].params[Drive], 11);
    require(q.isModified(1), "unsaved user edits");
    q.getStateInformation(state);
    Foundry reopened;
    reopened.setStateInformation(state.getData(), int(state.getSize()));
    require(reopened.isModified(1), "lost user edits on reopen");
    Foundry::set(*reopened.slot[1].params[Drive], 78);
    require(!reopened.isModified(1), "incorrect edit marker on revert");
    std::mt19937 rng(123);
    for (int rate : {44100, 48000, 88200, 96000, 192000}) {
        bf::Line delay;
        delay.init(float(rate));
        delay.data.front() = .75f;
        delay.data.back() = -.25f;
        delay.pos = 625;
        for (float offset : {625.f, std::nextafter(625.f, 626.f), 625.0005f, 625.25f, 626.f})
            require(std::abs(delay.read(offset) - (.75f - (offset - 625.f))) < 1.e-6f,
                    "fractional delay wrap");
        Engine e;
        e.init(float(rate));
        for (int j = 0; j < 320; j++) {
            auto v = bank(j % 2)[0].values;
            for (int i = 0; i < Count; i++)
                v[i] = (rng() & 1) ? spec[i].lo : spec[i].hi;
            for (int i = 0; i < 257; ++i) {
                auto [l, r] = e.run(float(int(rng() % 2048) - 1024) / 1024.f, v);
                require(std::isfinite(l) && std::isfinite(r) && std::abs(l) < 1e4f && std::abs(r) < 1e4f,
                        "unstable DSP");
            }
        }
    }
    p.factory(0, 0);
    p.factory(1, 0);
    p.prepareToPlay(sr, 128);
    const auto start = Time::getMillisecondCounterHiRes();
    AudioBuffer<float> block(2, 128);
    for (int j = 0; j < 2400; ++j) {
        if (j % 80 == 0)
            Foundry::set(*p.state.getParameter("channel"), float((j / 80) % 2));
        for (int i = 0; i < 128; ++i) {
            block.setSample(0, i, .09f * std::sin((j * 128 + i) * .0103f));
            block.setSample(1, i, .65f);
        }
        p.processBlock(block, m);
        require(block.getMagnitude(0, 128) <= .881f, "switch overshoot");
    }
    std::cout << "Both states, user patches, invalid input and rate stress passed. Average 128-frame block "
              << (Time::getMillisecondCounterHiRes() - start) / 2400 << " ms" << std::endl;
}
