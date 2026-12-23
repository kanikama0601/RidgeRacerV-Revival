#include "game/hud.h"

#include <algorithm>
#include <cmath>
#include <cstdio>

#include "game/ease.h"
#include "game/pause.h"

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
    const float pw = page == Renderer::kArt ? HudArt::kW : page == Renderer::kMeter ? HudArt::kMeterW : page == Renderer::kMenuLogo ? 396 : 256;
    const float ph = page == Renderer::kArt ? HudArt::kH : page == Renderer::kMeter ? HudArt::kMeterH : page == Renderer::kMenuLogo ? 24 : 512;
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
void Hud::line(float x0, float x1, float y, uint32_t from, uint32_t to, float high) {
    const Vec3 at[4] = {{x0, y, 0}, {x1, y, 0}, {x1, y + high, 0}, {x0, y + high, 0}};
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

// ---- The pause (F_25ce70) ----

// F_25ffa0: a ring about the middle, from `from` degrees (counted back from a whole turn, which
// is at the left, going over the top) to the whole turn; brighter the further from its start.
void Hud::ring(int from, int radius, int width) {
    static int cosine[360];
    static bool made = false;
    if (!made) {
        for (int i = 0; i < 360; ++i) cosine[i] = int(std::cos(float(i) * kPi / 180) * 4096);  // 0x308c38
        made = true;
    }
    const int start = from <= -1 ? 0 : from;
    const uint32_t white = art_.colour(kWhite);
    auto at = [&](int d, int r) {
        return Vec3{float(319 + ((r * cosine[(d + 180) % 360]) >> 12)), float(223 + ((r * cosine[(d + 270) % 360]) >> 12)), 0};
    };
    auto alpha = [&](int d) { return faded(white, float(std::min((2 * d - 2 * from) / 3, 128))); };
    for (int d = 360; d > start; --d) {
        const Vec3 p[4] = {at(d, radius), at(d, radius + width), at(d - 1, radius + width), at(d - 1, radius)};
        const uint32_t c[4] = {alpha(d), alpha(d), alpha(d - 1), alpha(d - 1)};
        fan(p, c, 4);
    }
}

// F_25b408 with the disc: drawn smaller about its middle.
void Hud::disc(float scale, uint32_t colour) {
    const int w = int(256 * scale);
    spot(HudArt::kDisc, float(191 + (256 - w) / 2), float(95 + (256 - w) / 2), float(w), float(w), colour);
}

// F_25bd40: a line along which a bright point runs to and fro, every 128 frames.
void Hud::runningLine(int x0, int x1, int y, int t, uint32_t colour) {
    const int m = t - (t >> 7 << 7);
    const int x = m < 64 ? (x0 * (64 - m) + x1 * m) >> 6 : (x0 * (m - 64) + x1 * (128 - m)) >> 6;
    line(float(x0), float(x), float(y), faded(colour, 0), faded(colour, 128));
    line(float(x), float(x1), float(y), faded(colour, 128), faded(colour, 0));
}

// F_2590b8: one of the large letters, turned `rx` about the line across and `ry` about the
// upright, `rise` above its baseline.
void Hud::letter3d(char ch, float x, float y, float scale, float rx, float ry, float rise, uint32_t colour) {
    if ((colour & 255) == 0) return;
    const float cx = std::cos(rx), sx = std::sin(rx), cy = std::cos(ry), sy = std::sin(ry);
    for (const HudArt::Triangle& t : art_.letter(ch)) {
        Vec3 p[3];
        for (int i = 0; i < 3; ++i) {
            const float px = t.p[i].x, py = t.p[i].y * 0.92f + rise;
            p[i] = {x + px * cy * scale, y + (py * cx + px * sy * sx) * scale, 0};
        }
        fan(p, colour, 3);
    }
}

void Hud::pause(const Pause& p) {
    if (!ready()) return;
    switch (p.view().state) {
    case Pause::kMenu:
    case Pause::kRestarting: pauseMenu(p); break;
    case Pause::kRetiring:
        if (p.view().cover >= 0) cover(uint32_t(p.view().cover));
        else retiring(p);
        break;
    case Pause::kAsking: asking(p); break;
    case Pause::kOver: gpOver(p.view().count); break;
    default: break;
    }
}

// What the original draws last comes first here: from the bottom up.
void Hud::pauseMenu(const Pause& p) {
    const Pause::View& v = p.view();
    const int c = v.count;
    const uint32_t white = art_.colour(kWhite), pale = art_.colour(227);
    side(Left);
    const float wide = float(r_.width()) / scaleX_;
    box(0, 0, wide, 448, faded(0, float(int(ease(c, 60, 64)))));
    side(Centre);
    if (c >= 61) {
        spot(HudArt::kDisc, 191, 95, 256, 256, faded(0x40404000, float(std::min((c - 60) * 2, 64))));
        line(260, 380, 296, pale, pale);
        line(260, 380, 144, pale, pale);
    }
    // The mark, with its two dots going round it.
    const HudArt::Spot& d = HudArt::spots[HudArt::kDots];
    const float a = Pause::radians(180 - c * 6);
    const int dx = int(std::cos(a) * 16), dy = int(std::sin(a) * 8);
    quad(Renderer::kArt, float(v.markX - dx - 4), float(v.markY - dy - 4), 8, 10, float(d.u + 16), float(d.v), 8, 10, white);
    quad(Renderer::kArt, float(v.markX + dx - 4), float(v.markY + dy - 4), 8, 10, float(d.u + 16), float(d.v), 8, 10, white);
    quad(Renderer::kArt, float(v.markX - 8), float(v.markY - 8), 16, 18, float(d.u), float(d.v), 16, 18, white);
    if (c >= 81) runningLine(230, 410, v.chosen * p.spacing() + 190, c - 80, art_.colour(243));
    // The letters of what is chosen, two at a time, turning and shrinking behind it.
    const std::string name = p.item(v.chosen + 1).name;
    auto letter = [&](int t, int odd) {
        const int q = t / 60, r = t % 60;
        const float s = (4.04f - float(r) / 40) / 16;
        const char ch = name[size_t((2 * q + odd) % int(name.size()))];
        shape(art_.letter(ch), 310, 212, s, s * 0.92f, Pause::radians(t * 4), -282.6f, lowered(pale, inAndOut(r, 10, 10, 50, 20)));
    };
    if (c >= 81) letter(c - 80, 0);
    if (c >= 111) letter(c - 110, 1);
    // The rows, each a little after the one above; in a Grand Prix the chances left.
    const HudArt::Spot& w = HudArt::spots[HudArt::kPauseWords];
    const int rows = p.last() + 2;
    for (int i = 4; i >= 0; --i) {
        if (c <= 60 + 3 * i) continue;
        const int s4 = (c - 60 - 3 * i) * 5;
        const Pause::Item& it = p.item(i);
        const int alpha = i > 0 && i < rows ? (v.chosen + 1 == i ? std::min(s4, 128) + 64 : std::min(s4, 64)) : std::min(s4, 128);
        if (i < rows) quad(Renderer::kArt, 254, float(it.y), 132, 16, float(w.u), float(w.v + 16 * it.word), 132, 16, faded(white, float(alpha)));
        else if (p.mode() == Pause::kGp) {
            quad(Renderer::kArt, 254, float(it.y), 132, 16, float(w.u), float(w.v + 16 * it.word), 132, 16, faded(white, float(alpha)));
            const int n = std::clamp(v.chances, 0, 3);
            quad(Renderer::kArt, 344, float(it.y), 16, 16, float(w.u + 144), float(w.v + 32 + 16 * n), 16, 16, faded(art_.colour(kAmber), float(alpha)));
        }
    }
    if (!p.note.empty() && v.chosen + 1 == 2) text(15, 320 - text(15, 0, 0, p.note, 0, false) / 2, 352, p.note, white);  // this port's own
    ring(360 - 6 * c, 116, 4);
    if (v.cover >= 0) cover(uint32_t(v.cover));
}

// State 2: the menu goes, the screen closes to a band.
void Hud::retiring(const Pause& p) {
    const Pause::View& v = p.view();
    const int c = v.count;
    const uint32_t white = art_.colour(kWhite), pale = art_.colour(227);
    side(Left);
    const float wide = float(r_.width()) / scaleX_;
    box(0, 0, wide, 448, uint32_t(int(ease(c, 60, 32))) << 8 | uint32_t(int(ease(c, 60, 64) + 64)));
    side(Centre);
    if (c < 160) {
        const float shrink = 1 - ease(c - 35, 125, 80) / 100;
        const uint32_t grey = uint32_t(0x40 + int(ease(c, 20, 64))) * 0x01010101u;
        disc(shrink, grey);
        ring(-360, int(shrink * 116), 4);
    }
    side(Left);
    box(0, 0, wide, 448, uint32_t(int(ease(c, 180, 32))) << 8 | uint32_t(int(ease(c, 180, 128))));
    const float closing = float(int(ease(c, 120, 164)));
    box(0, 448, wide, -closing, 0x00000080);  // drawn whole, unblended
    box(0, 0, wide, closing, 0x00000080);
    side(Centre);
    line(120, float(120 + int(ease(c - 60, 100, 400))), 202, lowered(pale, ease(c - 80, 60, 127)), lowered(pale, ease(c - 80, 60, 127)));
    const std::string result = "result";
    text(17, float(320 - int(text(17, 0, 0, result, 0, false)) / 2), 168, result, lowered(white, ease(c - 60, 40, 127)));
    const HudArt::Spot& d = HudArt::spots[HudArt::kDots];
    const uint32_t mark = lowered(white, 127 - ease(c, 30, 127));
    const float a = Pause::radians(180 - c * 6);
    const int dx = int(std::cos(a) * 16), dy = int(std::sin(a) * 8);
    quad(Renderer::kArt, float(v.markX - dx - 4), float(v.markY - dy - 4), 8, 10, float(d.u + 16), float(d.v), 8, 10, mark);
    quad(Renderer::kArt, float(v.markX + dx - 4), float(v.markY + dy - 4), 8, 10, float(d.u + 16), float(d.v), 8, 10, mark);
    quad(Renderer::kArt, float(v.markX - 8), float(v.markY - 8), 16, 18, float(d.u), float(d.v), 16, 18, mark);
}

// The band the last two draw on: black above and below, dark blue between.
void Hud::band() {
    side(Left);
    const float wide = float(r_.width()) / scaleX_;
    box(0, 0, wide, 448, 0x00002080);
    box(0, 448, wide, -164, 0x00000080);
    box(0, 0, wide, 164, 0x00000080);
    side(Centre);
}

// F_2c1d38: the laps so far, each coming in turn; past three they climb a row at a time.
void Hud::lapList(const Pause& p, uint32_t white) {
    const int n = p.laps(), s2 = p.view().lapTimer;
    const auto by = [](uint32_t colour, int less) {
        const int a = int(colour & 255);
        return faded(colour, float(std::max(0, a - less)));
    };
    if (p.mode() == Pause::kTrial) {  // a 99 Trial: the laps done (in the original's font 19)
        char b[32];
        std::snprintf(b, sizeof b, "laps : %d", std::max(p.lap() - 1, 0));
        text(18, 280, 234, b, by(white, 127 - std::min(s2, 60) * 127 / 60));
        return;
    }
    const int base = n == 1 ? 234 : n == 2 ? 226 : 218;
    int top = base;
    if (n >= 4) {
        const int k = n - 3;
        if (120 + 30 * k < s2) top = base - 16 * k;
        else if (s2 > 120) top = base - (s2 - 120) * 16 / 30;
    }
    const int done = p.lap() - 1;
    for (int i = 0; i < n; ++i) {
        uint32_t colour = white;
        if (i < 3) {
            if (10 * i + 10 >= s2) colour = by(colour, 10 * i < s2 ? 127 - (s2 - 10 * i) * 127 / 10 : 127);
        } else if (120 + 30 * (i - 2) >= s2)
            colour = by(colour, 120 + 30 * (i - 3) < s2 ? 127 - (s2 - 120 - 30 * (i - 3)) * 127 / 30 : 127);
        if (i < n - 3) {
            if ((i + 1) * 30 + 120 < s2) colour = by(colour, 127);
            else if (i * 30 + 120 < s2) colour = by(colour, (s2 - 120 - 30 * i) * 127 / 30);
        }
        const float y = float(top + 16 * i);
        char b[64];
        if (i < done && size_t(i) < p.lapMs().size()) {
            const int ms = p.lapMs()[size_t(i)];
            std::snprintf(b, sizeof b, "lap\a%d\a \a%02d\a'\a%02d\a\"\a%03d", i + 1, ms / 1000 / 60, ms / 1000 % 60, ms % 1000);
            text(18, 250, y, b, colour);
        } else {
            std::snprintf(b, sizeof b, "lap\a%d\a \a--\a'\a--\a\"\a---", i + 1);
            text(18, 250, y, b, colour);
            if (i == done || (done < 0 && i == 0)) text(17, 400, y, "retire lap", colour);
        }
    }
}

// State 3: what was retired from, and whether to try again.
void Hud::asking(const Pause& p) {
    const Pause::View& v = p.view();
    const int c = v.count;
    const bool gp = p.mode() == Pause::kGp;
    const uint32_t white = art_.colour(kWhite), pale = art_.colour(227), amber = art_.colour(kAmber);
    band();
    const float shown = inAndOut(c - 40, 60, 960, 1020, 127);
    // The mark by what is chosen: a filled arrow and an empty one, changing places each second.
    if (c >= 81) {
        static const int kArrow[3][3][2] = {{{0, -6}, {0, 6}, {14, 0}}, {{0, -6}, {0, 6}, {14, 0}}, {{2, -4}, {2, 4}, {12, 0}}};
        const float f = inAndOut(c % 60, 30, 30, 59, 11);
        int ys[3][3];
        for (int t = 0; t < 3; ++t)
            for (int k = 0; k < 3; ++k) ys[t][k] = kArrow[t][k][1];
        // As the original works them out: the second's from the first's, the third's from those.
        ys[1][0] = int(float(ys[0][0]) * f / 10), ys[1][1] = int(float(ys[0][1]) * f / 10);
        ys[2][0] = int(float(ys[1][0]) * f / 10), ys[2][1] = int(float(ys[1][1]) * f / 10);
        ys[0][0] = int(float(ys[0][0]) * f / 10), ys[0][1] = int(float(ys[0][1]) * f / 10);
        const int half = c % 120 / 60;
        const uint32_t colour = lowered(pale, shown);
        for (int t = 0; t < 3; ++t) {
            const int across = (t > 0 ? (half + 1) & 1 : half & 1) * 20;
            Vec3 at[3];
            for (int k = 0; k < 3; ++k) at[k] = {float(574 + kArrow[t][k][0] + across), float(402 + 20 * v.chosen + ys[t][k]), 0};
            fan(at, t == 2 ? (colour & 255) : colour, 3);
        }
    }
    if (gp && v.chosen == 1) {
        const std::string s = "Retired from Grand Prix";
        text(17, float(320 - int(text(17, 0, 0, s, 0, false)) / 2), float(178 + int(30 - ease(c - 1000, 60, 30))), s, lowered(white, ease(c - 1000, 60, 127)));
    }
    line(float(640 - int(ease(c - 40, 60, 200))), 640, 411, lowered(pale, shown), lowered(pale, shown));
    const float x = float(int(ease(c - 40, 60, 60) + 400));
    text(18, x, 415, gp ? "QUIT GP" : "QUIT", lowered(white, shown));
    text(18, x, 395, "RETRY", lowered(white, shown));
    if (c >= 121) {
        box(440, float(v.chosen * 20 + 395), 120, 16, faded(0, float(int(ease(30 - v.x, 30, 64)))));
        box(440, float((1 - v.chosen) * 20 + 395), 120, 16, faded(0, float(int(ease(v.x, 30, 64)))));
    }
    if (gp && v.chances >= 0) {
        char b[64];
        if (v.chances == 0) std::snprintf(b, sizeof b, "You have %d chance left. Try again?", 1);
        else std::snprintf(b, sizeof b, "You have %d chances left. Try again?", v.chances + 1);
        text(18, float(320 - int(text(18, 0, 0, b, 0, false)) / 2), 266, b, lowered(amber, shown));
    }
    lapList(p, lowered(white, 127 - ease(c - 990, 60, 127)));
    const uint32_t logo = lowered(white, inAndOut(c, 60, 1000, 1060, 127));
    text(17, float(320 - int(text(17, 0, 0, p.subtitle(), 0, false)) / 2), 204, p.subtitle(), logo);
    quad(Renderer::kMenuLogo, 120, 174, 396, 24, 0, 0, 396, 24, logo);
    const uint32_t gone = lowered(pale, 127 - ease(c - 1000, 60, 127));
    line(120, 520, 202, gone, gone);
    const std::string result = "result";
    text(17, float(320 - int(text(17, 0, 0, result, 0, false)) / 2), 168, result, lowered(white, 127 - ease(c - 1000, 60, 127)));
}

// F_25c998: the end of a Grand Prix.
void Hud::gpOver(int c, bool grows) {
    if (!ready()) return;
    const uint32_t white = art_.colour(kWhite), pale = art_.colour(227);
    if (grows) {
        side(Left);
        const float wide = float(r_.width()) / scaleX_;
        const uint32_t black = uint32_t(int(ease(c, 60, 128))), high = uint32_t(int(ease(c, 120, 164)));
        box(0, 0, wide, 448, uint32_t(int(ease(c, 180, 32))) << 8 | uint32_t(int(ease(c, 180, 128))));
        box(0, 448, wide, -float(high), black);
        box(0, 0, wide, float(high), black);
        side(Centre);
    } else {
        band();
    }
    if (c >= 50) {
        // "Game Over", a letter more each 12 frames, each turning to face the front.
        const std::string words = std::string("Game Over").substr(0, size_t((c - 50) / 12));
        float across = 0;
        const float scale = 0.65f;
        for (size_t i = 0; i < words.size(); ++i) {
            const int s0 = std::min(c - (12 * int(i + 1) + 50), 12);
            if (words[i] != ' ') {
                const uint32_t colour = lowered(pale, float(12 * s0));
                const float ry = float((12 - s0) * 7) * 0.0174532924f;
                for (int twice = 0; twice < 2; ++twice) letter3d(words[i], 203 + across, 223, scale / 16, 0, ry, 0, colour);
            }
            if (i + 1 < words.size() && words[i] == ' ') across += 20;
            const char next = i + 1 < words.size() ? words[i + 1] : 0;
            across += (art_.letterWidth(words[i]) + (next ? art_.letterWidth(next) : 0) + 80) * scale * 0.03125f;
        }
    }
    auto centred = [&](const std::string& s, float y, uint32_t colour) { text(17, float(320 - int(text(17, 0, 0, s, 0, false)) / 2), y, s, colour); };
    centred("Thank you for playing", 256, lowered(white, ease(c - 220, 60, 127)));
    centred("Quit GP", 240, lowered(white, ease(c - 200, 60, 127)));
    const int e = int(ease(c, 60, 160));
    line(float(320 - e), float(320 + e), 226, lowered(pale, ease(c, 60, 127)), lowered(pale, ease(c, 60, 127)));
    centred("Retired from Grand Prix", 178, white);
    side(Left);
    box(0, 0, float(r_.width()) / scaleX_, 448, faded(0, float(int(ease(c - 400, 60, 127)))));
    side(Centre);
}

void Hud::replay(int frame, int lap, int laps, const char* camera, const std::string& note) {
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
        if (!note.empty()) text(17, 300, 418, note.substr(0, size_t(std::max(0, (frame - 24) / 2))), white);  // this game's own: saving it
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
