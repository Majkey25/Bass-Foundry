#pragma once
#include "Plugin.h"
#include "Response.h"

namespace panel {
using namespace juce;
using namespace bf;
enum class Look { analog, modern, simple };
const Colour ink(0xff111315), glass(0xff0c0f11), paper(0xfff3f2ea), muted(0xffadb4b7), edge(0xff404447),
    sea(0xff77e6ce), flame(0xffffaa67);

inline Font face(float h, bool strong = false) {
    return Font(FontOptions(strong ? "Segoe UI Semibold" : "Segoe UI", h, Font::plain));
}
inline void text(Graphics &g, const String &s, Rectangle<int> r, float h, Colour c, bool strong = false,
                 int align = Justification::centred) {
    g.setFont(face(h, strong));
    g.setColour(c);
    g.drawText(s, r, align, true);
}
inline void line(Graphics &g, Colour c, float x, float y, float w, float h = 1) {
    g.setColour(c);
    g.fillRect(x, y, w, h);
}
inline void stroke(Graphics &g, const Path &p, Colour c, float w = 1.6f) {
    g.setColour(c);
    g.strokePath(p, PathStrokeType(w, PathStrokeType::curved, PathStrokeType::rounded));
}

// Cache the machined faces once per editor. Only the pointer and scale move.
inline Image dialFace(bool alloy) {
    const int size = 224;
    Image image(Image::ARGB, size, size, true);
    Image::BitmapData pixels(image, Image::BitmapData::writeOnly);
    for (int y = 0; y < size; ++y)
        for (int x = 0; x < size; ++x) {
            const float u = (x + .5f) * 2 / size - 1, v = (y + .5f) * 2 / size - 1;
            const float r = std::sqrt(u * u + v * v);
            if (r >= 1)
                continue;
            const float theta = std::atan2(v, u);
            // A knurled black skirt, raised shoulder and inset spun-metal cap.
            const float light = -.88f * std::sin(theta) - .48f * std::cos(theta);
            const float ridge = std::cos(40 * theta);
            const float brushed = 3.f * std::cos(r * 285) + 1.8f * std::cos(r * 137);
            const float shine = std::pow(std::abs(std::cos(theta + .93f)), 12.f);
            const float sheen = std::cos(theta * 2 + 1.1f) * .68f + std::sin(theta * 6 - .4f) * .32f;
            float v0;
            if (r > .974f)
                v0 = 11 + 7 * light;
            else if (r > .835f)
                v0 = 18 + 10 * light + (13 + 11 * light) * ridge + 8 * ridge * ridge + 9 * shine;
            else if (r > .799f)
                v0 = 32 + 25 * light + 7 * ridge;
            else if (r > .745f)
                v0 = 24 - 17 * light;
            else if (r > .718f)
                v0 = 8;
            else if (r > .667f)
                v0 = (alloy ? 136 : 49) + (alloy ? 104 : 38) * light + 24 * shine;
            else if (r > .648f)
                v0 = alloy ? 212 - 28 * light : 18;
            else if (alloy)
                v0 = 148 + 59 * sheen - 36 * v + 60 * shine + brushed;
            else
                v0 = 44 - 28 * v + 8 * sheen + 8 * shine + brushed * .42f;
            const float c = jlimit(0.f, 1.f, v0 / 255);
            const bool silver = alloy && r < .72f;
            pixels.setPixelColour(x, y, Colour::fromFloatRGBA(c, silver ? c * .98f : c,
                                      silver ? c * .92f : std::min(1.f, c * 1.03f),
                                      jlimit(0.f, 1.f, (1 - r) * size * .5f)));
        }
    return image;
}

struct Skin final : LookAndFeel_V4 {
    Colour tint = sea;
    Look look = Look::analog;
    bool analog() const { return look == Look::analog; }
    bool simple() const { return look == Look::simple; }
    Colour primary() const { return simple() ? Colour(0xff171e27) : paper; }
    Colour subtle() const { return simple() ? Colour(0xff515e6b) : analog() ? Colour(0xffcabfa9) : muted; }
    Colour channelColour(bool dirty) const {
        if (analog())
            return Colour(dirty ? 0xffff8854 : 0xffffc36f);
        if (simple())
            return Colour(dirty ? 0xffad391b : 0xff1a2526);
        return dirty ? Colour(0xffff8762) : Colour(0xff9fefcb);
    }
    void setLook(Look current, bool dirty) {
        look = current;
        tint = channelColour(dirty);
        setColour(Label::textColourId, primary());
        setColour(Slider::textBoxTextColourId, primary());
        setColour(TextEditor::focusedOutlineColourId, simple() ? Colour(0xff83aaff) : tint);
    }
    Image alloy = dialFace(true), carbon = dialFace(false);
    Skin() {
        setColour(Label::textColourId, paper);
        setColour(PopupMenu::backgroundColourId, Colour(0xff1a1e21));
        setColour(PopupMenu::textColourId, paper);
        setColour(PopupMenu::highlightedBackgroundColourId, Colour(0xff384247));
        setColour(PopupMenu::highlightedTextColourId, Colours::white);
        setColour(TextEditor::backgroundColourId, glass);
        setColour(TextEditor::textColourId, paper);
        setColour(TextEditor::focusedOutlineColourId, muted);
        setColour(Slider::textBoxTextColourId, paper);
        setColour(Slider::textBoxOutlineColourId, Colours::transparentBlack);
        setColour(TooltipWindow::backgroundColourId, glass);
        setColour(TooltipWindow::textColourId, paper);
        setColour(TooltipWindow::outlineColourId, edge);
    }
    Font getLabelFont(Label &label) override {
        const auto *knob = label.findParentComponentOfClass<Slider>();
        return face(knob && knob->getSliderStyle() == Slider::LinearVertical ? 21.f : 16.f, true);
    }
    Font getPopupMenuFont() override { return face(17); }
    void drawButtonBackground(Graphics &g, Button &b, const Colour &, bool over, bool down) override {
        const auto id = b.getComponentID();
        const auto r = b.getLocalBounds().toFloat().reduced(.6f);
        const bool on = b.getToggleState();
        const bool focus = b.hasKeyboardFocus(false);
        if (id == "appearance" || id == "save" || b.getButtonText() == "<" || b.getButtonText() == ">") {
            if (over || down || focus) {
                g.setColour(primary().withAlpha(down ? .16f : .08f));
                g.fillRoundedRectangle(r, 4);
            }
            if (focus) {
                g.setColour(tint);
                g.drawRoundedRectangle(r, 4, 1);
            }
            return;
        }
        if (id == "tab" || id == "spectrum" || id == "reference") {
            if (id == "tab" && (on || over))
                line(g, on ? tint : subtle(), 8, r.getBottom() - 2, r.getWidth() - 16, 2);
            if (focus) {
                g.setColour(muted);
                g.drawRoundedRectangle(r, 4, 1);
            }
            return;
        }
        const bool lit = on && (id == "channel" || id == "dry");
        if (simple()) {
            const bool selector = id == "channel" || id == "dry";
            if (on || over || down) {
                g.setColour(on ? tint : Colour(0xffe7e8e4));
                g.fillRoundedRectangle(r, 5);
            }
            if (focus || (selector && over) || id == "modelMenu" || id == "src") {
                g.setColour(focus ? tint : Colour(0xffd2d4d0));
                g.drawRoundedRectangle(r, 5, 1);
            }
            return;
        }
        if (analog()) {
            const bool inset = id == "patch" || id == "src";
            g.setColour(Colour(0xff090b0d));
            g.fillRoundedRectangle(r, 4);
            g.setColour(Colour(0xff555b5e));
            g.drawRoundedRectangle(r, 4, 1);
            if (!inset) {
                const bool pressed = on || down;
                const auto key = r.reduced(3, 3).translated(0, pressed ? 1.f : -1.f);
                const auto a = lit ? tint.brighter(.22f) : Colour(pressed ? 0xff212629 : 0xff525a60);
                const auto z = lit ? tint.darker(.3f) : Colour(pressed ? 0xff404448 : 0xff262a2e);
                g.setGradientFill(ColourGradient(a, 0, key.getY(), z, 0, key.getBottom(), false));
                g.fillRoundedRectangle(key, 2);
                line(g, Colour(pressed ? 0x16000000 : 0x709aa2ac), 5, key.getY(), r.getWidth()-9, 1);
                line(g, Colour(pressed ? 0x55a19a91 : 0xb4000000), 5, key.getBottom(), r.getWidth()-9, 1);
            }
            if (over || focus) {
                g.setColour(focus ? paper : tint);
                g.drawRoundedRectangle(r, 4, 1);
            }
            return;
        }
        if (id == "circuit") {
            if (over || on) {
                g.setColour(on ? tint.withAlpha(.08f) : Colour(0xff242629));
                g.fillRoundedRectangle(r.reduced(3, 5), 4);
            }
        } else {
            const auto background = lit ? tint : Colour(id == "patch" ? 0xff252729 : 0xff292b2e);
            g.setColour(down ? background.darker(.15f) : over ? background.brighter(.12f) : background);
            g.fillRoundedRectangle(r, 4);
        }
        if (focus) {
            g.setColour(paper);
            g.drawRoundedRectangle(r, 4, 1);
        }
    }
    void drawButtonText(Graphics &g, TextButton &b, bool, bool) override {
        const auto id = b.getComponentID();
        const auto name = b.getButtonText();
        const auto r = b.getLocalBounds();
        const auto on = b.getToggleState();
        const float cx = r.getWidth() * .5f, cy = r.getHeight() * .5f;
        const Colour foreground = on ? (simple() ? Colours::white : ink) : primary();
        if (id == "reference") {
            text(g, name, r, 15, b.isMouseOver() ? tint : subtle(), true);
            Path arrow;
            arrow.startNewSubPath(cx + 58, cy - 2);
            arrow.lineTo(cx + 62, cy + 2);
            arrow.lineTo(cx + 66, cy - 2);
            stroke(g, arrow, tint, 1.3f);
        } else if (id == "appearance") {
            Path mark;
            mark.addRoundedRectangle(8, cy - 7, 17, 14, 2);
            mark.startNewSubPath(14, cy - 7);
            mark.lineTo(14, cy + 7);
            mark.startNewSubPath(14, cy);
            mark.lineTo(25, cy);
            stroke(g, mark, subtle(), 1.45f);
            text(g, name, r.withTrimmedLeft(27), 16, primary(), true);
        } else if (id == "patch" || id == "src" || id == "modelMenu") {
            const auto body = r.withTrimmedLeft(14).withTrimmedRight(30);
            if (id == "patch") {
                text(g, name, body, 20, primary(), true, Justification::centred);
            } else {
                text(g, name, body, 16, primary(), true, Justification::centredLeft);
            }
            float x = r.getRight() - 17.f;
            Path p;
            p.startNewSubPath(x - 4, cy - 2);
            p.lineTo(x, cy + 2);
            p.lineTo(x + 4, cy - 2);
            if (b.isEnabled())
                stroke(g, p, tint);
        } else if (name == "<" || name == ">") {
            float d = name == "<" ? -1.f : 1.f;
            Path p;
            p.startNewSubPath(cx - 2 * d, cy - 5);
            p.lineTo(cx + 3 * d, cy);
            p.lineTo(cx - 2 * d, cy + 5);
            stroke(g, p, primary(), 1.8f);
        } else if (id == "circuit") {
            if (analog()) {
                g.setColour(Colour(0xff11100d));
                g.fillEllipse(12, cy - 4.5f, 9, 9);
                if (on) {
                    g.setGradientFill(ColourGradient(tint, 16.5f, cy, tint.withAlpha(0.f), 16.5f, cy+11, true));
                    g.fillEllipse(5.5f, cy-11, 22, 22);
                }
                g.setColour(on ? Colour(0xffffe4ad) : Colour(0xff3d3024));
                g.fillEllipse(14, cy - 2.5f, 5, 5);
            }
            Path symbol;
            for (int i = 0; i < 6; ++i)
                if (name == circuits[i]) {
                    Engine e;
                    e.weights[i] = 1;
                    e.drive = std::array<float, 6>{.67f, 1.8f, 1.6f, 2.1f, 1.25f, 1.05f}[i];
                    e.p[Bias] = i == 1 ? 90.f : 0.f;
                    for (int n = 0; n <= 40; ++n) {
                        const float x = n * .6f + cx - 38;
                        const float y = cy - 7.f * e.distort(std::sin(n * bf::pi / 20));
                        if (n == 0)
                            symbol.startNewSubPath(x, y);
                        else
                            symbol.lineTo(x, y);
                    }
                }
            const auto c = on ? (simple() ? Colours::white : tint) : (analog() ? primary() : subtle());
            stroke(g, symbol, on ? c : subtle());
            text(g, name, r.withTrimmedLeft(33), 17, c, true);
        } else if (id == "spectrum") {
            const auto c = on ? tint : subtle();
            for (int i = 0; i < 6; ++i) {
                const float h = std::array<float, 6>{6, 13, 16, 8, 11, 5}[i];
                line(g, c, 12.f + 4 * i, cy + 8 - h, 2.5f, h);
            }
            text(g, name, r.withTrimmedLeft(35), 16, c, true);
        } else if (id == "dry") {
            const Colour col = foreground;
            Path ring;
            ring.addCentredArc(cx - 17, cy + 1, 6, 6, 0, .65f, 2 * bf::pi - .65f, true);
            ring.startNewSubPath(cx - 17, cy - 7);
            ring.lineTo(cx - 17, cy);
            stroke(g, ring, col);
            text(g, name, r.withTrimmedLeft(20), 16, col, true);
        } else if (id == "save") {
            Path p;
            p.startNewSubPath(14, cy - 7);
            p.lineTo(26, cy - 7);
            p.lineTo(26, cy + 7);
            p.lineTo(20, cy + 3);
            p.lineTo(14, cy + 7);
            p.closeSubPath();
            stroke(g, p, subtle());
            text(g, name, r.withTrimmedLeft(21), 16, primary(), true);
        } else {
            const bool tab = id == "tab";
            text(g, name, r, tab ? 17 : 18, tab ? (on ? tint : subtle()) : foreground, true);
        }
    }

    void drawLinearSlider(Graphics &g, int x, int y, int w, int h, float pos, float, float,
                          Slider::SliderStyle, Slider &slider) override {
        const float cx = x + w * .5f;
        const float base = slider.getMinimum() < 0 && slider.getMaximum() > 0
                               ? float(y + h * (1 - slider.valueToProportionOfLength(0)))
                               : float(y + h);
        const auto track = Colour(0xffd9dbd7);
        g.setColour(track);
        g.fillRoundedRectangle(cx - 2, float(y), 4, float(h), 2);
        g.setColour(tint);
        g.fillRoundedRectangle(cx - 2, std::min(pos, base), 4, std::abs(pos - base), 2);
        if (base < y + h)
            line(g, subtle(), cx - 8, base, 16, 1);
        const bool hot = slider.isMouseOverOrDragging() || slider.hasKeyboardFocus(true);
        g.setColour(hot ? Colour(0xff4a5e61) : tint);
        g.fillRoundedRectangle(cx - 20, pos - 8, 40, 16, 3);
        line(g, Colours::white, cx - 12, pos - .75f, 24, 1.5f);
    }
    void drawRotarySlider(Graphics &g, int x, int y, int w, int h, float pos, float lo, float hi,
                          Slider &slider) override {
        const bool main = slider.getComponentID() == "main";
        const bool active = slider.isMouseOverOrDragging() || slider.hasKeyboardFocus(true);
        const float cx = x + w * .5f, cy = y + h * .5f + 2, outer = std::min(w, h) * .5f;
        const float angle = lo + pos * (hi - lo);
        const float zero = slider.getMinimum() < 0 && slider.getMaximum() > 0
                               ? lo + float(slider.valueToProportionOfLength(0)) * (hi - lo)
                               : lo;
        const auto arc = [&](float start, float end, float radius, Colour c, float width) {
            Path p;
            p.addCentredArc(cx, cy, radius, radius, 0, start, end, true);
            stroke(g, p, c, width);
        };
        const float rim = outer - (main ? 7.f : 5.f), radius = rim - 4;
        if (!analog()) {
            const float size = main ? 3.2f : 2.5f;
            if (!simple()) {
                g.setColour(Colour(0x9c070709));
                g.fillEllipse(cx - radius, cy - radius + 2, 2 * radius, 2 * radius);
                g.setGradientFill(ColourGradient(Colour(0xff393b3e), cx, cy - radius,
                                                 Colour(0xff222325), cx, cy + radius, false));
                g.fillEllipse(cx - radius, cy - radius, 2 * radius, 2 * radius);
                g.setColour(Colour(0xff55575a));
                g.drawEllipse(cx - radius, cy - radius, 2 * radius, 2 * radius, 1);
            }
            arc(lo, hi, rim, Colour(simple() ? 0xffd9dfe5 : 0xff464749), size);
            if (std::abs(zero - angle) > .001f)
                arc(std::min(zero, angle), std::max(zero, angle), rim, tint, size);
            const float dx = std::sin(angle), dy = -std::cos(angle);
            g.setColour(primary());
            g.drawLine(cx + radius * .27f * dx, cy + radius * .27f * dy,
                       cx + radius * .9f * dx, cy + radius * .9f * dy, main ? 3.5f : 2.7f);
            if (active)
                arc(lo, hi, outer - 1, tint, 1);
            return;
        }
        const int steps = main ? 30 : 20;
        for (int i = 0; i <= steps; ++i) {
            const float a = lo + (hi - lo) * i / steps, dx = std::sin(a), dy = -std::cos(a);
            const bool major = i % 5 == 0;
            const float length = major ? 5.f : 2.3f;
            g.setColour(major ? paper : Colour(0xffa7a9a8));
            g.drawLine(cx + outer * dx, cy + outer * dy, cx + (outer - length) * dx,
                       cy + (outer - length) * dy, major ? 1.65f : 1.f);
        }
        const float knob = outer - 8;
        for (int i = 6; i > 0; --i) {
            g.setColour(Colour(0x36020304));
            g.fillEllipse(cx - knob - i + 1, cy - knob - i + 4, 2 * (knob + i), 2 * (knob + i));
        }
        g.setOpacity(1.f);
        g.setImageResamplingQuality(Graphics::highResamplingQuality);
        g.drawImage(main ? alloy : carbon,
                    Rectangle<float>(cx - knob, cy - knob, 2 * knob, 2 * knob));
        const float dx = std::sin(angle), dy = -std::cos(angle);
        Path needle;
        needle.startNewSubPath(cx + dx * knob * .36f, cy + dy * knob * .36f);
        needle.lineTo(cx + dx * knob * .69f, cy + dy * knob * .69f);
        stroke(g, needle, main ? glass : paper, main ? 3.4f : 2.8f);
        Path stripe;
        stripe.startNewSubPath(cx + dx * knob * .75f, cy + dy * knob * .75f);
        stripe.lineTo(cx + dx * knob * .96f, cy + dy * knob * .96f);
        stroke(g, stripe, paper, 3);
        if (active)
            arc(lo, hi, outer + 1.5f, tint, .9f);
    }
};
} // namespace panel
