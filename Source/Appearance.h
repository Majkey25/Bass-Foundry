#pragma once
#include "Panel.h"
#include <FoundryViews.h>

namespace panel {
// Use the same native captures as the manual. Opening this panel never reconfigures
// the processor or changes a host parameter just to render a preview.
struct Appearance final : Component {
    struct Choice final : TextButton {
        Image preview;
        void paintButton(Graphics &g, bool over, bool down) override {
            const bool selected = getToggleState();
            const auto card = getLocalBounds().toFloat().reduced(1);
            g.setColour(Colour(down ? 0xff404145 : over ? 0xff343539 : 0xff242528));
            g.fillRoundedRectangle(card, 6);
            const auto accent = selected ? paper : over ? muted : edge;
            g.setColour(accent);
            g.drawRoundedRectangle(card, 6, selected ? 2.f : 1.f);
            g.setImageResamplingQuality(Graphics::highResamplingQuality);
            g.drawImage(preview, Rectangle<float>(8, 8, 264, 177));
            panel::text(g, getButtonText(), {16, 189, 180, 39}, 19, paper, true, Justification::centredLeft);
            g.setColour(accent);
            g.drawEllipse(242, 200, 17, 17, 1.6f);
            if (selected)
                g.fillEllipse(246, 204, 9, 9);
            if (hasKeyboardFocus(false)) {
                g.setColour(sea);
                g.drawRoundedRectangle(card.reduced(4), 4, 1.5f);
            }
        }
    };
    struct Dismiss final : TextButton {
        void paintButton(Graphics &g, bool over, bool) override {
            g.setColour(over || hasKeyboardFocus(false) ? paper : muted);
            g.drawLine(13, 13, 27, 27, 2);
            g.drawLine(13, 27, 27, 13, 2);
        }
    };
    Choice choices[3];
    Dismiss close;
    std::function<void(int)> finish;
    static constexpr const char *names[]{"Analog", "Modern", "Simple"};
    Rectangle<int> dialog{56, 175, 920, 340};

    Appearance() {
        setComponentID("appearanceDialog");
        setTitle("Appearance");
        setFocusContainerType(FocusContainerType::keyboardFocusContainer);
        setBounds(0, 0, 1032, 690);
        for (int i = 0; i < 3; ++i) {
            auto &button = choices[i];
            addAndMakeVisible(button);
            button.setButtonText(names[i]);
            button.setBounds(80 + 296 * i, 251, 280, 234);
            button.onClick = [this, i] { finish(i); };
        }
        addAndMakeVisible(close);
        close.setButtonText("Close");
        close.setBounds(914, 192, 40, 40);
        close.onClick = [this] { finish(-1); };
    }
    void open(Look look) {
        if (choices[0].preview.isNull()) {
            using namespace FoundryViews;
            // Keep enough detail for a 150% editor without scaling a full capture on every hover.
            const auto preview = [](const char *bytes, int size) {
                return ImageCache::getFromMemory(bytes, size).rescaled(516, 345, Graphics::highResamplingQuality);
            };
            choices[0].preview = preview(clean_png, clean_pngSize);
            choices[1].preview = preview(dirty_png, dirty_pngSize);
            choices[2].preview = preview(simple_png, simple_pngSize);
        }
        mark(look);
        setVisible(true);
        if (isShowing())
            choices[int(look)].grabKeyboardFocus();
    }
    void mark(Look look) {
        for (int i = 0; i < 3; ++i)
            choices[i].setToggleState(i == int(look), dontSendNotification);
    }
    bool keyPressed(const KeyPress &key) override {
        if (key == KeyPress::escapeKey) {
            finish(-1);
            return true;
        }
        if (key == KeyPress::leftKey || key == KeyPress::rightKey) {
            int from = 0;
            for (int i = 0; i < 3; ++i)
                if (choices[i].hasKeyboardFocus(false))
                    from = i;
            choices[(from + (key == KeyPress::leftKey ? 2 : 1)) % 3].grabKeyboardFocus();
            return true;
        }
        return false;
    }
    void mouseDown(const MouseEvent &e) override {
        if (e.mods.isLeftButtonDown() && !dialog.contains(e.getPosition()))
            finish(-1);
    }
    void paint(Graphics &g) override {
        g.fillAll(Colour(0xb8000000));
        g.setColour(Colour(0xff17181b));
        g.fillRoundedRectangle(dialog.toFloat(), 10);
        g.setColour(edge);
        g.drawRoundedRectangle(dialog.toFloat(), 10, 1);
        text(g, "Appearance", {84, 189, 500, 48}, 25, paper, true, Justification::centredLeft);
    }
};
} // namespace panel
