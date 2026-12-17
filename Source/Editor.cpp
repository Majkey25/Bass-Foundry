#include "Panel.h"
using namespace juce;
using namespace bf;
using namespace panel;
namespace {
struct Console final : Component, private Timer {
    Foundry &proc;
    Skin skin;
    TextButton clean{"CLEAN"}, dirty{"DIRTY"}, prev{"<"}, next{">"}, preset, save{"Save as"}, monitor{"Dry"},
        src;
    TextButton circuit[6], tabs[3];
    Slider knobs[30];
    std::unique_ptr<Foundry::Tree::SliderAttachment> links[30];
    TextEditor title;
    TooltipWindow tips{this, 650};
    String message;
    int side = -1, notice = 0, activeDrags = 0;
    float levels[3]{-72, -72, 0};
    explicit Console(Foundry &p) : proc(p) {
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
        prev.setTitle("Previous factory preset");
        next.setTitle("Next factory preset");
        prev.setTooltip("Previous factory preset");
        next.setTooltip("Next factory preset");
        button(clean, 252, 18, 82, 40, [this] { select(0); });
        button(dirty, 338, 18, 82, 40, [this] { select(1); });
        button(prev, 444, 18, 36, 40, [this] { step(-1); });
        button(next, 764, 18, 36, 40, [this] { step(1); });
        preset.setComponentID("patch");
        button(preset, 484, 18, 276, 40, [this] { menu(); });
        button(save, 812, 18, 98, 40, [this] {
            if (title.isVisible())
                commit();
            else
                beginSave();
        });
        button(monitor, 922, 18, 86, 40, [this] {
            Foundry::set(*proc.state.getParameter("dry"), proc.bypass->load() > .5f ? 0.f : 1.f);
            sync();
        });
        monitor.setTooltip("Monitor the selected instrument input without the effect.");
        button(src, 880, 556, 124, 36, [this] { sourceMenu(); });
        src.setTooltip("Select the left channel, the right channel or their average.");
        addChildComponent(title);
        title.setBounds(preset.getBounds());
        title.setFont(face(18));
        title.setInputRestrictions(58);
        title.onReturnKey = [this] { commit(); };
        title.onEscapeKey = [this] { cancelSave(); };
        for (int i = 0; i < 6; i++) {
            circuit[i].setComponentID("circuit");
            circuit[i].setButtonText(circuits[i]);
            button(circuit[i], 26 + 138 * i, 86, 130, 34, [this, i] {
                Foundry::set(*proc.slot[side].params[Model], float(i));
                sync();
            });
        }
        for (int i = 0; i < 3; i++) {
            tabs[i].setComponentID("tab");
            tabs[i].setButtonText(StringArray{"Dynamics", "Effects", "Advanced"}[i]);
            button(tabs[i], 22 + 118 * i, 487, 116, 37, [this, i] { show(i); });
        }
        for (int i = 0; i < 30; i++) {
            auto &k = knobs[i];
            auto &d = spec[i];
            addAndMakeVisible(k);
            k.setName(d.name);
            k.setTooltip(d.hint);
            if (i < 6)
                k.setComponentID("main");
            k.setSliderStyle(Slider::RotaryHorizontalVerticalDrag);
            k.setRotaryParameters(pi * 1.23f, pi * 2.77f, true);
            k.setTextBoxStyle(Slider::TextBoxBelow, false, 110, 22);
            k.setTextValueSuffix(String(" ") + d.unit);
            // A host may automate Channel while a knob still owns a parameter gesture.
            k.onDragStart = [this] { ++activeDrags; };
            k.onDragEnd = [this] { --activeDrags; };
            k.setMouseDragSensitivity(195);
            k.setScrollWheelEnabled(true);
            k.setBounds(27 + 138 * (i % 6), i < 6 ? 154 : i < 12 ? 391 : 548, 128, i < 6 ? 122 : 90);
        }
        show(0);
        timerCallback();
        startTimerHz(30);
    }
    ~Console() override {
        stopTimer();
        setLookAndFeel(nullptr);
    }
    void select(int s) {
        Foundry::set(*proc.state.getParameter("channel"), float(s));
        sync();
    }
    void show(int n) {
        for (int i = 0; i < 3; i++)
            tabs[i].setToggleState(i == n, dontSendNotification);
        for (int i = 12; i < 30; i++)
            knobs[i].setVisible((i - 12) / 6 == n);
        repaint();
    }
    void sync() {
        int mode = proc.channel->load() > .5f;
        // Don't move a pending text edit to the other channel during automation.
        if (mode != side && side >= 0)
            for (auto &knob : knobs)
                if (auto *editor = dynamic_cast<TextEditor *>(Component::getCurrentlyFocusedComponent());
                    editor && knob.isParentOf(editor))
                    return;
        if (mode != side && activeDrags == 0) {
            cancelSave();
            side = mode;
            skin.tint = side ? flame : sea;
            title.setColour(TextEditor::focusedOutlineColourId, skin.tint);
            for (int i = 0; i < 30; i++) {
                links[i].reset();
                auto *param = proc.slot[side].params[i];
                links[i] = std::make_unique<Foundry::Tree::SliderAttachment>(
                    proc.state, param->getParameterID(), knobs[i]);
                knobs[i].setDoubleClickReturnValue(true, spec[i].normal);
            }
            clean.setToggleState(!side, dontSendNotification);
            dirty.setToggleState(side, dontSendNotification);
            repaint();
        }
        for (int i = 0; i < 6; i++)
            circuit[i].setToggleState(i == int(proc.slot[side].raw[Model]->load()), dontSendNotification);
        monitor.setToggleState(proc.bypass->load() > .5f, dontSendNotification);
        const bool mono = proc.getTotalNumInputChannels() == 1;
        src.setEnabled(!mono);
        src.setButtonText(
            mono ? String("Mono")
                 : StringArray{"L  /  Left", "R  /  Right", "L + R  /  Sum"}[int(proc.source->load())]);
        // Keep the marker visible when a long preset name is truncated.
        const auto label = (proc.isModified(side) ? "*  " : "") + proc.label(side);
        preset.setButtonText(label);
        if (preset.getTooltip() != label)
            preset.setTooltip(label);
    }
    void step(int direction) {
        cancelSave();
        auto &list = bank(side);
        int n = int(list.size());
        int index = direction > 0 ? -1 : 0;
        for (int i = 0; i < n; ++i)
            if (proc.label(side) == list[size_t(i)].name)
                index = i;
        proc.factory(side, (index + direction + n) % n);
        sync();
    }
    void menu() {
        auto files = Foundry::library(side).findChildFiles(File::findFiles, false, "*.bfpatch");
        files.sort();
        PopupMenu m;
        int n = 0;
        m.addSectionHeader(side ? "DIRTY   /   FACTORY" : "CLEAN   /   FACTORY");
        for (auto &f : bank(side))
            m.addItem(++n, f.name, true, proc.label(side) == f.name);
        if (!files.isEmpty()) {
            m.addSeparator();
            m.addSectionHeader("MY PRESETS");
            for (auto &f : files)
                m.addItem(++n, f.getFileNameWithoutExtension(), true,
                          proc.label(side) == f.getFileNameWithoutExtension());
        }
        m.showMenuAsync(PopupMenu::Options().withTargetComponent(&preset).withMinimumWidth(264),
                        [self = SafePointer<Console>(this), files, s = side](int id) {
                            if (!self || !id || self->side != s)
                                return;
                            const int count = int(bank(s).size());
                            if (id <= count)
                                self->proc.factory(s, id - 1);
                            else if (auto r = self->proc.recall(s, files[id - 1 - count]); r.failed())
                                self->notify(r.getErrorMessage());
                            self->sync();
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
    void updateDisplay() {
        const auto v = proc.slot[side].values();
        const auto rate = proc.getSampleRate() > 0 ? float(proc.getSampleRate()) : 48000.f;
        if (plotted != v || graphRate != rate) {
            plotted = v;
            graphRate = rate;
            repaint(16, 282, 840, 92);
            repaint(0, 648, 1032, 42);
        }
        String help;
        for (int i = 0; i < 30; ++i)
            if (knobs[i].isShowing() &&
                (knobs[i].isMouseOverOrDragging() || knobs[i].hasKeyboardFocus(true))) {
                help = spec[i].hint;
                break;
            }
        if (help != hint) {
            hint = help;
            repaint(0, 648, 1032, 42);
        }
    }
    void timerCallback() override {
        sync();
        updateDisplay();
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
        if (changed)
            repaint(866, 108, 156, 422);
    }

    int probeX = -1;
    void setProbe(int x) {
        if (x == probeX)
            return;
        probeX = x;
        repaint(20, 280, 832, 94);
    }
    void mouseMove(const MouseEvent &e) override {
        setProbe(Rectangle<int>(136, 284, 681, 86).contains(e.getPosition()) ? e.x : -1);
    }
    void mouseExit(const MouseEvent &) override { setProbe(-1); }
    void graph(Graphics &g) const {
        const Colour t = skin.tint;
        const Rectangle<float> display{24, 284, 824, 86};
        g.setColour(glass);
        g.fillRoundedRectangle(display, 5);
        g.setColour(Colour(0xff3d4143));
        g.drawRoundedRectangle(display, 5, 1);
        text(g, "EQ + Cab", {30, 292, 76, 21}, 17, paper, true);
        if (probeX < 0) {
            text(g, "+18 dB", {30, 317, 76, 18}, 15, muted);
            text(g, "-18 dB", {30, 337, 76, 18}, 15, muted);
        }
        line(g, edge, 110, 294, 1, 66);

        const float maxFreq = std::min(20000.f, graphRate * .49f);
        const float span = std::log(maxFreq / 20);
        const auto at = [span](float hz) { return 136 + 680 * std::log(hz / 20) / span; };
        const auto y = [](float dB) { return 321 - jlimit(-18.f, 18.f, dB) * 1.56f; };
        for (int f : {20, 50, 100, 200, 500, 1000, 2000, 5000, 10000, 20000}) {
            if (f > maxFreq)
                continue;
            const auto x = at(float(f));
            line(g, Colour(0xff242b2e), x, 293, 1, 57);
            text(g, f < 1000 ? String(f) : String(f / 1000) + "k", {roundToInt(x) - 19, 350, 38, 17}, 14,
                 muted);
        }
        for (int dB : {-12, -6, 0, 6, 12})
            line(g, dB == 0 ? Colour(0xff485257) : Colour(0xff202629), 136, y(float(dB)), 680);
        const ToneResponse response(plotted, graphRate);
        Path path;
        for (int i = 0; i <= 340; ++i) {
            const auto freq = 20 * std::exp(span * i / 340);
            const auto height = y(response.magnitude(freq));
            if (i == 0)
                path.startNewSubPath(136, height);
            else
                path.lineTo(136.f + i * 2, height);
        }
        Path fill(path);
        fill.lineTo(816, 350);
        fill.lineTo(136, 350);
        fill.closeSubPath();
        g.setGradientFill(ColourGradient(t.withAlpha(.32f), 0, 291, t.withAlpha(.015f), 0, 350, false));
        g.fillPath(fill);
        stroke(g, path, t, 2.f);
        for (float f : {plotted[BodyHz], plotted[BiteHz], plotted[Cab]}) {
            if (f > maxFreq)
                continue;
            const float x = at(f), cy = y(response.magnitude(f));
            g.setColour(glass);
            g.fillEllipse(x - 3.5f, cy - 3.5f, 7, 7);
            g.setColour(t);
            g.drawEllipse(x - 3.5f, cy - 3.5f, 7, 7, 1.8f);
        }
        if (probeX >= 0) {
            const float freq = 20 * std::exp(span * (probeX - 136) / 680.f);
            const float dB = response.magnitude(freq);
            line(g, paper.withAlpha(.6f), float(probeX), 293, 1, 57);
            g.setColour(paper);
            g.fillEllipse(probeX - 3.5f, y(dB) - 3.5f, 7, 7);
            text(g, String(roundToInt(freq)) + " Hz", {28, 317, 80, 18}, 15, t, true);
            text(g, (dB > 0 ? String("+") : String()) + String(dB, 1) + " dB", {28, 337, 80, 18}, 15, paper,
                 true);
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
        text(g, String(levels[2], 1) + " dB", {881, 480, 122, 22}, 20, skin.tint, true);
        for (int i = 0; i < 26; ++i)
            line(g, levels[2] > i ? skin.tint : Colour(0xff282e30), 891.f + 4 * i, 506, 3, 6);
        text(g, "Source", {880, 529, 124, 24}, 16, muted, true);
        text(g, "Output guard", {878, 600, 128, 20}, 15, muted);
        text(g, "-1.1 dBFS", {878, 619, 128, 20}, 16, paper, true);
    }
    void paint(Graphics &g) override {
        const auto t = skin.tint;
        g.fillAll(ink);
        for (int i = 0; i < 5; i++) {
            const float h = std::array<float, 5>{15, 31, 43, 27, 13}[i];
            g.setColour(t);
            g.fillRoundedRectangle(24.f + 7 * i, 37 - h / 2, 4.7f, h, 2.3f);
        }
        g.setFont(Font(FontOptions("Segoe UI", 25.5f, Font::bold)));
        g.setColour(paper);
        g.drawText("BASS FOUNDRY", 68, 13, 189, 32, Justification::centredLeft);
        text(g, "Majkey Lab", {69, 42, 160, 20}, 15, muted, true, Justification::centredLeft);
        const auto surface = [&](int x, int y, int w, int h, Colour top, Colour bottom) {
            g.setGradientFill(ColourGradient(top, float(x), float(y), bottom, float(x), float(y + h), false));
            g.fillRoundedRectangle(float(x), float(y), float(w), float(h), 7.f);
            g.setColour(edge);
            g.drawRoundedRectangle(x + .5f, y + .5f, w - 1.f, h - 1.f, 7, 1.f);
        };
        surface(12, 76, 848, 568, Colour(0xff2e3235), Colour(0xff212427));
        surface(864, 76, 156, 568, Colour(0xff25292b), Colour(0xff191c1e));
        for (int y : {128, 484, 524}) {
            line(g, Colour(0xff15191b), 24, float(y), 824);
            line(g, Colour(0xff3c4043), 24, float(y + 1), 824);
        }
        if (g.clipRegionIntersects({24, 284, 824, 86}))
            graph(g);
        for (int i = 0; i < 30; ++i)
            if (knobs[i].isVisible()) {
                const auto bounds = knobs[i].getBounds();
                text(g, String(spec[i].name), {bounds.getX(), bounds.getY() - 19, bounds.getWidth(), 21},
                     i < 6 ? 18 : 17, i < 6 ? paper : Colour(0xffcbd0d1), true);
            }
        text(g, "Double-click to reset a dial", {480, 491, 350, 26}, 15, muted, false,
             Justification::centredRight);
        if (g.clipRegionIntersects({864, 76, 156, 568}))
            meters(g);
        g.setColour(t);
        g.fillEllipse(26, 665, 7, 7);
        text(g,
             notice              ? message
             : hint.isNotEmpty() ? hint
             : side              ? "Dirty   /   Parallel drive with clean lows"
                                 : "Clean   /   Fingerstyle and studio tones",
             {43, 653, 730, 31}, 16, notice ? t : paper, true, Justification::centredLeft);
        text(g, String(graphRate / 1000, std::fmod(graphRate, 1000.f) == 0 ? 0 : 1) + " kHz    /    v1.1",
             {790, 653, 212, 31}, 15, muted, true, Justification::centredRight);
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
