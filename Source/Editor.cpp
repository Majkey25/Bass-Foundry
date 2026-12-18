#include "Hardware.h"
#include "Spectrum.h"
using namespace juce;
using namespace bf;
using namespace panel;
namespace {
struct PatchButton final : TextButton {
    std::function<void(int)> onStep;
    float travel = 0;
    int64 lastWheel = 0;

    void mouseWheelMove(const MouseEvent &e, const MouseWheelDetails &w) override {
        if (w.isInertial || w.deltaY == 0 || !onStep)
            return;
        const auto now = e.eventTime.toMilliseconds();
        if (now - lastWheel > 320 || travel * w.deltaY < 0)
            travel = 0;
        lastWheel = now;
        travel += w.deltaY;
        if (!w.isSmooth || std::abs(travel) >= .12f) {
            const int direction = travel > 0 ? -1 : 1;
            travel = 0;
            onStep(direction);
        }
    }
};

struct Console final : Component, Timer {
    Foundry &proc;
    Skin skin;
    Spectrum spectrum;
    TextButton analyse{"Output spectrum"};
    TextButton looks[3], eqPage{"EQ"}, plot{"EQ graph"}, expand{"All controls"}, modelMenu, reference;
    static constexpr const char *names[]{"Analog", "Modern", "Simple"};
    std::optional<SharedResourcePointer<hardware::Rack>> rack;
    bool detailed = false, graphOpen = false;
    int page = -1;
    unsigned generation = 0;
    static constexpr int displayHz = 30;
    int idle = 0;
    float hands[2]{};
    int referenceDb = -18;
    static constexpr int references[]{-18, -14, -10, -6};
    bool compact() const { return skin.simple() && !detailed; }
    bool graphVisible() const { return skin.analog() ? graphOpen : !compact(); }
    TextButton clean{"Clean"}, dirty{"Dirty"}, prev{"<"}, next{">"}, save{"Save as"}, monitor{"Dry"}, src;
    PatchButton preset;
    static constexpr int knobCount = Count - 1;
    static constexpr int knobKey(int index) { return index < Model ? index : index + 1; }
    TextButton circuit[6], tabs[5];
    Slider knobs[knobCount];
    std::unique_ptr<Foundry::Tree::SliderAttachment> links[knobCount];
    TextEditor title;
    TooltipWindow tips{this, 650};
    String message, alternate;
    int side = -1, notice = 0, activeDrags = 0;
    float levels[3]{-72, -72, 0};
    Look savedLook() const {
        const auto saved = proc.state.state.getProperty("appearance").toString();
        return saved == "Modern" ? Look::modern : saved == "Simple" ? Look::simple : Look::analog;
    }
    explicit Console(Foundry &p) : proc(p) {
        skin.setLook(savedLook(), proc.channel->load() > .5f);
        setLookAndFeel(&skin);
        setSize(1032, 690);
        auto button = [&](TextButton &b, int x, int y, int w, int h, auto action) {
            addAndMakeVisible(b);
            b.setBounds(x, y, w, h);
            b.onClick = action;
        };
        clean.setComponentID("channel");
        dirty.setComponentID("channel");
        src.setComponentID("src");
        monitor.setComponentID("dry");
        save.setComponentID("save");
        prev.setTitle("Previous preset");
        next.setTitle("Next preset");
        prev.setTooltip("Previous preset");
        next.setTooltip("Next preset");
        button(clean, 232, 16, 80, 44, [this] { select(0); });
        button(dirty, 316, 16, 80, 44, [this] { select(1); });
        button(prev, 412, 16, 36, 44, [this] { step(-1); });
        button(next, 756, 16, 36, 44, [this] { step(1); });
        preset.setComponentID("patch");
        preset.onStep = [this](int direction) {
            if (proc.isModified(side))
                notify("Save your changes or use an arrow to replace them.");
            else
                step(direction);
        };
        button(preset, 452, 14, 300, 48, [this] { menu(); });
        button(save, 808, 16, 104, 44, [this] {
            if (title.isVisible())
                commit();
            else
                beginSave();
        });
        button(monitor, 920, 16, 88, 44, [this] {
            Foundry::set(*proc.state.getParameter("dry"), proc.bypass->load() > .5f ? 0.f : 1.f);
            sync();
        });
        monitor.setTooltip("Monitor the selected instrument input without the effect.");
        button(src, 880, 556, 124, 36, [this] { sourceMenu(); });
        src.setTooltip("Select the left channel, the right channel or their average.");
        for (int i = 0; i < 3; ++i) {
            looks[i].setComponentID("look");
            looks[i].setButtonText(names[i]);
            looks[i].setTooltip("Use this appearance in this DAW session.");
            button(looks[i], 733 + 91 * i, 651, 90, 32, [this, i] {
                if (!activeDrags) {
                    setPreference("appearance", names[i]);
                    sync();
                }
            });
        }
        eqPage.setComponentID("tab");
        button(eqPage, 30, 471, 94, 34, [this] { show(-1); });
        plot.setTooltip("Switch between the illuminated VU meters and the interactive EQ graph.");
        button(plot, 839, 474, 152, 29, [this] {
            if (!activeDrags) {
                graphOpen = !graphOpen;
                arrange();
            }
        });
        button(expand, 816, 547, 170, 45, [this] {
            if (!activeDrags) {
                detailed = !detailed;
                arrange();
            }
        });
        modelMenu.setComponentID("modelMenu");
        button(modelMenu, 115, 547, 176, 45, [this] { circuitMenu(); });
        reference.setComponentID("reference");
        reference.setTooltip("Set the sine peak that reads 0 VU. This does not change audio gain.");
        button(reference, 55, 263, 193, 26, [this] {
            PopupMenu menu;
            int id = 0;
            for (const int level : references)
                menu.addItem(++id, String(level) + " dBFS", true, referenceDb == level);
            menu.showMenuAsync(PopupMenu::Options().withTargetComponent(&reference),
                               [self = SafePointer<Console>(this)](int choice) {
                                   if (self && choice)
                                       self->setPreference("vuReference", references[choice - 1]);
                               });
        });
        addChildComponent(title);
        title.setBounds(preset.getBounds());
        title.setFont(face(18));
        title.setInputRestrictions(58);
        title.onReturnKey = [this] { commit(); };
        title.onEscapeKey = [this] { cancelSave(); };
        for (int i = 0; i < 6; i++) {
            circuit[i].setComponentID("circuit");
            circuit[i].setButtonText(circuits[i]);
            button(circuit[i], 26 + 138 * i, 84, 130, 36, [this, i] {
                Foundry::set(*proc.slot[side].params[Model], float(i));
                sync();
            });
        }
        for (int i = 0; i < int(std::size(tabs)); i++) {
            tabs[i].setComponentID("tab");
            tabs[i].setButtonText(StringArray{"Dynamics", "Effects", "Advanced", "Voicing", "Motion"}[i]);
            button(tabs[i], 22 + 121 * i, 487, 119, 37, [this, i] { show(i); });
        }
        analyse.setComponentID("spectrum");
        analyse.setTooltip("Show the mono output behind the EQ curve, from -72 to 0 dBFS.");
        analyse.setToggleState(true, dontSendNotification);
        analyse.setClickingTogglesState(true);
        button(analyse, 678, 489, 168, 32, [this] {
            proc.monitor.enabled.store(analyse.getToggleState());
            spectrum.clear();
            repaintGraph();
        });
        for (int i = 0; i < knobCount; i++) {
            auto &k = knobs[i];
            auto &d = spec[knobKey(i)];
            addAndMakeVisible(k);
            k.setName(d.name);
            k.setTooltip(d.hint);
            if (i < 6)
                k.setComponentID("main");
            k.setRotaryParameters(pi * 1.23f, pi * 2.77f, true);
            k.setTextValueSuffix(String(" ") + d.unit);
            // A host may automate Channel while a knob still owns a parameter gesture.
            k.onDragStart = [this] { ++activeDrags; };
            k.onDragEnd = [this] { --activeDrags; };
            k.setSliderSnapsToMousePosition(false);
            k.setScrollWheelEnabled(true);
        }
        arrange();
        timerCallback();
        startTimerHz(displayHz);
    }
    ~Console() override {
        stopTimer();
        proc.monitor.enabled.store(false);
        proc.monitor.fifo.finishedRead(proc.monitor.fifo.getNumReady());
        finishNode();
        setLookAndFeel(nullptr);
    }
    void setPreference(Identifier key, const var &value) {
        if (proc.state.state.getProperty(key) == value)
            return;
        proc.state.state.setProperty(key, value, nullptr);
        proc.updateHostDisplay(AudioProcessor::ChangeDetails().withNonParameterStateChanged(true));
    }
    void select(int s) {
        Foundry::set(*proc.state.getParameter("channel"), float(s));
        sync();
    }
    void show(int n) {
        if (activeDrags)
            return;
        page = n;
        eqPage.setToggleState(page == -1, dontSendNotification);
        const int row = skin.analog() ? page : std::max(0, page);
        for (int i = 0; i < int(std::size(tabs)); i++)
            tabs[i].setToggleState(i == row, dontSendNotification);
        for (int i = 6; i < knobCount; i++)
            knobs[i].setVisible(!compact() && ((i < 12 && !skin.analog()) || i / 6 - 2 == row));
        repaint();
    }
    void arrange() {
        setProbe(-1, -1);
        const bool analog = skin.analog(), small = compact();
        if (analog && !rack)
            rack.emplace();
        for (int i = 0; i < 3; ++i)
            looks[i].setToggleState(int(skin.look) == i, dontSendNotification);
        for (int i = 0; i < 6; ++i) {
            circuit[i].setVisible(!small);
            circuit[i].setBounds(analog ? Rectangle<int>(42 + 159 * i, 305, 153, 33)
                                         : Rectangle<int>(26 + 138 * i, 84, 130, 36));
        }
        for (int i = 0; i < 5; ++i) {
            tabs[i].setVisible(!small);
            tabs[i].setBounds(analog ? Rectangle<int>(126 + 136 * i, 471, 134, 34)
                                      : Rectangle<int>(22 + 121 * i, 487, 119, 37));
        }
        eqPage.setVisible(analog);
        reference.setVisible(analog && !graphOpen);
        plot.setVisible(analog);
        plot.setButtonText(graphOpen ? "VU meters" : "EQ graph");
        modelMenu.setVisible(small);
        expand.setVisible(skin.simple());
        expand.setButtonText(small ? "All controls" : "Main only");
        expand.setBounds(small ? Rectangle<int>(816, 547, 170, 45) : Rectangle<int>(880, 599, 124, 36));
        src.setBounds(small ? Rectangle<int>(439, 547, 176, 45)
                            : analog ? Rectangle<int>(845, 241, 134, 33)
                                     : Rectangle<int>(880, 556, 124, 36));
        analyse.setBounds(analog ? 311 : 678, analog ? 238 : 489, 168, 32);
        analyse.setVisible(graphVisible());
        proc.monitor.enabled.store(graphVisible() && analyse.getToggleState());
        if (!graphVisible())
            proc.monitor.fifo.finishedRead(proc.monitor.fifo.getNumReady());
        spectrum.clear();
        for (int i = 0; i < knobCount; ++i) {
            const bool main = i < 6;
            auto &k = knobs[i];
            const bool fader = small && main;
            k.setSliderStyle(fader ? Slider::LinearVertical : Slider::RotaryHorizontalVerticalDrag);
            k.setTextBoxStyle(Slider::TextBoxBelow, false, fader ? 135 : 110, fader ? 40 : 22);
            if (fader) {
                k.setBounds(47 + 161 * i, 211, 135, 288);
                // A relative drag follows the handle without jumping to a click on the track.
                const auto travel = k.getPositionOfValue(k.getMinimum()) - k.getPositionOfValue(k.getMaximum());
                k.setMouseDragSensitivity(std::max(1, roundToInt(travel)));
            } else if (analog)
                k.setBounds(51 + 159 * (i % 6), main ? 361 : 529, 134, main ? 107 : 109);
            else
                k.setBounds(27 + 138 * (i % 6), main ? 152 : i < 12 ? 400 : 548, 128,
                            main ? 118 : i < 12 ? 84 : 90);
            if (!fader)
                k.setMouseDragSensitivity(195);
        }
        show(page);
        repaint();
    }
    void sync() {
        int mode = proc.channel->load() > .5f;
        const auto look = savedLook();
        const int chosen = int(proc.state.state.getProperty("vuReference", -18));
        int level = -18;
        for (const int db : references)
            if (db == chosen)
                level = db;
        if (referenceDb != level || reference.getButtonText().isEmpty()) {
            referenceDb = level;
            reference.setButtonText("0 VU   =   " + String(level) + " dBFS");
            if (skin.analog())
                repaint(280, 80, 465, 212);
        }
        // Don't move a pending text edit to the other channel during automation.
        if ((mode != side || skin.look != look) && side >= 0)
            for (auto &knob : knobs)
                if (auto *editor = dynamic_cast<TextEditor *>(Component::getCurrentlyFocusedComponent());
                    editor && knob.isParentOf(editor))
                    return;
        if (skin.look != look && activeDrags == 0) {
            skin.setLook(look, mode != 0);
            title.setColour(TextEditor::focusedOutlineColourId, skin.tint);
            sendLookAndFeelChange();
            arrange();
        }
        if (mode != side && activeDrags == 0) {
            setProbe(-1, -1);
            cancelSave();
            side = mode;
            skin.tint = skin.channelColour(side != 0);
            title.setColour(TextEditor::focusedOutlineColourId, skin.tint);
            for (int i = 0; i < knobCount; i++) {
                links[i].reset();
                auto *param = proc.slot[side].params[knobKey(i)];
                links[i] = std::make_unique<Foundry::Tree::SliderAttachment>(
                    proc.state, param->getParameterID(), knobs[i]);
                knobs[i].setDoubleClickReturnValue(true, spec[knobKey(i)].normal);
            }
            clean.setToggleState(!side, dontSendNotification);
            dirty.setToggleState(side, dontSendNotification);
            repaint();
        }
        const auto model = jlimit(0, 5, roundToInt(proc.slot[side].raw[Model]->load()));
        for (int i = 0; i < 6; i++)
            circuit[i].setToggleState(i == model, dontSendNotification);
        modelMenu.setButtonText(circuits[model]);
        monitor.setToggleState(proc.bypass->load() > .5f, dontSendNotification);
        const bool mono = proc.getTotalNumInputChannels() == 1;
        src.setEnabled(!mono);
        src.setButtonText(
            mono ? String("Mono")
                 : StringArray{"L  /  Left", "R  /  Right", "L + R  /  Sum"}[int(proc.source->load())]);
        // Keep the marker visible when a long preset name is truncated.
        const auto current = proc.label(side);
        const auto label = (proc.isModified(side) ? "*  " : "") + current;
        const int factory = proc.factoryIndex(side);
        if (skin.bankSide != side || skin.bankIndex != factory) {
            skin.bankSide = side;
            skin.bankIndex = factory;
            skin.bankTitle = "My presets";
            if (factory >= 0)
                skin.bankTitle = "Factory   " + String(factory + 1).paddedLeft('0', 2) + " / "
                                 + String(int(bank(side).size()));
            preset.repaint();
        }
        preset.setButtonText(label);
        if (preset.getTooltip() != label)
            preset.setTooltip(label);
        const auto other = proc.label(1 - side);
        if (alternate != other) {
            alternate = other;
            repaint(0, 648, 1032, 42);
        }
    }
    Array<File> patches() const {
        auto files = Foundry::library(side).findChildFiles(File::findFiles, false, "*.bfpatch");
        files.sort();
        return files;
    }
    void recall(int index, const Array<File> &files) {
        const int n = int(bank(side).size());
        if (index >= 0 && index < n)
            proc.factory(side, index);
        else if (isPositiveAndBelow(index - n, files.size())) {
            if (auto result = proc.recall(side, files[index - n]); result.failed())
                notify(result.getErrorMessage());
        }
        sync();
        updateDisplay();
    }
    void step(int direction) {
        if (activeDrags || title.isVisible() || side != int(proc.channel->load()))
            return;
        cancelSave();
        const auto &list = bank(side);
        const auto files = patches();
        const int n = int(list.size()) + files.size();
        const auto name = proc.label(side);
        int index = proc.factoryIndex(side);
        if (index < 0) {
            index = direction > 0 ? -1 : 0;
            for (int i = 0; i < files.size(); ++i)
                if (files[i].getFileNameWithoutExtension() == name) {
                    index = int(list.size()) + i;
                    break;
                }
        }
        recall((index + direction + n) % n, files);
    }
    void menu() {
        auto files = patches();
        PopupMenu m;
        int n = 0;
        m.addSectionHeader(side ? "Dirty presets" : "Clean presets");
        const int factory = proc.factoryIndex(side);
        for (auto &f : bank(side)) {
            ++n;
            m.addItem(n, f.name, true, factory == n - 1);
        }
        if (!files.isEmpty()) {
            m.addSeparator();
            m.addSectionHeader("My presets");
            for (auto &f : files)
                m.addItem(++n, f.getFileNameWithoutExtension(), true,
                          factory < 0 && proc.label(side) == f.getFileNameWithoutExtension());
        }
        m.showMenuAsync(PopupMenu::Options().withTargetComponent(&preset).withMinimumWidth(264),
                        [self = SafePointer<Console>(this), files, s = side](int id) {
                            if (!self || !id || self->side != s || int(self->proc.channel->load()) != s)
                                return;
                            self->recall(id - 1, files);
                        });
    }
    void circuitMenu() {
        PopupMenu m;
        for (int i = 0; i < 6; ++i)
            m.addItem(i + 1, circuits[i], true, circuit[i].getToggleState());
        m.showMenuAsync(PopupMenu::Options().withTargetComponent(&modelMenu),
                        [self = SafePointer<Console>(this), s = side](int id) {
                            if (self && id && self->side == s && int(self->proc.channel->load()) == s)
                                self->circuit[id - 1].onClick();
                        });
    }
    void sourceMenu() {
        PopupMenu m;
        m.addItem(1, "Left channel");
        m.addItem(2, "Right channel");
        m.addItem(3, "Sum both inputs");
        m.showMenuAsync(PopupMenu::Options().withTargetComponent(&src),
                        [self = SafePointer<Console>(this)](int id) {
                            if (self && id)
                                Foundry::set(*self->proc.state.getParameter("source"), float(id - 1));
                        });
    }
    void beginSave() {
        preset.setVisible(false);
        title.setText(proc.label(side) + " 2", false);
        title.setVisible(true);
        title.grabKeyboardFocus();
        title.selectAll();
        save.setButtonText("Save");
        notify("Name the preset above. Enter saves, Esc cancels.");
    }
    void cancelSave() {
        title.setVisible(false);
        preset.setVisible(true);
        save.setButtonText("Save as");
    }
    void commit() {
        if (!title.isVisible())
            return;
        auto r = proc.store(side, title.getText());
        if (r.failed()) {
            notify(r.getErrorMessage());
            return;
        }
        cancelSave();
        sync();
        notify("Saved to My Presets.");
    }
    Values plotted{};
    float graphRate = 48000;
    float hold[2]{-72, -72};
    int age[2]{};
    String hint;
    void notify(const String &msg) {
        message = msg;
        notice = 135;
        repaint(0, 648, 1032, 42);
    }
    bool wheelHint = false, dryHint = false;
    void updateDisplay() {
        const auto v = proc.slot[side].values();
        const auto rate = proc.getSampleRate() >= 8000 ? float(proc.getSampleRate()) : 48000.f;
        if (plotted != v || graphRate != rate) {
            if (graphRate != rate)
                spectrum.clear();
            plotted = v;
            graphRate = rate;
            repaintGraph();
            repaint(0, 648, 1032, 42);
        }
        String help;
        for (int i = 0; i < knobCount; ++i)
            if (knobs[i].isShowing() &&
                (knobs[i].isMouseOverOrDragging() || knobs[i].hasKeyboardFocus(true))) {
                help = spec[knobKey(i)].hint;
                break;
            }
        if (help != hint || wheelHint != preset.isMouseOver() || dryHint != monitor.getToggleState()) {
            wheelHint = preset.isMouseOver();
            dryHint = monitor.getToggleState();
            hint = help;
            repaint(0, 648, 1032, 42);
        }
    }
    void timerCallback() override {
        sync();
        updateDisplay();
        if (graphVisible() && analyse.getToggleState() && spectrum.update(proc.monitor))
            repaintGraph();
        const unsigned block = proc.vu.generation.load(std::memory_order_acquire);
        // Hosts that suspend processing at stop send no more silence blocks.
        // Allow a whole host buffer and scheduling margin before releasing the needles.
        const auto staleAfter = std::max(5, 2 + int(std::ceil(double(displayHz) * proc.getBlockSize() / graphRate)));
        idle = block != generation ? 0 : std::min(idle + 1, staleAfter);
        generation = block;
        for (int i = 0; i < 2; ++i) {
            const float last = hands[i];
            hands[i] = idle == 0 ? proc.vu.reading[i].load(std::memory_order_relaxed)
                                 : idle < staleAfter ? last : last * .64f;
            if (hands[i] < .0005f)
                hands[i] = 0;
            if (skin.analog() && !graphOpen && hands[i] != last)
                repaint(hardware::centres[i] - 82, 118, 164, 125);
        }
        bool changed = false;
        for (int i = 0; i < 3; i++) {
            const float v = proc.meters[i].exchange(0);
            const float last = levels[i];
            levels[i] = std::max(i == 2 ? v : std::max(-72.f, bf::db(v)), last - (i == 2 ? .4f : 1.15f));
            changed |= last != levels[i];
            if (i < 2) {
                const float old = hold[i];
                if (levels[i] >= old) {
                    hold[i] = levels[i];
                    age[i] = 25;
                } else if (age[i] > 0)
                    --age[i];
                else
                    hold[i] = std::max(levels[i], old - 1.6f);
                changed |= hold[i] != old;
            }
        }
        if (notice > 0 && !--notice)
            repaint(0, 648, 1032, 42);
        if (changed) {
            if (skin.analog())
                repaint(770, 87, 220, 147);
            else if (compact())
                repaint(36, 82, 964, 64);
            else
                repaint(866, 108, 156, 422);
        }
    }

    // The graph uses the same parameters as the dials. Pin each gesture to the
    // slot that owned it on mouse-down, even if a host automates Channel.
    struct Node {
        Key frequency, gain;
        const char *name;
    };
    static constexpr Node nodes[]{{BodyHz, Body, "Body"}, {BiteHz, Bite, "Bite"}, {Cab, Count, "Cab cut"}};
    int probeX = -1, hotNode = -1, dragged = -1;
    AffineTransform plotTransform() const {
        return skin.analog() ? AffineTransform::scale(.88f, 1).translated(8, -153) : AffineTransform();
    }
    void repaintGraph() {
        if (graphVisible())
            repaint(Rectangle<int>(16, 270, 840, 110).transformedBy(plotTransform()));
    }
    float startFrequency = 0, startGain = 0;
    float graphLimit() const { return std::min(20000.f, graphRate * .49f); }
    float graphSpan() const { return std::log(graphLimit() / 20); }
    float graphX(float hz) const { return 144 + 672 * std::log(hz / 20) / graphSpan(); }
    static float graphY(float dB) { return 316 - jlimit(-18.f, 18.f, dB) * 2; }
    int hitNode(Point<float> point) const {
        float nearest = 12.f;
        int hit = -1;
        const ToneResponse response(plotted, graphRate);
        for (int i = 0; i < 3; ++i) {
            const float hz = plotted[nodes[i].frequency];
            if (hz > graphLimit())
                continue;
            const auto distance = point.getDistanceFrom({graphX(hz), graphY(response.magnitude(hz))});
            if (distance < nearest) {
                nearest = distance;
                hit = i;
            }
        }
        return hit;
    }
    void setProbe(int x, int node) {
        if (x == probeX && node == hotNode)
            return;
        probeX = x;
        hotNode = node;
        setMouseCursor(node < 0 ? MouseCursor::NormalCursor
                                : node == 2 ? MouseCursor::LeftRightResizeCursor
                                            : MouseCursor::DraggingHandCursor);
        repaintGraph();
    }
    void mouseMove(const MouseEvent &e) override {
        const auto p = e.position.transformedBy(plotTransform().inverted());
        if (graphVisible() && Rectangle<float>(132, 274, 696, 102).contains(p))
            setProbe(jlimit(144, 816, roundToInt(p.x)), hitNode(p));
        else
            setProbe(-1, -1);
    }
    void mouseExit(const MouseEvent &) override {
        if (dragged < 0)
            setProbe(-1, -1);
    }
    void mouseDown(const MouseEvent &e) override {
        if (!graphVisible() || !e.mods.isLeftButtonDown() || activeDrags || int(proc.channel->load()) != side)
            return;
        dragged = hitNode(e.position.transformedBy(plotTransform().inverted()));
        if (dragged < 0)
            return;
        ++activeDrags;
        const auto node = nodes[dragged];
        auto &slot = proc.slot[side];
        startFrequency = slot.raw[node.frequency]->load();
        slot.params[node.frequency]->beginChangeGesture();
        if (node.gain != Count) {
            startGain = slot.raw[node.gain]->load();
            slot.params[node.gain]->beginChangeGesture();
        }
        setProbe(-1, dragged);
    }
    void mouseDrag(const MouseEvent &e) override {
        if (dragged < 0)
            return;
        const auto node = nodes[dragged];
        const auto change = [&](Key key, float value) {
            auto &param = *proc.slot[side].params[key];
            param.setValueNotifyingHost(param.convertTo0to1(jlimit(spec[key].lo, spec[key].hi, value)));
        };
        const auto dx = e.getDistanceFromDragStartX() / plotTransform().mat00;
        change(node.frequency, startFrequency * std::exp(graphSpan() * dx / 672));
        if (node.gain != Count)
            change(node.gain, startGain - e.getDistanceFromDragStartY() * .5f);
        updateDisplay();
    }
    void finishNode() {
        if (dragged < 0)
            return;
        const auto node = nodes[dragged];
        auto &slot = proc.slot[side];
        if (node.gain != Count)
            slot.params[node.gain]->endChangeGesture();
        slot.params[node.frequency]->endChangeGesture();
        --activeDrags;
        dragged = -1;
        setProbe(-1, -1);
    }
    void mouseUp(const MouseEvent &e) override {
        finishNode();
        mouseMove(e);
    }
    void drawSpectrum(Graphics &g) const {
        // Take the peak in each log-frequency column. Interpolate narrow
        // columns between FFT bins so the bottom octave stays continuous.
        const float span = graphSpan();
        const auto bin = [&](float column) {
            return 20 * std::exp(column * span / 112) * Spectrum::size / graphRate;
        };
        const auto &levels = spectrum.levels;
        for (int i = 0; i < 112; ++i) {
            const float center = bin(i + .5f);
            const int lower = int(center);
            auto level = std::lerp(levels[lower], levels[lower + 1], center - lower);
            const auto upper = bin(float(i + 1));
            for (int k = int(std::ceil(bin(float(i)))); k < upper; ++k)
                level = std::max(level, levels[k]);
            const float h = jlimit(0.f, 72.f, level - Spectrum::floorDb);
            if (h > .5f)
                line(g, displayColour().withAlpha(.25f), 144.f + i * 6, 352 - h, 4.f, h);
        }
    }
    Colour displayColour() const {
        return skin.simple() ? (side ? flame : Colour(0xff9fbcff)) : skin.tint;
    }
    void graph(Graphics &g) const {
        Graphics::ScopedSaveState saveState(g);
        g.addTransform(plotTransform());
        const Colour t = displayColour();
        const Rectangle<float> display{24, 274, 824, 104};
        g.setColour(Colour(0xff0d1012));
        g.fillRoundedRectangle(display, 5);
        g.setColour(Colour(0xff43494c));
        g.drawRoundedRectangle(display, 5, 1);
        line(g, edge, 118, 284, 1, 84);
        const ToneResponse response(plotted, graphRate);
        for (int f : {20, 50, 100, 200, 500, 1000, 2000, 5000, 10000, 20000}) {
            if (f > graphLimit())
                continue;
            const auto x = graphX(float(f));
            line(g, Colour(0xff252c2e), x, 280, 1, 73);
            text(g, f < 1000 ? String(f) : String(f / 1000) + "k", {roundToInt(x) - 19, 354, 38, 20},
                 15, muted);
        }
        for (int dB : {-12, -6, 0, 6, 12})
            line(g, dB == 0 ? Colour(0xff636c70) : Colour(0xff202629), 144, graphY(float(dB)), 672);
        if (analyse.getToggleState())
            drawSpectrum(g);
        Path path;
        for (int i = 0; i <= 336; ++i) {
            const auto freq = 20 * std::exp(graphSpan() * i / 336);
            const auto height = graphY(response.magnitude(freq));
            if (i == 0)
                path.startNewSubPath(144, height);
            else
                path.lineTo(144.f + i * 2, height);
        }
        Path fill(path);
        fill.lineTo(816, 353);
        fill.lineTo(144, 353);
        fill.closeSubPath();
        g.setGradientFill(ColourGradient(t.withAlpha(.32f), 0, 280, t.withAlpha(.015f), 0, 353, false));
        g.fillPath(fill);
        stroke(g, path, t, 2.f);
        for (int i = 0; i < 3; ++i) {
            const auto node = nodes[i];
            const float hz = plotted[node.frequency];
            if (hz > graphLimit())
                continue;
            const float x = graphX(hz), y = graphY(response.magnitude(hz));
            const float radius = hotNode == i ? 6.f : 4.5f;
            if (hotNode == i)
                line(g, t.withAlpha(.5f), x, 280, 1, 73);
            g.setColour(hotNode == i ? t : glass);
            g.fillEllipse(x - radius, y - radius, 2 * radius, 2 * radius);
            g.setColour(hotNode == i ? paper : t);
            g.drawEllipse(x - radius, y - radius, 2 * radius, 2 * radius, 1.8f);
        }
        if (hotNode >= 0 || probeX >= 0) {
            const float hz = hotNode >= 0 ? plotted[nodes[hotNode].frequency]
                                          : 20 * std::exp(graphSpan() * (probeX - 144) / 672.f);
            const auto gainKey = hotNode >= 0 ? nodes[hotNode].gain : Count;
            const float dB = gainKey == Count ? response.magnitude(hz) : plotted[gainKey];
            if (hotNode < 0) {
                line(g, paper.withAlpha(.6f), float(probeX), 280, 1, 73);
                g.setColour(paper);
                g.fillEllipse(probeX - 3.5f, graphY(dB) - 3.5f, 7, 7);
            }
            text(g, hotNode < 0 ? "EQ + Cab" : nodes[hotNode].name, {26, 288, 90, 22}, 17, paper, true);
            text(g, String(roundToInt(hz)) + " Hz", {26, 314, 90, 22}, 16, t, true);
            text(g, (dB > 0 ? String("+") : String()) + String(dB, 1) + " dB", {26, 338, 90, 22},
                 15, paper, true);
        } else {
            text(g, "EQ + Cab", {26, 352, 90, 21}, 15, t, true);
            for (int dB : {-12, 0, 12})
                text(g, (dB > 0 ? String("+") : String()) + String(dB) + " dB",
                     {27, 306 - 2 * dB, 77, 20}, 15, dB == 0 ? paper : muted, false,
                     Justification::centredRight);
        }
    }
    void meters(Graphics &g) const {
        g.setColour(glass);
        g.fillRoundedRectangle(876, 92, 132, 430, 6);
        g.setColour(Colour(0xff34383a));
        g.drawRoundedRectangle(876, 92, 132, 430, 6, 1);
        for (int c = 0; c < 2; ++c) {
            const int x = c == 0 ? 895 : 969;
            text(g, c == 0 ? "IN" : "OUT", {x - 12, 106, 44, 21}, 16, paper, true);
            for (int j = 0; j < 48; ++j) {
                const float limit = -60 + 1.25f * (j + 1);
                const Colour colour = limit >= -1.25f ? Colour(0xffff6d5f)
                                      : limit > -10   ? Colour(0xffffc168)
                                                      : sea;
                const bool peak = hold[c] >= limit && (j == 47 || hold[c] < limit + 1.25f);
                g.setColour(levels[c] >= limit || peak ? colour : glass.interpolatedWith(colour, .125f));
                g.fillRoundedRectangle(float(x), 417.f - 6 * j, 20.f, 4.f, 1.f);
            }
            text(g, levels[c] < -65 ? String("--") : String(levels[c], 1), {x - 19, 425, 58, 24}, 17, paper,
                 true);
        }
        for (int d : {0, 5, 10, 15, 20, 25, 30, 35, 40, 45, 50, 55, 60}) {
            const int y = 136 + d * 24 / 5;
            text(g, d == 0 ? "0" : "-" + String(d), {924, y - 9, 36, 18}, 14, muted);
            line(g, edge, 920, float(y), 4);
            line(g, edge, 960, float(y), 4);
        }
        line(g, Colour(0xff292f31), 888, 455, 108);
        text(g, "Gain reduction", {881, 459, 122, 22}, 15, muted, true);
        text(g, String(levels[2], 1) + " dB", {881, 480, 122, 22}, 20, displayColour(), true);
        for (int i = 0; i < 26; ++i)
            line(g, levels[2] > i ? displayColour() : Colour(0xff282e30), 891.f + 4 * i, 506, 3, 6);
        text(g, "Source", {880, 529, 124, 24}, 16, skin.subtle(), true);
        if (skin.simple())
            return;
        text(g, "Output guard", {878, 600, 128, 20}, 15, muted);
        text(g, "-1.1 dBFS", {878, 619, 128, 20}, 16, paper, true);
    }
    void logo(Graphics &g) const {
        if (skin.analog()) {
            g.setFont(Font(FontOptions("Georgia", 26, Font::bold | Font::italic)));
            g.setColour(Colour(0xffffe8be));
            g.drawFittedText("Bass Foundry", 18, 8, 194, 40, Justification::centred, 1);
            text(g, "M A J K E Y   L A B", {23, 43, 179, 18}, 13, skin.subtle(), true);
            line(g, skin.subtle(), 25, 52, 33);
            line(g, skin.subtle(), 165, 52, 33);
            return;
        }
        for (int i = 0; i < 5; i++) {
            const float h = std::array<float, 5>{15, 31, 43, 27, 13}[i];
            g.setColour(skin.tint);
            g.fillRoundedRectangle(24.f + 7 * i, 37 - h / 2, 4.7f, h, 2.3f);
        }
        g.setFont(Font(FontOptions("Segoe UI", 25.5f, Font::bold)));
        g.setColour(skin.primary());
        g.drawText("BASS FOUNDRY", 68, 13, 189, 32, Justification::centredLeft);
        text(g, "Majkey Lab", {69, 42, 160, 20}, 15, skin.subtle(), true, Justification::centredLeft);
    }
    void compactMeters(Graphics &g) const {
        for (int i = 0; i < 2; ++i) {
            const int x = 48 + i * 397;
            text(g, i ? "Out" : "In", {x, 94, 34, 32}, 18, skin.subtle(), true, Justification::centredLeft);
            const float length = jlimit(0.f, 1.f, 1 + levels[i] / 60) * 247;
            hardware::fill(g, {x+40.f, 107, 247, 6}, 0xffdce0e5, 3);
            hardware::fill(g, {x+40.f, 107, length, 6}, levels[i] >= 0 ? 0xffc8412f : skin.tint.getARGB(), 3);
            text(g, levels[i] < -60 ? "--" : String(levels[i], 1), {x+294, 94, 48, 32}, 17, skin.primary(), true);
        }
        text(g, "GR    " + String(levels[2], 1) + " dB", {832, 94, 154, 32}, 17, skin.subtle(), true);
        text(g, "Circuit", {47, 547, 64, 45}, 18, skin.primary(), true, Justification::centredLeft);
        text(g, "Source", {366, 547, 67, 45}, 18, skin.primary(), true, Justification::centredLeft);
        for (const int y : {76, 143, 517, 624})
            line(g, Colour(0xffd4dbe1), 35, float(y), 962);
    }
    void hardwarePanel(Graphics &g) const {
        using namespace hardware;
        if (g.clipRegionIntersects({0, top, 1032, height})) {
            if (graphOpen) {
                metal(g, {0, top, 1032, height}, 0xff33322f, 0xff1a1b1a);
                text(g, "E Q U A L I Z E R", {28, 83, 729, 29}, 15, skin.subtle(), true);
                graph(g);
            } else {
                g.setImageResamplingQuality(Graphics::mediumResamplingQuality);
                g.drawImage((*rack)->image, Box(0, top, 1032, height));
                for (int i = 0; i < 2; ++i)
                    hand(g, i, hands[i] * bf::gain(-18.f - referenceDb));
            }
            if (g.clipRegionIntersects({766, 85, 224, 195})) {
                for (int i = 0; i < 3; ++i) {
                    const int y = 93 + 43 * i;
                    const String label = i == 2 ? "REDUCTION" : i == 0 ? "IN PEAK" : "OUT PEAK";
                    const auto value = levels[i] < -60 ? String("--") : String(levels[i], 1);
                    text(g, label, {784, y, 110, 21}, 15, skin.subtle(), true, Justification::centredLeft);
                    text(g, value + (i == 2 ? " dB" : " dBFS"), {893, y, 85, 21}, 15, paper, true,
                         Justification::centredRight);
                    fill(g, {782, y+23.f, 198, 12}, 0xff0a0909, 2);
                    for (int j = 0; j < 24; ++j) {
                        const float limit = -60 + 2.5f * (j + 1);
                        const bool lit = i == 2 ? levels[i] >= j + 1 :
                            levels[i] >= limit || (hold[i] >= limit && (j == 23 || hold[i] < limit + 2.5f));
                        const uint32 lamp = i == 2 ? 0xffffb556 : j >= 22 ? 0xffff5934 :
                                            j >= 19 ? 0xffffb646 : 0xffacd68d;
                        const float x = 786.f + 8 * j;
                        if (lit)
                            halo(g, x+3, y+29.f, 9, Colour(lamp).withAlpha(.35f).getARGB());
                        fill(g, {x, y+26.f, 6, 6}, lit ? lamp : 0xff2e2a21, 1);
                    }
                }
                text(g, "SOURCE", {783, 240, 61, 34}, 14, skin.subtle(), true, Justification::centredLeft);
            }
        }
        g.drawImageAt((*rack)->steel, 0, 296);
        metal(g, {0, 470, 1032, 36}, 0xff1c1c1a, 0xff262523);
        for (int y : {296, 469, 506, 640}) {
            line(g, Colour(0xff0c0c0b), 0, float(y), 1032);
            line(g, Colour(0xff4b4945), 0, y + 1.f, 1032);
        }
        for (int s : {0, 1}) {
            screw(g, s ? 1013.f : 19.f, 319, 6, s ? .86f : -.25f);
            screw(g, s ? 1013.f : 19.f, 617, 6, s ? -.4f : 1.4f);
        }
    }
    void digitalPanel(Graphics &g) const {
        const auto surface = [&](int x, int w, uint32 top, uint32 bottom) {
            if (skin.simple())
                top = bottom = 0xffffffff;
            const Rectangle<float> b(float(x), 76, float(w), 568);
            hardware::metal(g, b, top, bottom, 7);
            g.setColour(skin.simple() ? Colour(0xffd4dbe1) : Colour(0xff2e3944));
            g.drawRoundedRectangle(b.reduced(.5f), 7, 1);
        };
        surface(12, 848, 0xff1e2630, 0xff151b23);
        surface(864, 156, 0xff19212a, 0xff121920);
        for (int y : {128, 484, 524})
            line(g, Colour(skin.simple() ? 0xffe6ebef : 0xff303b47), 24, float(y), 824);
        if (g.clipRegionIntersects({22, 272, 828, 108}))
            graph(g);
        if (g.clipRegionIntersects({864, 76, 156, 568}))
            meters(g);
    }
    void paint(Graphics &g) override {
        const auto t = skin.tint;
        g.fillAll(Colour(skin.simple() ? 0xfff7f9fa : skin.analog() ? 0xff191918 : 0xff0d1218));
        if (g.clipRegionIntersects({0, 0, 226, 72}))
            logo(g);
        if (skin.analog())
            hardwarePanel(g);
        else if (compact())
            compactMeters(g);
        else
            digitalPanel(g);
        for (int i = 0; i < knobCount; ++i) {
            if (!knobs[i].isVisible())
                continue;
            const auto b = knobs[i].getBounds();
            const auto label = String(spec[knobKey(i)].name);
            const int offset = compact() ? 40 : 19;
            text(g, skin.analog() ? label.toUpperCase() : label,
                 {b.getX(), b.getY() - offset, b.getWidth(), compact() ? 30 : 21},
                 compact() ? 21.f : skin.analog() ? 15.5f : i < 6 ? 18.f : 17.f,
                 i < 6 || skin.analog() || skin.simple() ? skin.primary() : Colour(0xffcbd0d1), true);
        }
        if (!g.clipRegionIntersects({0, 645, 1032, 45}))
            return;
        g.setColour(t);
        if (!notice && hint.isEmpty() && !preset.isMouseOver() && proc.bypass->load() <= .5f)
            g.setColour(skin.channelColour(side == 0));
        g.fillEllipse(26, 665, 7, 7);
        text(g,
             notice              ? message
             : hint.isNotEmpty() ? hint
             : proc.bypass->load() > .5f ? String("Dry monitor is on")
             : preset.isMouseOver() ? String("Scroll to step through presets, or click the name to browse.")
                                 : (side ? "On Clean    /    " : "On Dirty    /    ") + alternate,
             {43, 653, 521, 31}, 16, notice ? t : skin.primary(), true, Justification::centredLeft);
        if (!compact())
            text(g, String(graphRate / 1000, std::fmod(graphRate, 1000.f) == 0 ? 0 : 1) + " kHz   /   v1.4",
                 {566, 653, 146, 31}, 15, skin.subtle(), true, Justification::centredRight);
        hardware::fill(g, {730, 649, 278, 36}, skin.simple() ? 0xffe5e9ef : 0xff080b0f, 6);
    }

};
struct Editor final : AudioProcessorEditor {
    Console console;
    explicit Editor(Foundry &p) : AudioProcessorEditor(p), console(p) {
        addAndMakeVisible(console);
        setSize(1032, 690);
        setResizable(true, true);
        setResizeLimits(774, 518, 1548, 1035);
        if (auto *c = getConstrainer())
            c->setFixedAspectRatio(1032. / 690);
    }
    void paint(Graphics &g) override { g.fillAll(ink); }
    void resized() override {
        console.setTransform(AffineTransform::scale(getWidth() / 1032.f, getHeight() / 690.f));
    }
};
} // namespace
AudioProcessorEditor *Foundry::createEditor() {
    return new Editor(*this);
}
