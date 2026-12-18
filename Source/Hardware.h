#pragma once
#include "Panel.h"

// Original panel artwork. The faceplate, valves and scales are rendered into
// one shared high-resolution texture. Only the hands and LEDs animate.
namespace panel::hardware {
using Box = Rectangle<float>;
constexpr int top = 72, height = 224;
constexpr int centres[]{395, 633};
constexpr float centreY = 183, pivot = 44, travel = .815f;

inline void fill(Graphics &g, Box box, uint32 colour, float round = 0) {
    g.setColour(Colour(colour));
    g.fillRoundedRectangle(box, round);
}
inline void metal(Graphics &g, Box b, uint32 topColour, uint32 bottom, float r = 0) {
    g.setGradientFill(ColourGradient(Colour(topColour), 0, b.getY(), Colour(bottom), 0, b.getBottom(), false));
    g.fillRoundedRectangle(b, r);
}
inline void disc(Graphics &g, float x, float y, float r, ColourGradient grad) {
    g.setGradientFill(grad);
    g.fillEllipse(x - r, y - r, 2 * r, 2 * r);
}
inline void circle(Graphics &g, float x, float y, float r, uint32 a, uint32 b) {
    disc(g, x, y, r, {Colour(a), x - r * .27f, y - r, Colour(b), x + .27f * r, y + r, false});
}
inline void halo(Graphics &g, float x, float y, float r, uint32 c) {
    disc(g, x, y, r, {Colour(c), x, y, Colour(c).withAlpha(0.f), x, y + r, true});
}
inline void screw(Graphics &g, float x, float y, float r, float angle) {
    circle(g, x, y, r + 1, 0xff070809, 0xff77746b);
    circle(g, x, y, r, 0xff090909, 0xff202020);
    circle(g, x, y, r * .82f, 0xffa5a197, 0xff131212);
    circle(g, x, y, r * .67f, 0xff383735, 0xff595753);
    const auto d = Point<float>(std::cos(angle), std::sin(angle)) * (r * .62f);
    const auto stem = juce::Line<float>(Point<float>(x, y) - d, Point<float>(x, y) + d);
    g.setColour(Colour(0x75fff7df));
    g.drawLine({stem.getStart().translated(0, .6f), stem.getEnd().translated(0, .6f)}, r * .32f);
    g.setColour(Colour(0xff080808));
    g.drawLine(stem, r * .28f);
}
inline void arc(Graphics &g, float radius, float a, float b, uint32 c, float w) {
    Path p;
    p.addCentredArc(0, pivot, radius, radius, 0, a, b, true);
    stroke(g, p, Colour(c), w);
}
inline float deflection(float amplitude) {
    return travel * (2 * jlimit(0.f, 1.f, amplitude / 1.41253754f) - 1);
}
inline Point<float> ray(float angle, float radius) {
    return {radius * std::sin(angle), pivot - radius * std::cos(angle)};
}
inline void gauge(Graphics &g, int index) {
    Graphics::ScopedSaveState save(g);
    g.addTransform(AffineTransform::translation(float(centres[index]), centreY));
    constexpr uint32 brown = 0xff3d1c0c, red = 0xffb4290b;
    halo(g, 1, 4, 111, 0xfb050303);
    circle(g, 0, 1, 102, 0xff141412, 0xff6a6860);
    circle(g, 0, 0, 101, 0xff090908, 0xff171818);
    circle(g, 0, 0, 99, 0xff9f9b8e, 0xff141311);
    circle(g, 0, 0, 97.7f, 0xff383733, 0xff090908);
    circle(g, 0, 0, 93, 0xff030303, 0xff665948);
    circle(g, 0, 0, 91.8f, 0xff070403, 0xff442a11);
    ColourGradient lamp(Colour(0xffffe5a1), 0, 6, Colour(0xff7c3509), 0, -89, true);
    lamp.addColour(.52, Colour(0xffffbd48));
    lamp.addColour(.83, Colour(0xffeb8916));
    lamp.addColour(.92, Colour(0xffbe5d0d));
    disc(g, 0, 0, 89.5f, lamp);
    halo(g, 0, 34, 54, 0xcbffed98);
    halo(g, -57, 12, 36, 0x6fff9f18);
    halo(g, 57, 12, 36, 0x6fff9f18);
    const auto zero = deflection(1);
    arc(g, 92, -travel, zero, brown, 1.7f);
    arc(g, 93, zero, travel, red, 4.5f);
    arc(g, 78, -travel, zero, brown, .78f);
    for (int percent = 0; percent <= 100; percent += 5) {
        const auto angle = deflection(percent * .01f);
        g.setColour(Colour(brown));
        g.drawLine({ray(angle, 78), ray(angle, percent % 20 == 0 ? 85.f : 81.f)}, .85f);
        if (percent % 20 == 0) {
            const auto v = ray(angle, 71);
            text(g, String(percent), {roundToInt(v.x) - 11, roundToInt(v.y) - 6, 22, 12}, 10.2f,
                 Colour(brown), true);
        }
    }
    for (int d = -20; d <= 3; ++d) {
        const bool major = d == -20 || d == -10 || d == -7 || d == -5 || d >= -3;
        if (!major && (d < -10 && d != -15))
            continue;
        const auto angle = deflection(bf::gain(float(d)));
        const auto c = Colour(d >= 0 ? red : brown);
        g.setColour(c);
        g.drawLine({ray(angle, 91), ray(angle, major ? 100.f : 96.f)}, major ? 1.45f : .85f);
        if (major) {
            Graphics::ScopedSaveState label(g);
            g.addTransform(AffineTransform::rotation(angle, 0, pivot));
            text(g, String(std::abs(d)), {-13, -73, 26, 19}, 15.f, c, true);
        }
    }
    text(g, "-", {-64, -21, 16, 19}, 23, Colour(brown), true);
    text(g, "+", {48, -21, 16, 19}, 21, Colour(red), true);
    g.setFont(Font(FontOptions("Georgia", 24, Font::bold)));
    g.setColour(Colour(brown));
    g.drawText("VU", -42, -14, 84, 29, Justification::centred);
    text(g, index == 0 ? "I N P U T" : "O U T P U T", {-61, 10, 122, 16}, 12.5f, Colour(brown), true);
    // Lamp, brass carriage and adjustment screws behind the glass.
    fill(g, {-38, 45, 76, 15}, 0xff462613, 3);
    metal(g, {-33, 41, 66, 15}, 0xfff0a540, 0xff61340f, 3);
    for (int s : {-1, 1}) {
        screw(g, s * 25.f, 48, 5, s * .55f);
        halo(g, s * 13.f, 40, 22, 0xdfff9100);
        halo(g, s * 13.f, 40, 10, 0xfffff590);
    }
    circle(g, 0, 44, 15, 0xffaf5010, 0xff3a1709);
    circle(g, 0, 44, 12.5f, 0xffffd477, 0xff774011);
    circle(g, 0, 44, 10, 0xff361b10, 0xff140e0b);
    Path mask;
    mask.addEllipse(-89.5f, -89.5f, 179, 179);
    g.reduceClipRegion(mask);
    metal(g, {-90, 55, 180, 36}, 0xff40403b, 0xff0a0909);
    line(g, Colour(0xffbe9b63), -90, 55, 180, 1.5f);
    line(g, Colour(0xff131412), -90, 57, 180, 2);
    screw(g, 0, 71, 8, .45f + index);
    Path glassLight;
    glassLight.startNewSubPath(-90, -90);
    glassLight.lineTo(90, -90);
    glassLight.lineTo(90, -43);
    glassLight.quadraticTo(20, -12, -90, -24);
    glassLight.closeSubPath();
    g.setGradientFill(ColourGradient(Colour(0x70fffcf0), -22, -90, Colour(0x0afffbee), 5, -17, false));
    g.fillPath(glassLight);
    g.setColour(Colour(0x76fff4ca));
    g.drawEllipse(-87, -87, 174, 174, .9f);
    Path reflection;
    reflection.addCentredArc(0, 0, 85, 85, 0, -1.47f, -.49f, true);
    stroke(g, reflection, Colour(0x48fff6da), 2.4f);
}
inline void hand(Graphics &g, int i, float reading) {
    Graphics::ScopedSaveState save(g);
    g.addTransform(AffineTransform::translation(float(centres[i]), centreY));
    const auto angle = deflection(reading);
    Path pointer;
    pointer.startNewSubPath(-1.5f, pivot + 4);
    pointer.lineTo(-.52f, pivot - 101);
    pointer.lineTo(.52f, pivot - 101);
    pointer.lineTo(1.5f, pivot + 4);
    pointer.closeSubPath();
    const auto turn = AffineTransform::rotation(angle, 0, pivot);
    g.setColour(Colour(0x56301304));
    g.fillPath(pointer, turn.translated(2, 2.5f));
    g.setColour(Colour(0xff190e09));
    g.fillPath(pointer, turn);
    circle(g, 0, pivot, 7.5f, 0xff6e3a23, 0xff160d07);
    circle(g, 0, pivot, 4, 0xffd69c51, 0xff4d2211);
    circle(g, 0, pivot, 2.3f, 0xff241810, 0xff633210);
}

// A glass envelope, getter flash, anode plates, heaters and ceramic socket.
inline void valve(Graphics &g, float x, int n) {
    Graphics::ScopedSaveState save(g);
    g.addTransform(AffineTransform::translation(x, 118));
    halo(g, 0, 100, 54, 0x85e44a00);
    for (int i = -2; i <= 2; ++i)
        metal(g, {i * 8.f - 1.3f, 107, 2.6f, 22}, 0xff452619, 0xfff9c265);
    metal(g, {-27, 119, 54, 10}, 0xffe6aa69, 0xff452015, 3);
    metal(g, {-30, 124, 60, 8}, 0xff9a7350, 0xff171619, 2);
    metal(g, {-28, 129, 56, 4}, 0xffc7ad93, 0xff292322, 1);
    Path envelope;
    envelope.startNewSubPath(-24, 108);
    envelope.lineTo(-24, 24);
    envelope.quadraticTo(-24, 6, -6, 4);
    envelope.quadraticTo(-2, 3, -1, -6);
    envelope.lineTo(1, -6);
    envelope.quadraticTo(2, 3, 6, 4);
    envelope.quadraticTo(24, 6, 24, 24);
    envelope.lineTo(24, 108);
    envelope.quadraticTo(24, 118, 16, 118);
    envelope.lineTo(-16, 118);
    envelope.quadraticTo(-24, 118, -24, 108);
    envelope.closeSubPath();
    g.setColour(Colour(0x9ba7967e));
    g.strokePath(envelope, PathStrokeType(2.f));
    g.reduceClipRegion(envelope);
    metal(g, {-25, -8, 50, 128}, 0xff3d3f41, 0xff361b11);
    for (int i : {-15, -9, 0, 9, 15}) {
        line(g, Colour(0xff100c09), float(i), 22, 3, 92);
        line(g, Colour(0xffd69a58), float(i), 27, 1, 83);
    }
    for (float y : {27.f, 91.f}) {
        metal(g, {-21, y, 42, 5}, 0xffdd9b54, 0xff27180e);
        halo(g, 0, y + 3, 29, 0xffff6a04);
        halo(g, 0, y + 3, 13, 0xffffa018);
        for (int side : {-1, 1}) {
            halo(g, 6.f * side, y + 4, 9, 0xffffa90f);
            line(g, Colour(0xfffffaac), side * 6.f, y, 2.4f, 8);
        }
    }
    for (int side : {-1, 1}) {
        float a = side > 0 ? 1.f : -18.f;
        metal(g, {a, 38, 17, 48}, 0xff413629, 0xff110e0d, 2);
        line(g, Colour(0xff725037), a + 1, 40, 1, 44);
        line(g, Colour(0xff0a0909), a + 12, 39, 3, 46);
        for (int j = 0; j < 5; ++j) {
            line(g, Colour(0xff59412f), a + 4, 44.f + 9 * j, 6, 3);
            line(g, Colour(0xff0e0907), a + 4, 44.f + 9 * j, 6, 2);
        }
    }
    for (int j = 0; j < 15; ++j)
        line(g, Colour(0xffe68439), -2, 39.f + j * 3, 4, 1);
    halo(g, 0, 90, 23, 0xcaff5d04);
    halo(g, 0, 95, 10, 0xffffdb58);
    fill(g, {-4, 92, 8, 4}, 0xfffffaba, 1);
    metal(g, {-25, 101, 50, 6}, 0x9cff9234, 0xbb190f0c);
    metal(g, {-25, 109, 50, 6}, 0x6fffdb91, 0x99392a1f);
    ColourGradient glass(Colour(0x11ffffee), -24, 0, Colour(0xccfff5d9), 24, 0, false);
    for (auto [at, c] : std::initializer_list<std::pair<double, uint32>>{
           {.035, 0x77000000}, {.08, 0xa9d1c5b7}, {.12, 0x25401606}, {.18, 0x73ffe1b9},
           {.23, 0x00ffffff}, {.61, 0x00ffffff}, {.76, 0x16ffeec9}, {.79, 0x37ffeec9},
           {.85, 0x00ffffff}, {.93, 0x9f151411}, {.965, 0x8cfff9db}}) glass.addColour(at, Colour(c));
    g.setGradientFill(glass);
    g.fillPath(envelope);
    metal(g, {-25, -5, 50, 32}, 0xff716d69, 0x770f0b09);
    g.setColour(Colour(0xff110f0d));
    g.fillEllipse(-20, 6, 40, 17);
    g.setColour(Colour(0x97fff7de));
    g.fillEllipse(-16, 8, 12, 4);
    g.fillEllipse(12, 10, 5, 3);
    fill(g, {-18.f + n, 17, 1.8f, 58}, 0xaafff7e1, 1);
    fill(g, {17, 18, 1, 87}, 0x86fff9ee, .5f);
    fill(g, {-19.f + n, 81, 1.4f, 20}, 0x9afff7de, .7f);
}
inline void window(Graphics &g) {
    metal(g, {39, 99, 225, 164}, 0xff090909, 0xff99958b, 9);
    fill(g, {40, 100, 223, 162}, 0xff090909, 8);
    fill(g, {44, 104, 215, 154}, 0xff16201b, 5);
    // Small sections of the circuit board showing between the sockets.
    for (int i = 0; i < 13; ++i) {
        const float x = 56 + i * 16.f;
        line(g, Colour(0xff364536), x, 111, 1.4f, 134);
        line(g, Colour(0xff34442f), x, 139.f + i * 6, 10, 1.4f);
        circle(g, x, 139.f + i * 6, 2, 0xffac9068, 0xff4c4433);
    }
    for (float x : {53.f, 118.f, 185.f, 250.f}) {
        for (float y : {154.f, 191.f}) {
            metal(g, {x-4, y, 8, 21}, 0xff25383b, 0xff172832, 3);
            for (float k : {3.f, 6.f, 11.f, 17.f})
                line(g, Colour(k == 11 ? 0xff927140 : 0xff0d0f0d), x-4, y+k, 8, 1.7f);
        }
    }
    metal(g, {44, 104, 215, 153}, 0xcc040509, 0x33211a0e, 6);
    for (int i = 0; i < 3; ++i)
        valve(g, 85.f + 66 * i, i);
    metal(g, {44, 104, 215, 29}, 0xef050403, 0x00050403, 5);
    metal(g, {44, 239, 215, 19}, 0x00050403, 0xed050403, 4);
    for (int i = 0; i < 17; ++i) {
        const auto x = 51.f + 12 * i;
        fill(g, {x, 88, 9, 3}, 0xff0c0b09, 1.5f);
    }
}
inline Image makeRack() {
    Image art(Image::RGB, 2064, 2 * height, true);
    const auto transform = AffineTransform::translation(0, -top).scaled(2);
    // Direct2D requires exclusive access for each drawing or pixel operation.
    {
        Graphics g(art);
        g.addTransform(transform);
        metal(g, {0, top, 1032, height}, 0xff424342, 0xff232423);
        line(g, Colour(0xff6a6860), 0, top, 1032);
        line(g, Colour(0xff121211), 0, top + height - 2, 1032, 2);
    }
    // Powder-coat grain is deterministic and independent of audio.
    {
        Image::BitmapData map(art, Image::BitmapData::readWrite);
        Random rng(314159);
        for (int y = 2; y < map.height - 4; ++y) {
            int grain = rng.nextInt(5) - 2;
            auto *p = map.getLinePointer(y);
            for (int x = 0; x < map.width; ++x, p += map.pixelStride) {
                int intensity = rng.nextInt(16) - 8 + grain;
                for (int k = 0; k < 3; ++k)
                    p[k] = uint8(intensity + p[k]);
            }
        }
    }
    {
        Graphics g(art);
        g.addTransform(transform);
        for (int i : {0, 1}) {
            gauge(g, i);
            screw(g, i ? 1013.f : 19.f, 91, 6.7f, i ? 1.12f : -.6f);
            screw(g, i ? 1013.f : 19.f, 276, 6.7f, i ? -.87f : .45f);
        }
        window(g);
    }
    return art;
}
inline Image makeSteel() {
    Image sheet(Image::RGB, 1032, 346, true);
    Image::BitmapData map(sheet, Image::BitmapData::writeOnly);
    Random rng(17);
    for (int y = 0; y < sheet.getHeight(); ++y) {
        const auto shade = 51 - y / 22 + rng.nextInt(5);
        float streak = 0;
        for (int x = 0; x < sheet.getWidth(); ++x) {
            streak = .91f * streak + rng.nextFloat() * 1.8f - .9f;
            const auto v = uint8(shade + roundToInt(streak) + rng.nextInt(7) - 3);
            map.setPixelColour(x, y, Colour(v, v, uint8(v - 1)));
        }
    }
    return sheet;
}
struct Rack {
    const Image image = makeRack(), steel = makeSteel();
};
} // namespace panel::hardware
