#include <juce_audio_utils/juce_audio_utils.h>
#include "Plugin.h"
#include "Checks.h"
#include "Spectrum.h"
#include <iostream>
#include <stdexcept>
using namespace juce;
static void check(bool ok, const String &msg) {
    if (!ok)
        throw std::runtime_error(msg.toStdString());
}
static void checkSpectrum() {
    Foundry::Monitor tap;
    panel::Spectrum fft;
    std::array<float, panel::Spectrum::size> tone{};
    for (int i = 0; i < int(tone.size()); ++i)
        tone[i] = .25f * std::sin(i * (2 * bf::pi * 10 / tone.size()));
    tap.push(tone.data(), nullptr, int(tone.size()));
    check(tap.fifo.getNumReady() == 0, "inactive spectrum");
    tap.enabled.store(true);
    for (int n = 0; n < 8; ++n) {
        tap.push(tone.data(), n % 2 ? tone.data() : nullptr, int(tone.size()));
        fft.update(tap);
        auto peak = std::max_element(fft.levels.begin(), fft.levels.end());
        check(peak - fft.levels.begin() == 10 && std::abs(*peak + 12.0412f) < .02f, "spectrum level");
        for (int tick = 0; tick < 3; ++tick)
            check(!fft.update(tap), "spectrum flicker between large blocks");
    }
    for (int n = 0; n < 40; ++n)
        fft.update(tap);
    check(fft.levels[10] == panel::Spectrum::floorDb, "spectrum decay");
    tone.fill(0);
    tap.push(tone.data(), nullptr, 64);
    check(!fft.update(tap), "stale spectrum after silent restart");
}

static void checkControls(Foundry &p, Component &console, int side) {
    using namespace bf;
    auto *patch = console.findChildWithID("patch");
    check(patch != nullptr, "missing patch selector");
    const auto now = Time::getCurrentTime();
    const auto src = Desktop::getInstance().getMainMouseSource();
    const auto event = [&](Component *target, Point<float> down, Point<float> pos,
                           int button = ModifierKeys::leftButtonModifier) {
        return MouseEvent(src, pos, button, 0, 0, 0, 0, 0,
                          target, target, now, down, now, 1, pos != down);
    };
    const auto wheel = event(patch, {}, {});
    patch->mouseWheelMove(wheel, {0, -.2f, false, false, true});
    check(p.label(side) == bank(side)[0].name, "inertial scrolling");
    patch->mouseWheelMove(wheel, {0, -.2f, false, false, false});
    check(p.label(side) == bank(side)[1].name, "next preset");
    patch->mouseWheelMove(wheel, {0, .2f, false, false, false});
    check(p.label(side) == bank(side)[0].name, "previous preset");
    const auto tick = [&] { dynamic_cast<Timer &>(console).timerCallback(); };
    const auto *button = dynamic_cast<TextButton *>(patch);
    check(button != nullptr, "preset button");
    const auto values = p.slot[side].values();
    const auto other = p.slot[1 - side].values();
    const ToneResponse response(values, float(p.getSampleRate()));
    const auto span = std::log(std::min(20000., p.getSampleRate() * .49) / 20.);
    const auto hz = values[BodyHz];
    Point<float> start{float(144 + 672 * std::log(hz / 20) / span), 316 - 2 * response.magnitude(hz)};
    console.mouseDown(event(&console, start, start, ModifierKeys::rightButtonModifier));
    auto right = event(&console, start, start.translated(-12, 4), ModifierKeys::rightButtonModifier);
    console.mouseDrag(right);
    console.mouseUp(right);
    check(p.slot[side].values() == values, "right button edited EQ");
    console.mouseDown(event(&console, start, start));
    Foundry::set(*p.state.getParameter("channel"), float(1 - side));
    tick();
    check(button->getButtonText() == p.label(side), "channel moved during drag");
    auto drag = event(&console, start, start.translated(9, -8));
    console.mouseDrag(drag);
    console.mouseUp(drag);
    tick();
    check(button->getButtonText() == p.label(1 - side), "deferred channel change");
    Foundry::set(*p.state.getParameter("channel"), float(side));
    tick();
    const auto changed = p.slot[side].values();
    check(changed[BodyHz] > hz && std::abs(changed[Body] - values[Body] - 4) < .01f
              && other == p.slot[1 - side].values(), "EQ drag and channel automation");
    patch->mouseWheelMove(wheel, {0, -.2f, false, false, false});
    check(changed == p.slot[side].values(), "wheel replaced unsaved changes");
    const auto moveNode = [&](Key key, float dx, float dy) {
        const auto v = p.slot[side].values();
        const ToneResponse plot(v, float(p.getSampleRate()));
        Point<float> point{float(144 + 672 * std::log(v[key] / 20) / span),
                           316 - 2 * plot.magnitude(v[key])};
        console.mouseDown(event(&console, point, point));
        auto move = event(&console, point, point.translated(dx, dy));
        console.mouseDrag(move);
        console.mouseUp(move);
    };
    moveNode(BiteHz, -10, 4);
    const auto bite = p.slot[side].values();
    check(bite[BiteHz] < changed[BiteHz] && std::abs(bite[Bite] - changed[Bite] + 2) < .01f, "Bite drag");
    moveNode(Cab, 0, 18);
    check(p.slot[side].values() == bite, "vertical Cab drag");
    moveNode(Cab, 500, 0);
    check(p.slot[side].values()[Cab] == spec[Cab].hi, "Cab upper bound");
    moveNode(Cab, -500, 0);
    check(p.slot[side].values()[Cab] == spec[Cab].lo, "Cab lower bound");
    p.factory(side, 0);
}
int main(int argc, char **argv) {
    try {
        ScopedJuceInitialiser_GUI gui;
        checkSpectrum();
        check(argc >= 4, "Bench <vst3> <stereo WAV or --tone> <output folder>");
        auto path = File::getCurrentWorkingDirectory().getChildFile(argv[1]);
        auto input = File::getCurrentWorkingDirectory().getChildFile(argv[2]);
        auto out = File::getCurrentWorkingDirectory().getChildFile(argv[3]);
        check(out.createDirectory().wasOk(), "output folder");
        AudioPluginFormatManager manager;
        addDefaultFormatsToManager(manager);
        OwnedArray<PluginDescription> desc;
        for (auto *fmt : manager.getFormats())
            if (fmt->getName() == "VST3")
                fmt->findAllTypesForFile(desc, path.getFullPathName());
        check(desc.size() == 1, "No VST3 description");
        auto xml = desc[0]->createXml();
        xml->writeTo(out.getChildFile("vst.xml"));
        std::cout << xml->toString() << std::endl;
        double sr = 48000;
        AudioBuffer<float> in;
        if (String(argv[2]) == "--tone") {
            in.setSize(2, 72000);
            for (int i = 0; i < in.getNumSamples(); ++i) {
                const double t = 6.283185307179586 * i / sr;
                in.setSample(
                    0, i,
                    float(.12 * std::sin(82.41 * t) + .05 * std::sin(164.82 * t) + .04 * std::sin(821 * t)));
                in.setSample(1, i, float(.22 * std::sin(2111 * t)));
            }
        } else {
            AudioFormatManager fm;
            fm.registerBasicFormats();
            std::unique_ptr<AudioFormatReader> reader(fm.createReaderFor(input));
            check(reader != nullptr && reader->lengthInSamples > 0 &&
                      reader->lengthInSamples <= reader->sampleRate * 120,
                  "Use a short WAV file (up to 120 seconds)");
            in.setSize(2, int(reader->lengthInSamples));
            check(reader->read(&in, 0, in.getNumSamples(), 0, true, true), "Can't read input");
            sr = reader->sampleRate;
        }
        const int n = in.getNumSamples();
        auto load = [&] {
            String err;
            auto plug = manager.createPluginInstance(*desc[0], sr, 128, err);
            check(plug != nullptr, "instantiate " + err);
            plug->setPlayConfigDetails(2, 2, sr, 128);
            plug->prepareToPlay(sr, 128);
            return plug;
        };
        auto instance = load();
        const auto &params = instance->getParameters();
        auto lookup = [&](String s) {
            for (auto *q : params)
                if (q->getName(80) == s)
                    return q;
            throw std::runtime_error(("missing " + s).toStdString());
        };
        auto render = [&](AudioPluginInstance &p) {
            AudioBuffer<float> audio;
            audio.makeCopyOf(in);
            MidiBuffer midi;
            for (int pos = 0; pos < n; pos += 128) {
                AudioBuffer<float> sub(audio.getArrayOfWritePointers(), 2, pos, std::min(128, n - pos));
                p.processBlock(sub, midi);
            }
            for (int ch = 0; ch < 2; ch++)
                for (int j = 0; j < n; ++j)
                    check(std::isfinite(audio.getSample(ch, j)) && std::abs(audio.getSample(ch, j)) < .881f,
                          "invalid output");
            return audio;
        };
        auto write = [&](const AudioBuffer<float> &a, File f) {
            f.deleteFile();
            std::unique_ptr<OutputStream> stream = f.createOutputStream();
            auto opts =
                AudioFormatWriter::Options{}.withBitsPerSample(24).withSampleRate(sr).withNumChannels(2);
            auto writer = WavAudioFormat().createWriterFor(stream, opts);
            check(writer != nullptr && writer->writeFromAudioSampleBuffer(a, 0, n), "write");
        };
        auto openEditor = [](AudioProcessor &p) {
            auto close = [](AudioProcessorEditor *ui) {
                ui->processor.editorBeingDeleted(ui);
                delete ui;
            };
            std::unique_ptr<AudioProcessorEditor, decltype(close)> ui(p.createEditorAndMakeActive(), close);
            check(ui != nullptr, "missing editor");
            return ui;
        };
        std::cout << params.size() << " parameters. Delay " << instance->getLatencySamples() << std::endl;
        for (int s = 0; s < 2; s++) {
            String prefix = s ? "dirty" : "clean";
            if (s)
                lookup("Channel")->setValueNotifyingHost(1);
            auto wet = render(*instance);
            write(wet, out.getChildFile(prefix + ".wav"));
            MemoryBlock b;
            instance->getStateInformation(b);
            out.getChildFile(prefix + ".txt").replaceWithText(b.toBase64Encoding());
            auto copy = load();
            copy->setStateInformation(b.getData(), int(b.getSize()));
            auto verify = render(*copy);
            write(verify, out.getChildFile(prefix + "Reload.wav"));
            const auto peak = verify.getMagnitude(0, n);
            std::cout << prefix << " " << b.getSize() << " bytes, reload peak " << peak << std::endl;
            check(peak > .0001f, "silent reload");
            auto editor = openEditor(*copy);
            check(editor->getWidth() > 600, "VST3 editor width");
            Foundry original;
            Foundry::set(*original.state.getParameter("channel"), float(s));
            original.setPlayConfigDetails(2, 2, sr, 128);
            original.prepareToPlay(sr, 128);
            original.monitor.enabled.store(true);
            AudioBuffer<float> preview;
            preview.makeCopyOf(in);
            MidiBuffer empty;
            for (int offset = 0; offset < n; offset += 128) {
                AudioBuffer<float> slice(preview.getArrayOfWritePointers(), 2, offset,
                                         std::min(128, n - offset));
                original.processBlock(slice, empty);
            }
            auto native = openEditor(original);
            auto snapshot = [&](const String &suffix, int width) {
                native->setSize(width, roundToInt(width * 690.0 / 1032));
                auto image = native->createComponentSnapshot(native->getLocalBounds());
                auto f = out.getChildFile(prefix + suffix + ".png");
                f.deleteFile();
                FileOutputStream stream(f);
                check(PNGImageFormat().writeImageToStream(image, stream), "editor image");
            };
            snapshot("", 1032);
            snapshot("-compact", 774);
            snapshot("-large", 1548);
            auto *console = native->getChildComponent(0);
            check(console != nullptr, "no control panel");
            for (const auto &tab : {"Effects", "Advanced", "Voicing", "Motion", "Dynamics"}) {
                TextButton *option = nullptr;
                for (auto *child : console->getChildren())
                    if (auto *button = dynamic_cast<TextButton *>(child);
                        button && button->getButtonText() == tab)
                        option = button;
                check(option != nullptr, "missing tab");
                option->onClick();
                int visible = 0, tested = 0;
                const bool newPage = String(tab) == "Voicing" || String(tab) == "Motion";
                for (auto *child : console->getChildren())
                    if (auto *knob = dynamic_cast<Slider *>(child); knob && knob->isVisible()) {
                        ++visible;
                        check(console->getLocalBounds().contains(knob->getBounds()), "knob offscreen");
                        if (knob->getY() == 548 && newPage) {
                            ++tested;
                            const int key = (String(tab) == "Voicing" ? bf::LowDrive : bf::Phaser)
                                            + (knob->getX() - 27) / 138;
                            const auto &d = bf::spec[key];
                            const auto other = original.slot[1 - s].values();
                            check(knob->getName() == d.name, "wrong control");
                            knob->setValue(d.hi, sendNotificationSync);
                            check(std::abs(original.slot[s].values()[key] - d.hi) < .001f &&
                                  original.slot[1 - s].values() == other, "knob binding");
                            knob->setValue(d.normal, sendNotificationSync);
                        }
                    }
                check(option->getToggleState() && visible == 18 && (!newPage || tested == 6), "control page");
                snapshot("-" + String(tab), 1032);
            }

            native.reset();
            original.prepareToPlay(sr, 128);
            native = openEditor(original);
            snapshot("-idle", 1032);
            checkControls(original, *native->getChildComponent(0), s);
            native.reset();
            check(!original.monitor.enabled.load(), "editor left monitor running");
            const auto longName = String::repeatedString("W", 58);
            original.apply(s, longName, original.slot[s].values());
            Foundry::set(*original.slot[s].params[0], -3.f);
            original.meters[0].store(1.f);
            original.meters[1].store(.88f);
            native = openEditor(original);
            auto *patch = dynamic_cast<TextButton *>(
                native->getChildComponent(0)->findChildWithID("patch"));
            check(patch && patch->getButtonText() == "*  " + longName
                      && patch->getTooltip() == patch->getButtonText(),
                  "long preset modification marker");
            const auto display = native->createComponentSnapshot(native->getLocalBounds());
            check(display.getPixelAt(905, 137) != display.getPixelAt(979, 137)
                      && display.getPixelAt(905, 143) == display.getPixelAt(979, 143),
                  "guarded output should stay one segment below full scale");
            snapshot("-modified", 774);

            editor.reset();
            copy->releaseResources();
        }
        // Change global settings and both slots through the actual VST3 wrapper.
        for (auto pair : {std::pair{"Clean Drive", .22f},
                          {"Clean Sub octave", .47f},
                          {"Dirty Decay", 1.f},
                          {"Dirty Echo time", .5f},
                          {"Dirty Drive", .81f},
                          {"Channel", 1.f},
                          {"Source", .5f},
                          {"Dry monitor", 1.f}})
            lookup(pair.first)->setValueNotifyingHost(pair.second);
        AudioBuffer<float> flush(2, 128);
        flush.clear();
        MidiBuffer midi;
        instance->processBlock(flush, midi);
        // A host can also send continuous automation between integer ms values.
        // 0.38 maps to 309.8 ms. Both the audible value and recall round to 310.
        auto *time = lookup("Dirty Echo time");
        time->setValueNotifyingHost(.38f);
        instance->processBlock(flush, midi);
        MemoryBlock saved;
        instance->getStateInformation(saved);
        auto restored = load();
        restored->setStateInformation(saved.getData(), int(saved.getSize()));
        const auto &loaded = restored->getParameters();
        check(loaded.size() == params.size(), "parameter count changed");
        for (int i = 0; i < params.size(); ++i) {
            const auto expected = params[i] == time ? (310.f - 40.f) / 710.f : params[i]->getValue();
            check(std::abs(expected - loaded[i]->getValue()) < .0001f,
                  "VST3 recall: " + params[i]->getName(80));
        }
        std::cout << "All VST3 parameters restored." << std::endl;
        restored->releaseResources();
        instance->releaseResources();
        if (argc == 4) {
            // Use a fresh plug-in for each preset so no earlier tail or smoother
            // can influence the comparison with the native processor.
            checkBank(in, sr, out, [&](Foundry &native, int side, const AudioBuffer<float> &reference) {
                auto host = load();
                for (auto *param : host->getParameters()) {
                    if (param->getName(80) == "Channel")
                        param->setValueNotifyingHost(float(side));
                    for (auto *control : native.slot[side].params)
                        if (param->getName(80) == control->getName(80))
                            param->setValueNotifyingHost(control->getValue());
                }
                auto audio = render(*host);
                for (int ch = 0; ch < 2; ++ch) {
                    audio.addFrom(ch, 0, reference, ch, 0, n, -1.f);
                    check(audio.getMagnitude(ch, 0, n) < .000001f, "VST3 mismatch: " + native.label(side));
                }
                host->releaseResources();
            });
            std::cout << "VST3 matched the native processor on all factory presets." << std::endl;
        }
        return 0;
    } catch (const std::exception &e) {
        std::cerr << e.what() << std::endl;
        return 1;
    }
}
