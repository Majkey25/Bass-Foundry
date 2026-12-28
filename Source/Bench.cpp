#include <juce_audio_formats/juce_audio_formats.h>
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
static bool different(const Image &a, const Image &b) {
    if (a.getBounds() != b.getBounds())
        return true;
    for (int y = 0; y < a.getHeight(); ++y)
        for (int x = 0; x < a.getWidth(); ++x)
            if (a.getPixelAt(x, y) != b.getPixelAt(x, y))
                return true;
    return false;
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

static void checkVU() {
    Foundry::VolumeUnits vu;
    for (int sr : {44100, 48000, 96000, 192000}) {
        vu.reset(sr);
        for (int i = 0; i < sr; ++i) {
            const auto v = vu.reference * std::sin(2 * bf::pi * 1000 * i / sr);
            vu.sample(v, .5f * v, -.5f * v);
            if (i == sr / 20 || i == sr * 3 / 10) {
                vu.publish();
                const auto value = vu.reading[0].load();
                check(i == sr / 20 ? value > .25f && value < .4f : std::abs(value - .99f) < .01f,
                      "VU rise time");
            }
        }
        vu.publish();
        check(std::abs(vu.reading[0].load() - 1) < .005f &&
              std::abs(vu.reading[1].load() - .5f) < .005f, "VU reference");
        for (int i = 0; i < sr / 2; ++i)
            vu.sample(0, 0, 0);
        vu.publish();
        check(vu.reading[0].load() < .001f, "VU return to rest");
    }
    std::cout << "VU calibration, stereo rectification, rise and return passed." << std::endl;
}
static TextButton &control(Component &console, const String &name) {
    for (auto *child : console.getChildren())
        if (auto *b = dynamic_cast<TextButton *>(child); b && b->isVisible() && b->getButtonText() == name)
            return *b;
    throw std::runtime_error(("Missing button " + name).toStdString());
}

static Component &openAppearance(Component &console) {
    auto *panel = console.getParentComponent()->findChildWithID("appearanceDialog");
    check(panel && !panel->isVisible() && console.isEnabled(), "appearance already visible");
    control(console, "Appearance").onClick();
    check(panel->isVisible() && !console.isEnabled(), "appearance did not cover the editor");
    for (auto name : {"Analog", "Modern", "Simple"}) {
        const auto &b = control(*panel, name);
        check(b.getWidth() > 200 && panel->getLocalBounds().contains(b.getBounds()), "preview bounds");
    }
    return *panel;
}
static void switchLook(Component &console, const String &name) {
    auto &panel = openAppearance(console);
    control(panel, name).onClick();
    check(!panel.isVisible() && console.isEnabled(), "appearance did not close");
}
static void checkControls(Foundry &p, Component &console, int side, bool analog = false) {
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
    const auto pointFor = [&](float f, float db) {
        Point<float> pt{float(144 + 672 * std::log(f / 20) / span), 316 - 2 * db};
        return analog ? Point<float>{pt.x * .88f + 8, pt.y - 153}
                      : Point<float>{pt.x * 1.2f - 7, pt.y * 1.64f - 321};
    };
    const auto start = pointFor(hz, response.magnitude(hz));
    console.mouseDown(event(&console, start, start, ModifierKeys::rightButtonModifier));
    auto right = event(&console, start, start.translated(-12, 4), ModifierKeys::rightButtonModifier);
    console.mouseDrag(right);
    console.mouseUp(right);
    check(p.slot[side].values() == values, "right button edited EQ");
    console.mouseDown(event(&console, start, start));
    Foundry::set(*p.state.getParameter("channel"), float(1 - side));
    tick();
    check(button->getButtonText() == p.label(side), "channel moved during drag");
    control(console, "Appearance").onClick();
    check(console.isEnabled(), "appearance opened during a graph gesture");
    auto drag = event(&console, start, start.translated(9, analog ? -8.f : -13.f));
    console.mouseDrag(drag);
    console.mouseUp(drag);
    tick();
    check(button->getButtonText() == p.label(1 - side), "deferred channel change");
    Foundry::set(*p.state.getParameter("channel"), float(side));
    tick();
    const auto changed = p.slot[side].values();
    // Both gains are on a 0.1 dB grid. Convert display pixels to gain before rounding.
    const auto gainDelta = [analog](float pixels) {
        return std::round(pixels * 5.f / (analog ? 1.f : 1.64f)) * .1f;
    };
    check(changed[BodyHz] > hz &&
              std::abs(changed[Body] - values[Body] - gainDelta(analog ? 8.f : 13.f)) < .01f
              && other == p.slot[1 - side].values(), "EQ drag and channel automation");
    patch->mouseWheelMove(wheel, {0, -.2f, false, false, false});
    check(changed == p.slot[side].values(), "wheel replaced unsaved changes");
    const auto moveNode = [&](Key key, float dx, float dy) {
        const auto v = p.slot[side].values();
        const ToneResponse plot(v, float(p.getSampleRate()));
        const auto point = pointFor(v[key], plot.magnitude(v[key]));
        console.mouseDown(event(&console, point, point));
        auto move = event(&console, point, point.translated(dx, dy));
        console.mouseDrag(move);
        console.mouseUp(move);
    };
    moveNode(BiteHz, -10, analog ? 4.f : 7.f);
    const auto bite = p.slot[side].values();
    check(bite[BiteHz] < changed[BiteHz] &&
              std::abs(bite[Bite] - changed[Bite] + gainDelta(analog ? 4.f : 7.f)) < .01f,
          "Bite drag");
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
        checkVU();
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
        // A 44.1 kHz host can leave nearly six display ticks between 8192-sample blocks.
        {
            Foundry slowHost;
            slowHost.setPlayConfigDetails(2, 2, 44100, 8192);
            slowHost.prepareToPlay(44100, 8192);
            auto view = openEditor(slowHost);
            auto &timer = dynamic_cast<Timer &>(*view->getChildComponent(0));
            const auto gauge = [&] { return view->createComponentSnapshot({307, 116, 176, 128}); };
            const auto atRest = gauge();
            AudioBuffer<float> signal(2, 8192);
            signal.clear();
            for (int i = 0; i < 8192; ++i)
                signal.setSample(0, i, .10f * std::sin(i * .15f));
            MidiBuffer midi;
            slowHost.processBlock(signal, midi);
            timer.timerCallback();
            const auto inMotion = gauge();
            check(different(atRest, inMotion), "stationary VU needle");
            for (int tick = 0; tick < 6; ++tick)
                timer.timerCallback();
            check(!different(inMotion, gauge()), "VU needle dropped between large blocks");
            for (int tick = 0; tick < 30; ++tick)
                timer.timerCallback();
            check(!different(atRest, gauge()), "VU needle stuck after transport stop");
        }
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
            auto choose = [&](const String &name) {
                if (name == "Analog" || name == "Modern" || name == "Simple")
                    switchLook(*console, name);
                else
                    control(*console, name).onClick();
            };
            const auto bank0 = original.slot[0].values(), bank1 = original.slot[1].values();
            auto feedDisplay = [&] {
                check(original.monitor.enabled.load(), "visible graph has no spectrum");
                original.monitor.push(preview.getReadPointer(0), preview.getReadPointer(1), n);
                dynamic_cast<Timer &>(*console).timerCallback();
            };
            auto sliders = [&](int expected, bool linear) {
                int count = 0;
                for (auto *child : console->getChildren()) {
                    if (auto *k = dynamic_cast<Slider *>(child); k && k->isVisible()) {
                        ++count;
                        check((k->getSliderStyle() == Slider::LinearVertical) == linear, "slider type");
                        check(console->getLocalBounds().contains(k->getBounds()), "slider bounds");
                    }
                }
                check(count == expected, "visible control count");
            };
            check(console->findChildWithID("look") == nullptr, "exposed appearance switches");
            MemoryBlock oldState, dismissed;
            original.getStateInformation(oldState);
            auto &dialog = openAppearance(*console);
            check(control(dialog, "Analog").getToggleState(), "missing default appearance");
            snapshot("-appearance", 1032);
            snapshot("-appearance-compact", 774);
            check(dialog.keyPressed(KeyPress(KeyPress::escapeKey)) && !dialog.isVisible(), "escape");
            original.getStateInformation(dismissed);
            check(dismissed == oldState, "preview changed state");
            control(openAppearance(*console), "Close").onClick();
            check(console->isEnabled() && !dialog.isVisible(), "dismiss button");
            openAppearance(*console);
            const auto time = Time::getCurrentTime();
            const Point<float> outside{24, 450};
            dialog.mouseDown(MouseEvent(Desktop::getInstance().getMainMouseSource(), outside,
                                        ModifierKeys::leftButtonModifier, 0, 0, 0, 0, 0,
                                        &dialog, &dialog, time, outside, time, 1, false));
            check(console->isEnabled() && !dialog.isVisible(), "click outside appearance");
            original.getStateInformation(dismissed);
            check(dismissed == oldState, "closing appearance changed state");
            const auto checkNotice = [&](const String &suffix) {
                native->setSize(1032, 690);
                const auto strip = [&] { return native->createComponentSnapshot({210, 56, 500, 14}); };
                const auto footer = [&] { return native->createComponentSnapshot({100, 643, 805, 43}); };
                const auto controls = footer(), clear = strip();
                choose("Save as");
                snapshot(suffix, 1032);
                check(!different(controls, footer()), "save prompt covered controls or meters");
                check(different(clear, strip()), "missing preset name prompt");
                check(!control(*console, "Appearance").isEnabled(), "picker allowed during save");
                for (auto *child : console->getChildren())
                    if (auto *input = dynamic_cast<TextEditor *>(child); input && input->isVisible())
                        input->onEscapeKey();
                check(!different(clear, strip()) && control(*console, "Appearance").isEnabled(),
                      "cancel left a stale save prompt");
            };
            checkNotice("-analog-save");
            sliders(12, false);
            check(!original.monitor.enabled.load(), "hidden graph is still running");
            original.state.state.setProperty("vuReference", -10, nullptr);
            dynamic_cast<Timer &>(*console).timerCallback();
            check(control(*console, "0 VU   =   -10 dBFS").isVisible(), "meter reference");
            choose("Voicing");
            sliders(12, false);
            choose("EQ");
            choose("EQ graph");
            feedDisplay();
            snapshot("-graph", 1032);
            choose("VU meters");
            choose("Simple");
            sliders(6, true);
            check(!original.monitor.enabled.load(), "compact view kept spectrum running");
            snapshot("-simple", 1032);
            snapshot("-simple-compact", 774);
            int faders = 0;
            for (auto *child : console->getChildren()) {
                if (auto *f = dynamic_cast<Slider *>(child); f && f->isVisible()) {
                    const int key = faders++;
                    check(f->getName() == bf::spec[key].name, "fader label");
                    const auto previous = f->getValue();
                    const Point<float> start{67, 45};
                    const auto now = Time::getCurrentTime();
                    MouseEvent press(Desktop::getInstance().getMainMouseSource(), start,
                                     ModifierKeys::leftButtonModifier, 0, 0, 0, 0, 0,
                                     f, f, now, start, now, 1, false);
                    f->mouseDown(press);
                    check(f->getValue() == previous, "fader jumped on mouse down");
                    const float dy = previous > (f->getMaximum() + f->getMinimum()) * .5 ? 18.f : -18.f;
                    const auto drag = press.withNewPosition(start.translated(0, dy));
                    f->mouseDrag(drag);
                    f->mouseUp(drag);
                    const auto travel = f->getPositionOfValue(f->getValue()) - f->getPositionOfValue(previous);
                    check(std::abs(travel - dy) < 2.f, "fader drag did not track the pointer");
                    f->setValue(bf::spec[key].hi, sendNotificationSync);
                    check(std::abs(original.slot[s].values()[key] - bf::spec[key].hi) < .001f,
                          "fader wrote to wrong control");
                    f->setValue(previous, sendNotificationSync);
                }
            }
            choose("All controls");
            sliders(12, false);
            feedDisplay();
            snapshot("-expanded", 1032);
            checkNotice("-expanded-save");
            choose("Main only");
            MemoryBlock savedLook;
            original.getStateInformation(savedLook);
            choose("Modern");
            sliders(12, false);
            feedDisplay();
            snapshot("-modern", 1032);
            checkNotice("-modern-save");
            snapshot("-modern-compact", 774);
            original.state.state.removeProperty("vuReference", nullptr);
            original.setStateInformation(savedLook.getData(), int(savedLook.getSize()));
            dynamic_cast<Timer &>(*console).timerCallback();
            check(control(openAppearance(*console), "Simple").getToggleState(), "appearance state recall");
            control(dialog, "Close").onClick();
            sliders(6, true);
            choose("Analog");
            check(control(*console, "0 VU   =   -10 dBFS").isVisible(), "meter reference recall");
            original.state.state.setProperty("vuReference", -98, nullptr);
            dynamic_cast<Timer &>(*console).timerCallback();
            check(control(*console, "0 VU   =   -18 dBFS").isVisible(), "invalid meter reference");
            choose("Modern");
            for (int c : {0, 1})
                for (int j = 0; j < bf::Count; ++j)
                    check(std::abs(original.slot[c].values()[j] - (c ? bank1 : bank0)[j]) <
                          bf::spec[j].step * .01f, "appearance changed sound");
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
                        if (knob->getComponentID() != "main" && newPage) {
                            ++tested;
                            const int key = (String(tab) == "Voicing" ? bf::LowDrive : bf::Phaser)
                                            + (knob->getX() - 39) / 164;
                            const auto &d = bf::spec[key];
                            const auto other = original.slot[1 - s].values();
                            check(knob->getName() == d.name, "wrong control");
                            knob->setValue(d.hi, sendNotificationSync);
                            check(std::abs(original.slot[s].values()[key] - d.hi) < .001f &&
                                  original.slot[1 - s].values() == other, "knob binding");
                            knob->setValue(d.normal, sendNotificationSync);
                        }
                    }
                check(option->getToggleState() && visible == 12 && (!newPage || tested == 6), "control page");
                snapshot("-" + String(tab), 1032);
            }

            native.reset();
            original.prepareToPlay(sr, 128);
            native = openEditor(original);
            snapshot("-idle", 1032);
            auto &reopened = openAppearance(*native->getChildComponent(0));
            check(control(reopened, "Modern").getToggleState(), "appearance on reopen");
            control(reopened, "Close").onClick();
            checkControls(original, *native->getChildComponent(0), s);
            switchLook(*native->getChildComponent(0), "Analog");
            control(*native->getChildComponent(0), "EQ graph").onClick();
            checkControls(original, *native->getChildComponent(0), s, true);
            switchLook(*native->getChildComponent(0), "Modern");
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
            // The input reaches 0 dBFS. The guarded output ends about three pixels earlier.
            check(display.getPixelAt(220, 657) == display.getPixelAt(214, 657)
                      && display.getPixelAt(494, 657) != display.getPixelAt(488, 657)
                      && display.getPixelAt(220, 657) != display.getPixelAt(494, 657),
                  "guarded output should stay below full scale");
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
