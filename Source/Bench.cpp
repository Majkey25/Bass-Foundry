#include <juce_audio_utils/juce_audio_utils.h>
#include "Plugin.h"
#include "Checks.h"
#include <iostream>
#include <stdexcept>
using namespace juce;
static void check(bool ok, const String &msg) {
    if (!ok)
        throw std::runtime_error(msg.toStdString());
}
int main(int argc, char **argv) {
    try {
        ScopedJuceInitialiser_GUI gui;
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
            for (const auto &tab : {"Effects", "Advanced", "Dynamics"}) {
                TextButton *option = nullptr;
                for (auto *child : console->getChildren())
                    if (auto *button = dynamic_cast<TextButton *>(child);
                        button && button->getButtonText() == tab)
                        option = button;
                check(option != nullptr, "missing tab");
                option->onClick();
                int visible = 0;
                for (auto *child : console->getChildren())
                    if (auto *knob = dynamic_cast<Slider *>(child); knob && knob->isVisible()) {
                        ++visible;
                        check(console->getLocalBounds().contains(knob->getBounds()), "knob offscreen");
                    }
                check(option->getToggleState() && visible == 18, "control page");
                snapshot("-" + String(tab), 1032);
            }

            native.reset();
            original.prepareToPlay(sr, 128);
            native = openEditor(original);
            snapshot("-idle", 1032);
            native.reset();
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
                          {"Dirty Drive", .81f},
                          {"Channel", 1.f},
                          {"Source", .5f},
                          {"Dry monitor", 1.f}})
            lookup(pair.first)->setValueNotifyingHost(pair.second);
        AudioBuffer<float> flush(2, 128);
        flush.clear();
        MidiBuffer midi;
        instance->processBlock(flush, midi);
        MemoryBlock saved;
        instance->getStateInformation(saved);
        auto restored = load();
        restored->setStateInformation(saved.getData(), int(saved.getSize()));
        const auto &loaded = restored->getParameters();
        check(loaded.size() == params.size(), "parameter count changed");
        for (int i = 0; i < params.size(); ++i)
            check(std::abs(params[i]->getValue() - loaded[i]->getValue()) < .0001f,
                  "VST3 recall: " + params[i]->getName(80));
        std::cout << "All VST3 parameters restored." << std::endl;
        restored->releaseResources();
        instance->releaseResources();
        if (argc == 4)
            checkBank(in, sr, out);
        return 0;
    } catch (const std::exception &e) {
        std::cerr << e.what() << std::endl;
        return 1;
    }
}
