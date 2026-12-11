#include "game/hud.h"

#include <algorithm>
#include <cmath>
#include <cstdio>

#include "game/ease.h"

namespace rrv {
namespace {
// Where each course's map has the middle of the disc's axes, and 1/16 m to one of its dots.
struct MapPlace { int x, y; float scale; };
const MapPlace kMap[] = {{81, 48, 210}, {71, 48, 250.2f}, {95, 0, 170}, {78, 50, 240}, {89, 1, 182.4f}, {71, 49, 280.1f}, {-50, 111, 200}};

constexpr uint32_t kShadow = 0x10101060, kDim = 0x0000004c, kEdge = 0xf0000080, kRule = 0x70707080, kPale = 0xf0eeee00;
enum Colour { kGhost = 220, kMarker = 226, kAmber = 232, kBlue = 233, kRed = 234, kWhite = 235, kGreen = 236, kYellow = 237 };

uint32_t faded(uint32_t colour, float alpha) { return (colour & 0xffffff00) | uint32_t(clampf(alpha, 0, 255)); }

// How the original fades one of its colours (F_2582e0): the alpha loses what the fade, out
// of 127, falls short by.
uint32_t lowered(uint32_t colour, float fade) {
    const int by = int(127.f - fade), a = int(colour & 255);
    return by <= 0 ? colour : faded(colour, float(a < by ? 0 : a - by));
}
}  // namespace

bool Hud::loadCourse(Disc& disc, int course) {
    Page art;
    if (!readCourse(disc, course, art)) return false;
    useCourse(course, art);
    return true;
}

bool Hud::readCourse(Disc& disc, int course, Page& art) {
    course_ = -1;
    return art_.loadCourse(disc, course, art);
}

void Hud::useCourse(int course, const Page& art) {
    r_.setHudPage(Renderer::kArt, art);
    const HudArt::Spot& w = HudArt::spots[HudArt::kWhite];
    r_.setHudWhite(float(w.u + 2) / HudArt::kW, float(w.v + 2) / HudArt::kH);
    course_ = course;
}

bool Hud::loadMeter(Disc& disc, int type) {
    Page meter, bar;
    if (!readMeter(disc, type, meter, bar)) return false;
    useMeter(type, meter, bar);
    return true;
}

bool Hud::readMeter(Disc& disc, int type, Page& meter, Page& bar) { return art_.loadMeter(disc, type, meter, bar); }

void Hud::useMeter(int type, const Page& meter, const Page& bar) {
    r_.setHudPage(Renderer::kMeter, meter);
    r_.setHudPage(Renderer::kBar, bar);
    type_ = type;
}

// ---- Drawing on the original's 640 by 448 screen, which filled a 4:3 one ----

void Hud::side(Side s) {
    scaleY_ = float(r_.height()) / 448;
    scaleX_ = float(r_.height()) * (4 / 3.f) / 640;
    const float spare = float(r_.width()) - 640 * scaleX_;
    x_ = s == Left ? 0 : s == Right ? spare : spare / 2;
}

void Hud::quad(Renderer::HudPage page, float x, float y, float w, float h, float u, float v, float uw, float vh, uint32_t colour) {
    const float pw = page == Renderer::kArt ? HudArt::kW : page == Renderer::kMeter ? HudArt::kMeterW : 256, ph = page == Renderer::kArt ? HudArt::kH : page == Renderer::kMeter ? HudArt::kMeterH : 512;
    const float x0 = x_ + x * scaleX_, y0 = y * scaleY_, x1 = x0 + w * scaleX_, y1 = y0 + h * scaleY_;
    // The clamp bounds stay ordered (lo..hi) even when uw or vh is negative, so a sprite can
    // be mirrored by passing a negative width without the shader's clamp going astray.
    const float ulo = std::min(u, u + uw) + 0.5f, uhi = std::max(u, u + uw) - 0.5f, vlo = std::min(v, v + vh) + 0.5f, vhi = std::max(v, v + vh) - 0.5f;
    auto corner = [&](bool right, bool low) {
        return Renderer::HudCorner{right ? x1 : x0, low ? y1 : y0, (right ? u + uw : u) / pw, (low ? v + vh : v) / ph, colour,
                                   {ulo / pw, vlo / ph, uhi / pw, vhi / ph}};
    };
    const Renderer::HudCorner a = corner(false, false), b = corner(true, false), c = corner(false, true), d = corner(true, true);
    const Renderer::HudCorner all[6] = {a, b, c, c, b, d};
    if (page == Renderer::kBar) r_.hudBar(all, barMost_);
    else r_.hudTriangles(page, all, 6);
}

void Hud::sprite(int id, float dx, float dy, int i, int j, uint32_t colour) {
    const HudArt::Sprite s = art_.sprite(id);
    const bool map = id == 237;
    const float u = float(map ? HudArt::spots[HudArt::kMap].u : s.u + i * s.w), v = float(map ? HudArt::spots[HudArt::kMap].v : s.v + j * s.h);
    quad(Renderer::kArt, float(s.x) + 1 + dx, float(s.y) + 1 + dy, float(s.w), float(s.h), u, v, float(s.w), float(s.h), colour);
}

void Hud::meterSprite(int which, float dx, float dy, int i, int j, uint32_t colour) {
    const HudArt::Sprite s = art_.sprite(type_ * 8 + which);
    quad(Renderer::kMeter, float(s.x) + 1 + dx, float(s.y) + 1 + dy, float(s.w), float(s.h), float(s.u + i * s.w), float(s.v + j * s.h + (night_ ? HudArt::kMeterW : 0)), float(s.w), float(s.h), colour);
}

void Hud::spot(int which, float x, float y, float w, float h, uint32_t colour) {
    const HudArt::Spot& s = HudArt::spots[which];
    quad(Renderer::kArt, x, y, w, h, float(s.u), float(s.v), float(s.w), float(s.h), colour);
}

// Without a texture the original's colours are whole at 0xff; only alpha stays at 0x80.
void Hud::fan(const Vec3* at, const uint32_t* colours, int count) {
    Vec3 p[8];
    uint32_t c[8];
    for (int i = 0; i < count; ++i) {
        p[i] = {x_ + at[i].x * scaleX_, at[i].y * scaleY_, 0};
        c[i] = ((colours[i] >> 1) & 0x7f7f7f00) + (colours[i] & 0x01010100) + (colours[i] & 0xff);
    }
    r_.hudFan(p, c, count);
}
void Hud::fan(const Vec3* at, uint32_t colour, int count) {
    uint32_t c[8];
    std::fill(c, c + count, colour);
    fan(at, c, count);
}
void Hud::box(float x, float y, float w, float h, uint32_t colour) {
    const Vec3 at[4] = {{x, y, 0}, {x + w, y, 0}, {x + w, y + h, 0}, {x, y + h, 0}};
    fan(at, colour, 4);
}
// The original's lines are two of its rows high.
void Hud::line(float x0, float x1, float y, uint32_t from, uint32_t to) {
    const Vec3 at[4] = {{x0, y, 0}, {x1, y, 0}, {x1, y + 2, 0}, {x0, y + 2, 0}};
    const uint32_t c[4] = {from, to, to, from};
    fan(at, c, 4);
}

float Hud::text(int font, float x, float y, const std::string& s, uint32_t colour, bool draw) {
    const HudArt::Font& f = art_.fonts[font - 14];
    const float from = x;
    bool even = false;  // \a: letters all equally wide
    for (char ch : s) {
        if (ch == '\a') { even = !even; continue; }
        const int g = uint8_t(ch) - 32;
        if (g < 0 || g > 95) continue;
        const float own = f.advance[g], step = even ? float(f.w - 4) : own;
        if (draw && g) quad(Renderer::kArt, x + (even ? (float(f.w) - own) / 2 : 0), y, float(f.w), float(f.h), float(f.u + g % f.columns * f.w), float(f.v + g / f.columns * f.h), float(f.w), float(f.h), colour);
        x += step;
    }
    return x - from;
}

// Turned about `pivotY` above the baseline, then placed.
void Hud::shape(const HudArt::Shape& s, float x, float y, float sx, float sy, float angle, float pivotY, uint32_t colour, int shift) {
    const float c = std::cos(angle), n = std::sin(angle);
    for (const HudArt::Triangle& t : s) {
        Vec3 p[3];
        for (int i = 0; i < 3; ++i) {
            const float px = t.p[i].x, py = t.p[i].y - pivotY;
            p[i] = {x + (px * c - py * n) * sx, y + (px * n + py * c) * sy, 0};
        }
        fan(p, shift >= 0 ? art_.colour(t.colour + shift) : colour, 3);
    }
}

void Hud::title(const std::string& s, float y, float scale, uint32_t colour) {
    side(Centre);
    float x = 320;
    for (char c : s) x -= (art_.letterWidth(c) + 90) * scale / 2;
    for (char c : s) {
        const float half = (art_.letterWidth(c) + 90) * scale / 2;
        if (c > 32) shape(art_.letter(c), x + half, y, scale, scale * 0.92f, 0, 0, colour);
        x += half * 2;
    }
}

// ---- Rev counter ----

void Hud::meter(const Meter& m) {
    if (!ready()) return;
    side(Right);
    night_ = m.lit;
    const int kmh = std::min(std::max(m.kmh, 0), 999), digits[3] = {kmh / 100, kmh / 10 % 10, kmh % 10};
    const float wide = float(art_.sprite(type_ * 8 + 6).w);
    const bool own = type_ == 19, all = type_ <= 2 || type_ == 20;
    auto dial = [&] { meterSprite(1, 0, 0, 0, 0); };
    auto speed = [&] {
        for (int i = 0; i < 3; ++i) {
            if (!all && ((i == 0 && kmh < 100) || (i == 1 && kmh < 10))) continue;
            meterSprite(6, own ? float(i * 13) : float(i) * wide, 0, digits[i] % 5, digits[i] / 5);
        }
    };
    meterSprite(0, 0, 0, 0, 0, 0x8080804c);
    if (!own) dial();
    meterSprite(7, 0, 0, 0, 0);
    speed();
    if (type_ == 20) meterSprite(5, 0, float(-(m.gear + 1) * 13), m.gear + 1, 0);
    else meterSprite(5, 0, 0, m.gear, 0);
    meterSprite(m.manual ? 4 : 3, 0, 0, 0, 0);
    if (own) {
        int rpm = std::min(std::max(int(m.rpm), 0), 99999);
        for (int s : {0, 12, 24, 36, 47}) {
            meterSprite(6, float(34 - s), -46, rpm % 10 % 5, rpm % 10 / 5);
            rpm /= 10;
            if (!rpm) break;
        }
    }
    meterSprite(2, 0, 0, 0, 0);

    const float rpm = m.rpm;
    if (art_.bar) {
        switch (type_) {  // the original's F_252288
            case 6: case 7: barMost_ = rpm < 1000 ? rpm / 152 + 31 : rpm < 7000 ? (rpm - 1000) / 83 + 37 : (rpm - 7000) / 105 + 109; break;
            case 8: barMost_ = rpm < 3000 ? rpm / 162 + 31 : rpm < 8000 ? (rpm - 3000) / 84 + 50 : (rpm - 8000) / 104 + 109; break;
            case 9: case 10: barMost_ = rpm < 7000 ? rpm / 125 + 27 : (rpm - 7000) / 86 + 84; break;
            case 11: barMost_ = rpm < 8000 ? rpm / 125 + 19 : (rpm - 8000) / 86 + 84; break;
            case 22: barMost_ = rpm < 6750 ? rpm / 62 : (rpm - 6750) / 49 + 111; break;
            case 23: barMost_ = rpm < 8000 ? rpm / 116 : (rpm - 8000) / 129 + 68; break;
            case 24: case 26: barMost_ = rpm < 7000 ? rpm / 103 : (rpm - 7000) / 129 + 68; break;
            case 25: barMost_ = rpm < 8500 ? rpm / 125 : (rpm - 8500) / 164 + 68; break;
            default: barMost_ = rpm < 10000 ? rpm / 94 : (rpm - 10000) / 88 + 106;
        }
        barMost_ = std::floor(std::min(barMost_, 255.f));
        const HudArt::Sprite s = art_.sprite(HudArt::barSprite(type_));
        quad(Renderer::kBar, float(s.x + 1), float(s.y + 1), float(s.w), float(s.h), 0, night_ ? 256 : 0, float(s.w), float(s.h), 0x80808080);
        if (own) dial();
    }
    if (!art_.needle.empty()) {
        const float over = art_.needleTo - art_.needleFrom;
        const float a = rpm > art_.needleTo ? over * art_.needleRate[1] + (rpm - art_.needleTo) * art_.needleRate[0] : (rpm - art_.needleFrom) * art_.needleRate[rpm >= art_.needleFrom ? 1 : 2];
        shape(art_.needle, art_.needleX, art_.needleY, art_.needleScale / 16, art_.needleScale / 16 * 0.92f, a, 0, 0, night_ ? 16 : 0);
    }
}

// ---- Laps, times and map ----

void Hud::time(float x, float y, const int* offsets, int ms, const int* prefix, uint32_t prefixColour, uint32_t colour) {
    int g[11] = {prefix[0], prefix[1], prefix[2], 12, 10, 12, 12, 11, 12, 12, 12};
    if (ms >= 0) {
        ms = std::min(ms, 599999);
        const int s = ms / 1000;
        g[3] = s / 60; g[5] = s % 60 / 10; g[6] = s % 10; g[8] = ms / 100 % 10; g[9] = ms / 10 % 10; g[10] = ms % 10;
    }
    for (int i = 0; i < 11; ++i)
        if (g[i] != 20) sprite(241, x + float(offsets[i]), y, g[i], 0, i < 3 ? prefixColour : colour);
}

void Hud::plate(float y) {
    const Vec3 at[5] = {{158, y, 0}, {170, y + 16, 0}, {170, y + 32, 0}, {0, y + 32, 0}, {0, y, 0}};
    fan(at, kDim, 5);
    line(0, 170, y + 15, 0xcc200a80, 0xcc200a80);
}

void Hud::times(const Times& t) {
    if (!ready()) return;
    const uint32_t white = art_.colour(kWhite), amber = art_.colour(kAmber), red = art_.colour(kRed);
    side(Right);
    const Vec3 bar[4] = {{466, 3, 0}, {640, 3, 0}, {640, 20, 0}, {458, 20, 0}};
    fan(bar, kDim, 4);
    // With rivals the place stands where the lap does, under the original's POSITION.
    const bool place = t.place > 0;
    sprite(place ? 242 : 243, 0, 0, 0, 0, red);
    const int lap = std::min(std::max(place ? t.place : t.lap, 1), 99), of = place ? std::min(t.cars, 99) : t.laps;
    for (int under = 1; under >= 0; --under) {
        const float d = under ? 6 : 0;
        const uint32_t c = under ? kShadow : white;
        if (place || t.laps <= 9) sprite(240, 555 + d, 58 + d, 10, 0, c);  // none for a run without end
        // Two digits as the original sets them (F_253ce8): the ones move right, and the tens
        // stand further left unless the ones are a narrow 1.
        if (lap > 9) {
            sprite(238, float(lap % 10 == 1 ? 450 : 440) + d, 24 + d, lap / 10 % 5, lap / 50, c);
            sprite(238, 491 + d, 24 + d, lap % 10 % 5, lap % 10 / 5, c);
        } else {
            sprite(238, 486 + d, 24 + d, lap % 5, lap / 5, c);
        }
        if (place && of > 9) {
            sprite(240, 567 + d, 58 + d, of / 10, 0, c);
            sprite(240, float(of % 10 == 1 ? 578 : 581) + d, 58 + d, of % 10, 0, c);
        } else if (place || t.laps <= 9) {
            sprite(240, 578 + d, 58 + d, of % 10, 0, c);
        }
    }
    auto shaded = [&](float x, float y, float w, float h, bool both) {
        box(x, y, 3, h, kEdge);
        const float x1 = both ? x + w - 3 : x + w;
        const Vec3 at[4] = {{x + 3, y, 0}, {x1, y, 0}, {x1, y + h, 0}, {x + 3, y + h, 0}};
        fan(at, kDim, 4);
        if (both) box(x1, y, 3, h, kEdge);
        line(x, x + w, y + h, kRule, kRule);
    };
    shaded(454, 78, 103, 14, true);
    sprite(244, 0, 0, 0, 0, amber);
    static const int kRow[11] = {-36, -20, -4, 10, 26, 31, 47, 62, 73, 89, 105}, kTotal[11] = {-32, -16, -6, 10, 26, 31, 47, 62, 73, 89, 105}, kNone[3] = {20, 20, 20};
    // The last three laps, numbered from the lap (not the place that stands for it above).
    const int first = std::max(0, std::min(std::max(t.lap, 1), t.laps) - 3);
    for (int i = 0; i < 3 && i < t.laps; ++i) {
        const int n = first + i + 1, prefix[3] = {n > 9 ? n / 10 : 20, n % 10, 13}, ms = t.lapTime[i];
        shaded(464, float(97 + 20 * i), 190, 16, false);
        time(506, float(100 + 20 * i), kRow, ms, prefix, amber, ms >= 0 && ms == t.record ? red : white);
    }
    side(Left);
    plate(96);
    sprite(246, 0, 0, 0, 0, amber);
    time(40, 114, kRow, t.record, kNone, white, white);
    plate(132);
    sprite(248, 0, 0, 0, 0, amber);
    time(40, 150, kTotal, t.total, kNone, white, white);
    // 99 Trial's time left, a third plate (F_253ce8 with its value at 0x28): the seconds in
    // the places of the seconds, the tens only when not nought.
    if (t.left >= 0) {
        plate(168);
        sprite(254, 120, 184, 0, 0, white);
        sprite(249, 0, 0, 0, 0, amber);
        const int s = t.left / 1000 % 100;
        if (s / 10) sprite(241, 40 + float(kRow[5]), 186, s / 10, 0, white);
        sprite(241, 40 + float(kRow[6]), 186, s % 10, 0, white);
    }
}

void Hud::map(const Place& p, const Place* other) {
    if (!ready()) return;
    side(Left);
    sprite(237, 8, 6, 0, 0, kShadow);
    sprite(237, 0, 0, 0, 0, art_.colour(kWhite));
    const MapPlace& m = kMap[course_];
    auto arrow = [&](const Place& q, uint32_t colour) {
        const float x = float(m.x) + std::trunc(q.at.x * 16 / m.scale), y = float(m.y) + std::trunc(-q.at.z * 16 / m.scale), c = std::cos(q.yaw), s = std::sin(q.yaw);
        Vec3 at[3];
        static const float kArrow[3][2] = {{-6, 5}, {6, 5}, {0, -8}};
        for (int i = 0; i < 3; ++i) at[i] = {x + kArrow[i][0] * c + kArrow[i][1] * s, y - kArrow[i][0] * s + kArrow[i][1] * c, 0};
        fan(at, colour, 3);
    };
    // The other car under the player's.
    if (other) arrow(*other, art_.colour(kAmber));
    arrow(p, art_.colour(kMarker));
}

// ---- The section display (the original's F_254c68) ----
// It counts 0 to 359. Until 120 its heading flares in; from 120 the panel stands under all
// else. What the original draws last lies at the bottom, so each part below draws in the
// reverse of the original's order.

void Hud::heading(int frame, const std::string& words, float ruleTo) {
    const float shown = inAndOut(frame - 40, 30, 50, 80, 127);
    const uint32_t rule = lowered(art_.colour(kRed), shown);
    line(50, ruleTo, 425, rule, rule);
    text(16, 54, 409, words, faded(0x6e6b6900, std::trunc(shown)));
    // Pac-Man shut, as a spot that flares up and settles.
    sprite(253, 24, 402, 3, 0, faded(0x40404000, std::trunc(inAndOut(frame, 30, 90, 120, 127) + inAndOut(frame, 20, 20, 40, 127))));
}

void Hud::panel(int frame) { spot(HudArt::kPanel, -1, 343, 384, 104, faded(0x60606000, std::trunc(inAndOut(frame - 120, 30, 210, 240, 64)))); }

// A sign, the minutes, ' the seconds " the thousandths. A blank stands first when the
// minutes are one digit, so there are always ten.
void Hud::gapDigits(int ms, bool leading, uint32_t colour) {
    ms = std::min(std::abs(ms), 5999999);
    const int s = ms / 1000, minutes = s / 60, sign = leading ? 13 : 12, kBlank = 14;
    const int glyph[10] = {minutes < 10 ? kBlank : sign, minutes < 10 ? sign : minutes / 10, minutes % 10, 10, s % 60 / 10, s % 10, 11, ms % 1000 / 100, ms % 100 / 10, ms % 10};
    int x[10], at = minutes < 10 ? 0 : -16;
    for (int i = 0; i < 10; ++i) {
        x[i] = at;
        at += art_.gapAdvance(glyph[i]);
    }
    for (int i = 9; i >= 0; --i) sprite(273, float(80 + x[i]), 366, glyph[i], 0, colour);
}

void Hud::section(int ms, const std::string& name, bool leading, int frame) {
    if (!ready() || frame < 0 || frame >= kSectorFrames) return;
    side(Left);
    const int f = frame;
    if (f < 120) heading(f, art_.words(HudArt::kSectionWords), 374);
    else panel(f);
    // Pac-Man's mouth: open, closing, shut, opening and back, a step every four frames; the
    // ghosts' skirts swap with it.
    int chomp = f / 4 % 6;
    if (chomp > 3) chomp = 6 - chomp;
    const int skirt = chomp % 2;
    const uint32_t white = art_.colour(kWhite), blue = art_.colour(kBlue), yellow = art_.colour(kYellow);
    float named;
    if (!leading) {
        // Behind: a frightened ghost comes out from under Pac-Man and runs left, a red arrow
        // from Pac-Man after it; then Pac-Man chases it off.
        const int ghost = f < 120 ? 0 : f < 207 ? (f - 120) * 5 / 2 : f < 237 ? 217 : f - 20;
        const int chase = f < 237 ? 0 : (f - 237) * 3;
        const int arrowAt = f < 237 ? ghost : 217, arrowW = f < 237 ? std::max(ghost - 37, 0) : 180;
        const HudArt::Sprite a = art_.sprite(258);
        if (arrowW > 0)
            quad(Renderer::kArt, float(a.x + 1 + 212 - arrowAt), float(a.y + 1 + 12), float(arrowW), float(a.h), float(a.u), float(a.v), float(arrowW), float(a.h),
                 lowered(art_.colour(kRed), inAndOut(f - 120, 30, 117, 132, 127)));
        const float seen = inAndOut(f - 150, 30, 180, 210, 127);
        sprite(260, float(254 - ghost), 386, skirt, 0, lowered(blue, seen));
        sprite(260, float(254 - ghost), 386, 4, 0, lowered(white, seen));  // its face
        sprite(253, float(250 - chase), 384, chomp, 0, lowered(yellow, inAndOut(f - 150, 20, 180, 210, 127)));
        gapDigits(ms, false, lowered(art_.colour(kGreen), seen));
        named = inAndOut(f - 120, 30, 210, 240, 127);
    } else {
        // Leading: Pac-Man runs left eating a row of dots, and the four ghosts come in from
        // the right one after another, after it.
        const int run = f < 120 ? 0 : (f - 120) * 5 / 3;
        const uint32_t dots = lowered(yellow, inAndOut(f - 140, 20, 190, 220, 127));
        if (280 - run > 0) {
            int last = 20;
            while (last < 280 - run && last < 200) last += 20;
            for (int x = last; x >= 20; x -= 20) sprite(259, float(x), 14, 0, 0, dots);
        }
        const int since = f - 156;
        if (since > 0) {
            int count = 1;
            while (count < 4 && 18 * count < since) ++count;
            for (int k = count - 1; k >= 0; --k) {
                const float x = float(264 - (since * 7 / 4 - 30 * (k + 1)));
                const float seen = inAndOut(since - 18 * k, 20, 514 - f - 18 * k, 544 - f - 18 * k, 127);
                sprite(260, x, 388, skirt, 0, lowered(art_.colour(kGhost + k), seen));
                sprite(260, x, 388, 2, 0, lowered(white, seen));  // eyes
                sprite(260, x, 388, 3, 0, lowered(blue, seen));   // and what they look at
            }
        }
        sprite(253, float(284 - run), 384, chomp, 0, lowered(yellow, inAndOut(f - 150, 20, 180, 210, 127)));
        gapDigits(ms, true, lowered(art_.colour(kGreen), inAndOut(f - 180, 30, 150, 180, 127)));
        named = inAndOut(f - 120, 30, 210, 240, 127);
    }
    // The player's name under it all; behind, the original fades it twice over.
    const uint32_t nameColour = leading ? lowered(white, named) : lowered(lowered(white, named), named);
    text(15, float(180 - int(text(15, 0, 0, name, 0, false)) / 2), 412, name, nameColour);
}

// The race's start (kind 4): under the heading RACE INFORMATION, the place the player must
// finish in to go on.
void Hud::raceInfo(int qualify, int frame) {
    if (!ready() || frame < 0 || frame >= kSectorFrames) return;
    side(Left);
    if (frame < 120) heading(frame, art_.words(HudArt::kRaceWords), 265);
    else panel(frame);
    const float a = inAndOut(frame - 120, 30, 210, 240, 127);
    sprite(273, 164, 398, qualify, 0, lowered(art_.colour(kWhite), a));
    text(16, 97, 405, art_.words(HudArt::kRankWords), lowered(art_.colour(kRed), a));
    const uint32_t rule = lowered(art_.colour(kAmber), a);
    line(26, 280, 391, rule, rule);
    text(16, 65, 376, art_.words(HudArt::kQualifyWords), lowered(art_.colour(kGreen), a));
}

// Kind 2: no heading, the panel and all else coming in over 30 frames.
void Hud::gameOver(int ms, int frame) {
    if (!ready() || frame < 0) return;
    side(Left);
    spot(HudArt::kPanel, -1, 343, 384, 104, faded(0x60606000, std::trunc(ease(frame, 30, 64))));
    const float a = ease(frame, 30, 127);
    char b[16];
    std::snprintf(b, sizeof b, "%d\"%03d", ms / 1000 % 60, ms % 1000);
    text(16, 224, 414, b, lowered(art_.colour(kAmber), a));
    text(15, 38, 395, art_.words(HudArt::kCountdownWords), lowered(art_.colour(kRed), a));
    const uint32_t rule = lowered(art_.colour(kGreen), a);
    line(60, 224, 386, rule, rule);
    text(16, 86, 372, art_.words(HudArt::kWarningWords), lowered(art_.colour(kRed), a));
}

// ---- What comes and goes ----

void Hud::sector(const Sector& s, int frame) {
    if (!ready() || frame < 0 || frame >= kSectorFrames) return;
    side(Left);
    // The same heading and panel as the section display: the original draws both with one function.
    if (frame < 120) {
        heading(frame, art_.words(HudArt::kSectionWords), 374);
        return;
    }
    panel(frame);
    const float a = inAndOut(frame - 120, 30, 210, 240, 128);
    text(15, 86, 376, "SECTOR TIME", faded(0x00730000, a));
    char b[64];
    auto clock = [&](const char* head, int ms) {
        std::snprintf(b, sizeof b, "%s:%d\a'\a%02d\a\"\a%03d\a", head, ms / 60000, ms / 1000 % 60, ms % 1000);
        return std::string(b);
    };
    line(20, 310, 408, faded(0x00e60000, a), faded(0x00e60000, a));
    if (s.gap) {
        // Against the leader: ahead in green, behind in red.
        const int ms = std::abs(s.time);
        std::snprintf(b, sizeof b, "\aS%d :%c%d\a'\a%02d\a\"\a%03d\a", s.number, s.time < 0 ? '-' : '+', ms / 60000, ms / 1000 % 60, ms % 1000);
        text(16, 43, 395, b, faded(s.time < 0 ? 0x00730000 : 0x5e0f0400, a));
        return;
    }
    text(16, 43, 395, clock(("\aS" + std::to_string(s.number) + " ").c_str(), s.time), faded(art_.colour(kWhite), a));
    text(16, 43, 414, clock("\aF  ", s.fastest), faded(art_.colour(kAmber), a));
    const int d = s.time - s.fastest, ms = std::abs(d);
    std::snprintf(b, sizeof b, "%c%d'%02d\"%03d", d < 0 ? '-' : '+', ms / 60000, ms / 1000 % 60, ms % 1000);
    text(15, 220, 397, b, faded(d < 0 ? 0x00730000 : 0x5e0f0400, a));
}

void Hud::wrongWay(int frame) {
    if (!ready() || frame < 0 || frame >= kWrongWayFrames) return;
    const std::string words = "WRONG   WAY";
    auto letters = [&](float dx, float alpha) {
        x_ += dx * scaleX_;
        float x = 319;
        for (char c : words) x -= (art_.letterWidth(c) + 90) * 0.075f / 2;
        for (char c : words) {
            const float half = (art_.letterWidth(c) + 90) * 0.075f / 2;
            if (c > 32) shape(art_.letter(c), x + half, 246, 0.075f, 0.069f, 0, 0, faded(kPale, alpha));
            x += half * 2;
        }
    };
    if (frame < 30) {
        for (int k : {-1, 0, 1}) {
            side(Centre);
            letters(float(k * (30 - frame)), ease(frame, 30, k ? 48 : 96) + 1);
        }
    } else {
        side(Centre);
        letters(0, inAndOut(frame, 30, 90, 120, 128));
    }
    // Two lines run across from either side, and back.
    side(Left);
    const float w = float(r_.width()) / scaleX_, run = inAndOut(frame, 30, 90, 120, w), a = inAndOut(frame, 30, 80, 112, 127);
    line(w - run, w, 256, faded(kPale, a), faded(kPale, a));
    line(0, run, 252, faded(kPale, a), faded(kPale, a));
}

// TIME IS UP (F_256900), as WRONG WAY comes in: three red copies closing on one, then in the
// original's colour 230 (black) coming in to half, settling a little right and down; the two
// amber lines run across and stay. The first letter is centred at the original's x 100.
void Hud::timeUp(int frame) {
    if (!ready() || frame < 0) return;
    const std::string words = "TIME  IS  UP";
    auto letters = [&](float x, float y, uint32_t colour) {
        for (size_t i = 0; i < words.size(); ++i) {
            const float half = (art_.letterWidth(words[i]) + 90) * 0.075f / 2;
            if (words[i] > 32) shape(art_.letter(words[i]), x, y, 0.075f, 0.069f, 0, 0, colour);
            if (i + 1 < words.size()) x += half + (art_.letterWidth(words[i + 1]) + 90) * 0.075f / 2;
        }
    };
    side(Centre);
    if (frame < 30) {
        for (int k : {-1, 0, 1}) letters(100 + float(k * (30 - frame)), 246, lowered(art_.colour(226), ease(frame, 30, k ? 48 : 96)));
    } else {
        letters(100 + ease(frame - 30, 30, 6), 246 + ease(frame - 30, 30, 2), lowered(art_.colour(230), ease(frame - 30, 30, 64)));
    }
    side(Left);
    const uint32_t c = art_.colour(224);
    const uint32_t rule = faded(c, float(int(c & 255) + int(ease(frame, 30, 127)) - 128));
    const float w = float(r_.width()) / scaleX_, run = ease(frame, 30, w);
    line(0, run, 252, rule, rule);
    line(w - run, w, 256, rule, rule);
}

void Hud::cover(uint32_t colour) {
    if (!ready()) return;
    side(Left);
    box(0, 0, float(r_.width()) / scaleX_, 448, colour);
}

void Hud::countdown(int frame) {
    if (!ready() || frame <= 0 || frame >= kCountdownFrames) return;
    side(Centre);
    auto subAlpha = [](uint32_t colour, int by) -> uint32_t {
        if (by <= 0) return colour;
        const int a = int(colour & 255);
        return faded(colour, float(a < by ? 0 : a - by));
    };
    const uint32_t cShadow = art_.colour(109), cBevel = art_.colour(110), cFront = art_.colour(111);

    // The 25-segment radial ring, drawn first so the letters lie over it.
    auto drawBar = [&](int bar, int radius, const int sub[3]) {
        if (radius <= 0) return;
        const float innerR = float(radius), outerR = float((radius * 4) / 3);
        const float a0 = float(bar) * (kPi / 180.f) * 14.4f + kPi;
        const float a1 = (float(bar) + 0.3f) * (kPi / 180.f) * 14.4f + kPi;
        static const struct { float cx, cy; } kLayer[3] = {{328.f, 226.f}, {322.f, 222.f}, {320.f, 220.f}};
        const uint32_t base[3] = {cShadow, cBevel, cFront};
        auto pt = [](float cx, float cy, float a, float r) -> Vec3 {
            return {cx + std::cos(a) * r, cy + std::sin(a) * r * 0.96f, 0};
        };
        for (int k = 0; k < 3; ++k) {
            const uint32_t col = subAlpha(base[k], sub[k]);
            if ((col & 255) == 0) continue;
            const float cx = kLayer[k].cx, cy = kLayer[k].cy;
            const Vec3 at[4] = {pt(cx, cy, a0, outerR), pt(cx, cy, a0, innerR), pt(cx, cy, a1, innerR), pt(cx, cy, a1, outerR)};
            fan(at, col, 4);
        }
    };

    if (frame < 171) {
        const int s3 = (frame - 10) % 60;
        for (int bar = 0; bar < 25; ++bar) {
            const int s1 = s3 - 2 * bar;
            if (s3 >= 56) {
                const int t = s3 - 55;
                const int sub[3] = {int(ease(t, 4, 38.f)), int(ease(t, 4, 127.f)), int(ease(t, 4, 127.f))};
                drawBar(bar, 80, sub);
            } else if (s1 >= 2) {
                const int sub[3] = {0, 0, 0};
                drawBar(bar, 80, sub);
            } else if (s1 > 0) {
                const int sub[3] = {19, 64, 64};
                drawBar(bar, 80, sub);
            }
        }
    } else {
        const int radius = int(80.f - ease(frame - 210, 20, 80.f));
        if (radius > 0) {
            const int t = frame - 190;
            const int sub[3] = {int(ease(t, 40, 38.f)), int(ease(t, 40, 127.f)), int(ease(t, 40, 127.f))};
            for (int bar = 0; bar < 25; ++bar) drawBar(bar, radius, sub);
        }
    }

    // The 3D-rotated vector letters, drawn back-to-front (shadow, bevel, front).
    auto drawLetter3d = [&](char ch, float x, float y, float scale, float rx, float ry, int shear, uint32_t colour) {
        if ((colour & 255) == 0) return;
        const float cx = std::cos(rx), sx = std::sin(rx), cy = std::cos(ry), sy = std::sin(ry);
        for (const HudArt::Triangle& t : art_.letter(ch)) {
            Vec3 p[3];
            for (int i = 0; i < 3; ++i) {
                float px = t.p[i].x;
                const float rawY = t.p[i].y;
                if (shear) px -= float(int(rawY) / shear);
                const float py = rawY * 0.92f + 260.f;
                const float x2 = px * cy;
                const float y2 = py * cx + px * sy * sx;
                p[i] = {x + x2 * scale, y + y2 * scale, 0};
            }
            fan(p, colour, 3);
        }
    };

    const struct { float dx, dy, full; uint32_t base; } kTextLayer[3] = {
        {8.f, 6.f, 38.f, cShadow},
        {2.f, 2.f, 127.f, cBevel},
        {0.f, 0.f, 127.f, cFront},
    };

    if (frame < 210) {
        if (frame < 45) return;
        const int d = (frame - 45) / 60, s3 = (frame - 45) % 60;
        if (s3 <= 0 || s3 >= 47) return;
        const char ch = char('3' - d);
        const float baseX = ch == '1' ? 310.f : 314.f, baseY = 220.f, scale = 2.2f / 16.f;
        const float rx = (ease(s3, 20, 10.f) - 10.f) * (kPi / 180.f);
        const float ry = ease(s3, 20, 90.f) * (kPi / 180.f) - kPi * 0.5f;
        for (int s0 = 0; s0 < 3; ++s0) {
            const float fade = inAndOut(s3, 20, 30, 47, kTextLayer[s0].full);
            const uint32_t col = subAlpha(kTextLayer[s0].base, int(kTextLayer[s0].full - fade));
            drawLetter3d(ch, baseX + kTextLayer[s0].dx, baseY + kTextLayer[s0].dy, scale, rx, ry, 4, col);
        }
    } else {
        const int s4 = frame - 210, s7 = frame - 270, s6 = frame - 267;
        if (s4 <= 0 || s4 >= 72) return;
        const float scale = (ease(s4, 25, 10.f) + ease(s7, 12, 10.f)) * 0.28f / 16.f;
        const float rx = ease(s6, 12, 60.f) * (kPi / 180.f);
        const float lwSp = art_.letterWidth(' '), lwG = art_.letterWidth('G'), lwO = art_.letterWidth('O');
        const float x0 = 321.f - ((lwSp + 90.f) * 2.f + (lwG + 90.f) + (lwO + 90.f) + (545.f + 90.f)) * scale * 0.5f;
        const float xG = x0 + ((lwSp + lwSp + 180.f) * 2.f + (lwSp + lwG + 180.f)) * scale * 0.5f;
        const float xO = xG + (lwG + lwO + 180.f) * scale * 0.5f;
        for (int s0 = 0; s0 < 3; ++s0) {
            const float fade = inAndOut(s4, 25, 35, 72, kTextLayer[s0].full);
            const uint32_t col = subAlpha(kTextLayer[s0].base, int(kTextLayer[s0].full - fade));
            drawLetter3d('G', xG + kTextLayer[s0].dx, 220.f + kTextLayer[s0].dy, scale, rx, 0.f, 0, col);
            drawLetter3d('O', xO + kTextLayer[s0].dx, 220.f + kTextLayer[s0].dy, scale, rx, 0.f, 0, col);
        }
    }
}

void Hud::pause(int frame, int chosen, int chosenFor, const std::string& note) {
    if (!ready()) return;
    side(Left);
    box(0, 0, float(r_.width()) / scaleX_, 448, faded(0, std::min(float(frame) * 0.75f, 64.f)));
    side(Centre);
    const uint32_t white = art_.colour(kWhite);
    // A mark draws a ring, then comes to what is chosen.
    if (frame > 61) spot(HudArt::kDisc, 191, 95, 256, 256, faded(0x40404000, std::min(float(frame - 61) * 2, 64.f)));
    const int drawn = std::min((frame - 1) * 6, 360);
    constexpr int kStep = 4;
    for (int i = 0; i < drawn; i += kStep) {
        Vec3 at[4];
        for (int k = 0; k < 4; ++k) {
            const float a = float(180 + i + (k == 1 || k == 2 ? kStep : 0)) * kPi / 180, d = k < 2 ? 120 : 116;
            at[k] = {319.f + std::cos(a) * d, 223.f + std::sin(a) * d, 0};
        }
        fan(at, faded(white, clampf(float(frame - 1 - i / 6) * 4, 0, 128)), 4);
    }
    static const int kWord[kPauseItems] = {1, 2, 4, 5};  // the third is for races that end there
    static const char* const kWords[kPauseItems] = {"CANCEL", "SOUND", "RESTART", "EXIT"};
    auto word = [&](int which, float y, float alpha) {
        const HudArt::Spot& s = HudArt::spots[HudArt::kPauseWords];
        if (alpha > 0) quad(Renderer::kArt, 254, y, 132, 16, float(s.u), float(s.v + which * 16), 132, 16, faded(white, alpha));
    };
    const int open = frame - 61;
    if (open > 0) {
        word(0, 124, std::min(float(open * 5), 128.f));
        for (int i = 0; i < kPauseItems; ++i)
            word(kWord[i], float(170 + 30 * i), i == chosen ? std::min(float(open * 5 + 49), 192.f) : clampf(float(open * 5 - 30 * i), 0, 64));
        if (!note.empty() && chosen == kSound) text(15, 320 - text(15, 0, 0, note, 0, false) / 2, 352, note, white);
        line(260, 380, 144, faded(kPale, 128), faded(kPale, 128));
        line(260, 380, 296, faded(kPale, 128), faded(kPale, 128));
    }
    // The letters of what is chosen turn behind it, one after another.
    const int since = std::min(frame - 81, chosenFor);
    if (since > 0) {
        const std::string w = kWords[chosen];
        const int n = int(w.size());
        for (int k = 1; k >= 0; --k) {
            const int at = since / 30 - k, age = since - at * 30;
            if (at < 0 || age >= 60) continue;
            const float s = 0.2525f - 0.00157f * float(age);
            shape(art_.letter(w[size_t(at % n)]), 310, 212, s, s * 0.92f, float(age) * 4 * kPi / 180, -282.6f, faded(kPale, age < 8 ? float(age) * 2.6f : age < 17 ? 21 : age < 44 ? 21 - float(age - 16) * 0.7f : 1));
        }
        const float y = float(190 + 30 * chosen), from = clampf(230 + float(since) * 2.8f, 230, 410);
        line(230, from, y, faded(kPale, 0), faded(kPale, 128));
        line(from, 410, y, faded(kPale, 128), faded(kPale, 0));
    }
    float mx, my;
    const float target = float(177 + 30 * chosen);
    if (open <= 0) {
        const float a = float(180 + (frame - 1) * 6) * kPi / 180;
        mx = 319.5f + std::cos(a) * 120;
        my = 225 + std::sin(a) * 120;
    } else {
        mx = std::min(200.f + float(open), 244.f);
        const float most = float(std::max(frame - markFrame_, 0)) * 2;
        my = clampf(target, markY_ - most, markY_ + most);
    }
    markY_ = my;
    markFrame_ = frame;
    const float turn = float(frame - 1) * -6 * kPi / 180;
    const HudArt::Spot& d = HudArt::spots[HudArt::kDots];
    if (frame > 0) {
        quad(Renderer::kArt, mx - 8, my - 9, 16, 18, float(d.u), float(d.v), 16, 18, white);
        for (float k : {1.f, -1.f}) quad(Renderer::kArt, mx + std::cos(turn) * 15 * k - 4, my + std::sin(turn) * 7.5f * k - 5, 8, 10, float(d.u + 16), float(d.v), 8, 10, white);
    }
}

void Hud::replay(int frame, int lap, int laps, const char* camera) {
    if (!ready()) return;
    side(Left);
    const float w = float(r_.width()) / scaleX_, high = float(std::min(frame * 2, 48));
    const uint32_t white = art_.colour(kWhite), amber = art_.colour(kAmber);
    box(0, 448 - high, w, high, 0x0000004d);
    box(0, 0, w, high, 0x0000004d);
    line(0, w, 446 - high, 0x80808080, 0x80808080);
    line(0, w, high, 0x80808080, 0x80808080);
    if (frame >= 24) {
        const std::string words = "PRESS START BUTTON : EXIT";
        text(17, 16, 32, words.substr(0, size_t(std::max(0, (frame - 24) / 2))), white);
        text(18, 18, 416, "[", white);
        text(18, 27, 417, "CAMERA : ", white);
        text(18, 186 - std::floor(text(18, 0, 0, camera, 0, false) / 2), 417, camera, white);
        text(18, 242, 416, "]", white);
    }
    side(Right);
    if (frame >= 24) {
        text(14, 472, 30, "LAP        /", white);
        const std::string n = std::to_string(lap);
        text(14, 576 - text(14, 0, 0, n, 0, false), 30, n, amber);
        char b[8];
        std::snprintf(b, sizeof b, "%2d", laps);
        text(14, 594, 30, b, white);
    }
    const float k = float(std::min(frame, 24));
    spot(HudArt::kReplay, 543 - k * 3, 379 - k * 14 / 24, k * 6, k * 28 / 24, faded(0x80808000, frame >= 24 ? 128 : k * 5));
}

}  // namespace rrv
