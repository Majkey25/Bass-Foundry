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
            const float light = -.8f * std::sin(theta) - .6f * std::cos(theta);
            const float brushed = 2.2f * std::cos(r * 233) + 1.2f * std::cos(r * 126);
            const float reflection = std::cos(theta * 2 + .65f) * .60f + std::sin(theta * 4 + .9f) * .25f +
                                     .15f * std::cos(theta * 6 - .6f);
            float value;
            if (r > .975f)
                value = 18 + 12 * light;
            else if (r > .879f)
                value = 39 + 18 * light + 16 * std::sin(64 * theta);
            else if (r > .855f)
                value = 12;
            else if (r > .797f)
                value = (alloy ? 146 : 78) + (alloy ? 95 : 52) * light;
            else if (r > .775f)
                value = (alloy ? 202 : 45) - light * 36;
            else if (alloy)
                value = 183 + 48 * reflection - 20 * v + brushed;
            else
                value = 56 - 21 * v + 6 * reflection + brushed * .58f;
            const float c = jlimit(0.f, 1.f, value / 255);
            const bool silver = alloy && r < .855f;
            pixels.setPixelColour(x, y,
                                  Colour::fromFloatRGBA(c, silver ? c * .99f : c * 1.04f,
                                                        silver ? c * .95f : c * 1.09f,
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
            return Colour(dirty ? 0xffb34517 : 0xff245bcc);
        return dirty ? flame : Colour(0xff58e3dd);
    }
    void setLook(Look current, bool dirty) {
        look = current;
        tint = channelColour(dirty);
        setColour(Label::textColourId, primary());
        setColour(Slider::textBoxTextColourId, primary());
        setColour(TextEditor::focusedOutlineColourId, simple() ? Colour(0xff83aaff) : tint);
    }
    String bankTitle;
    int bankSide = -1, bankIndex = -1;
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
        return face(knob && knob->getSliderStyle() == Slider::LinearVertical ? 26.f : 17.f, true);
    }
    Font getPopupMenuFont() override { return face(17); }
    void drawButtonBackground(Graphics &g, Button &b, const Colour &, bool over, bool down) override {
        const auto id = b.getComponentID();
        const auto r = b.getLocalBounds().toFloat().reduced(.6f);
        const bool on = b.getToggleState();
        const bool focus = b.hasKeyboardFocus(false);
        if (id == "look") {
            g.setColour(on ? tint : over ? subtle().withAlpha(.15f) : Colours::transparentBlack);
            g.fillRoundedRectangle(r, 4);
            if (focus) {
                g.setColour(primary());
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
            g.setColour(on ? tint : Colour(over || down ? 0xffe6ebf0 : 0xffffffff));
            g.fillRoundedRectangle(r, 6);
            g.setColour(focus || over ? primary() : on ? tint : Colour(0xffcbd1d9));
            g.drawRoundedRectangle(r, 6, 1);
            return;
        }
        if (analog()) {
            const bool inset = id == "patch" || id == "src";
            g.setColour(Colour(0xff090909));
            g.fillRoundedRectangle(r, 5);
            if (!inset) {
                const auto a = lit ? tint.brighter(.22f) : Colour(on ? 0xff292722 : 0xff5b5954);
                const auto btm = lit ? tint.darker(.24f) : Colour(on ? 0xff151515 : 0xff2b2a28);
                g.setGradientFill(ColourGradient(down ? btm : a, 0, 1, down ? a : btm, 0, r.getBottom(), false));
                g.fillRoundedRectangle(r.reduced(1.4f, 2), 3);
                line(g, Colour(on ? 0x33928a7f : 0x538e8b81), 4, 3, r.getWidth() - 7);
            }
            g.setColour(focus ? paper : over ? tint : on ? tint.withAlpha(.6f) : Colour(0xff56544d));
            g.drawRoundedRectangle(r, 5, 1);
            return;
        }
        Colour fill = lit             ? tint
                      : id == "patch" ? glass
                      : on            ? ink.interpolatedWith(tint, .11f)
                                      : Colour(0xff232d38);
        g.setColour(down ? fill.darker(.16f) : over ? fill.brighter(.11f) : fill);
        g.fillRoundedRectangle(r, 5);
        g.setColour(focus ? paper : on ? tint.withAlpha(.8f) : over ? muted : edge);
        g.drawRoundedRectangle(r, 5, 1);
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
        } else if (id == "look") {
            text(g, name, r, 16, on ? foreground : primary(), true);
        } else if (id == "patch" || id == "src" || id == "modelMenu") {
            const auto body = r.withTrimmedLeft(14).withTrimmedRight(30);
            if (id == "patch") {
                text(g, bankTitle, body.withY(3).withHeight(17), 14, tint, true, Justification::centredLeft);
                text(g, name, body.withY(18).withHeight(26), 20, primary(), true, Justification::centredLeft);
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
            const auto c = on ? (simple() ? Colours::white : tint) : primary();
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
        g.setColour(Colour(0xffdce0e5));
        g.fillRoundedRectangle(cx - 3, float(y), 6, float(h), 3);
        g.setColour(tint);
        g.fillRoundedRectangle(cx - 3, std::min(pos, base), 6, std::abs(pos - base), 3);
        if (base < y + h)
            line(g, subtle(), cx - 10, base, 20, 1);
        g.setColour(slider.isMouseOverOrDragging() || slider.hasKeyboardFocus(true) ? tint : primary());
        g.fillRoundedRectangle(cx - 21, pos - 10, 42, 20, 5);
        line(g, Colours::white, cx - 13, pos - 1, 26, 2);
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
            const float size = main ? 4.5f : 3.3f;
            if (!simple()) {
                g.setGradientFill(ColourGradient(Colour(0xff333c46), cx, cy - rim,
                                                 Colour(0xff10151c), cx, cy + rim, false));
                g.fillEllipse(cx - radius, cy - radius, 2 * radius, 2 * radius);
                g.setColour(Colour(0xff404954));
                g.drawEllipse(cx - radius, cy - radius, 2 * radius, 2 * radius, 1);
            }
            arc(lo, hi, rim, Colour(simple() ? 0xffd9dfe5 : 0xff39434c), size);
            if (std::abs(zero - angle) > .001f)
                arc(std::min(zero, angle), std::max(zero, angle), rim, tint, size);
            const float dx = std::sin(angle), dy = -std::cos(angle);
            g.setColour(primary());
            g.drawLine(cx + radius * .4f * dx, cy + radius * .4f * dy,
                       cx + radius * .9f * dx, cy + radius * .9f * dy, main ? 3.5f : 2.7f);
            if (active)
                arc(lo, hi, outer - 1, tint, 1);
            return;
        }
        const int steps = main ? 32 : 16;
        for (int i = 0; i <= steps; ++i) {
            const float a = lo + (hi - lo) * i / steps, dx = std::sin(a), dy = -std::cos(a);
            const float l = i % 4 == 0 ? (main ? 4.5f : 3.f) : 1.6f;
            g.setColour(i % 4 == 0 ? muted : Colour(0xff686e73));
            g.drawLine(cx + outer * dx, cy + outer * dy, cx + (outer - l) * dx, cy + (outer - l) * dy,
                       i % 4 == 0 ? 1.35f : 1.f);
        }
        g.setColour(Colours::black.withAlpha(.25f));
        g.fillEllipse(cx - radius - 2, cy - radius + 3, 2 * radius + 4, 2 * radius + 4);
        g.setColour(Colours::black.withAlpha(.62f));
        g.fillEllipse(cx - radius - 1, cy - radius + 3, 2 * radius + 2, 2 * radius + 1);
        arc(lo, hi, rim, Colour(0xff090b0c), main ? 4.5f : 3.6f);
        arc(lo, hi, rim, Colour(0xff454a4e), main ? 2.8f : 2.f);
        if (std::abs(zero - angle) > .001f)
            arc(std::min(zero, angle), std::max(zero, angle), rim, active ? paper : tint, main ? 3.5f : 2.6f);
        g.setImageResamplingQuality(Graphics::highResamplingQuality);
        g.drawImage(main ? alloy : carbon,
                    Rectangle<float>(cx - radius, cy - radius, 2 * radius, 2 * radius));
        const float dx = std::sin(angle), dy = -std::cos(angle);
        Path needle;
        needle.startNewSubPath(cx + dx * radius * .37f, cy + dy * radius * .37f);
        needle.lineTo(cx + dx * radius * .86f, cy + dy * radius * .86f);
        stroke(g, needle, main ? glass : paper, main ? 3.5f : 2.5f);
        if (active)
            arc(lo, hi, outer + 1.5f, tint, .9f);
    }
};
} // namespace panel
