#include "game/hud.h"

#include <algorithm>
#include <cmath>
#include <cstdio>

namespace rrv {
namespace {
// Where each course's map has the middle of the disc's axes, and 1/16 m to one of its dots.
struct MapPlace { int x, y; float scale; };
const MapPlace kMap[] = {{81, 48, 210}, {71, 48, 250.2f}, {95, 0, 170}, {78, 50, 240}, {89, 1, 182.4f}, {71, 49, 280.1f}, {-50, 111, 200}};

constexpr uint32_t kShadow = 0x10101060, kDim = 0x0000004c, kEdge = 0xf0000080, kRule = 0x70707080, kPale = 0xf0eeee00;
enum Colour { kMarker = 226, kAmber = 232, kRed = 234, kWhite = 235 };

uint32_t faded(uint32_t colour, float alpha) { return (colour & 0xffffff00) | uint32_t(clampf(alpha, 0, 255)); }

// The original's way in and out: slow, steady, slow. Full after `n` frames.
float ease(int frame, int n, float full) {
    static const int kPart[20] = {0, 2, 5, 10, 21, 33, 48, 63, 78, 93, 108, 123, 138, 153, 167, 179, 190, 195, 198, 200};
    if (frame <= 0) return 0;
    if (frame >= n) return full;
    const float at = float(frame) * 19 / float(n);
    const int i = int(at);
    return full * lerp(float(kPart[i]), float(kPart[i + 1]), at - float(i)) / 200;
}
float inAndOut(int frame, int in, int out, int end, float full) { return frame >= end ? 0 : frame < out ? ease(frame, in, full) : ease(end - frame, end - out, full); }
}  // namespace

bool Hud::loadCourse(Disc& disc, int course) {
    Page art;
    course_ = -1;
    if (!art_.loadCourse(disc, course, art)) return false;
    r_.setHudPage(Renderer::kArt, art);
    const HudArt::Spot& w = HudArt::spots[HudArt::kWhite];
    r_.setHudWhite(float(w.u + 2) / HudArt::kW, float(w.v + 2) / HudArt::kH);
    course_ = course;
    return true;
}

bool Hud::loadMeter(Disc& disc, int type) {
    Page meter, bar;
    if (!art_.loadMeter(disc, type, meter, bar)) return false;
    r_.setHudPage(Renderer::kMeter, meter);
    r_.setHudPage(Renderer::kBar, bar);
    type_ = type;
    return true;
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
        switch (type_) {
            case 6: case 7: barMost_ = rpm < 1000 ? rpm / 152 + 31 : rpm < 7000 ? (rpm - 1000) / 83 + 37 : (rpm - 7000) / 105 + 109; break;
            case 8: barMost_ = rpm < 3000 ? rpm / 162 + 31 : rpm < 8000 ? (rpm - 3000) / 84 + 50 : (rpm - 8000) / 104 + 109; break;
            case 9: case 10: barMost_ = rpm < 7000 ? rpm / 125 + 27 : (rpm - 7000) / 86 + 84; break;
            case 11: barMost_ = rpm < 8000 ? rpm / 125 + 19 : (rpm - 8000) / 86 + 84; break;
            default: barMost_ = rpm < 10000 ? rpm / 94 : (rpm - 10000) / 88 + 106;
        }
        barMost_ = std::floor(std::min(barMost_, 255.f));
        const HudArt::Sprite s = art_.sprite(225 + (own ? 6 : type_ - 6));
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
        if (lap > 9) sprite(238, 450 + d, 24 + d, lap / 10 % 5, lap / 50, c);
        sprite(238, 486 + d, 24 + d, lap % 10 % 5, lap % 10 / 5, c);
        if (place && of > 9) {
            sprite(240, 578 + d, 58 + d, of / 10, 0, c);
            sprite(240, 598 + d, 58 + d, of % 10, 0, c);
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
    const int first = std::max(0, std::min(lap, t.laps) - 3);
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
        for (int i = 0; i < 3; ++i) at[i] = {x + kArrow[i][0] * c - kArrow[i][1] * s, y + kArrow[i][0] * s + kArrow[i][1] * c, 0};
        fan(at, colour, 3);
    };
    // The other car under the player's.
    if (other) arrow(*other, art_.colour(kAmber));
    arrow(p, art_.colour(kMarker));
}

// Pac-Man, sprite 253 (28x28, four chomp frames facing right); mirrored to face left by
// giving quad a negative width. `colour` carries the tint and the alpha.
void Hud::pacman(float cx, float cy, float scale, uint32_t colour, int frame, bool faceLeft) {
    const HudArt::Sprite s = art_.sprite(253);
    static const int chomp[6] = {0, 1, 2, 3, 2, 1};  // open, closing, closed, opening
    const int i = chomp[(frame < 0 ? 0 : frame / 3) % 6];
    const float w = float(s.w) * scale, h = float(s.h) * scale, frameU = float(s.u + i * s.w);
    quad(Renderer::kArt, cx - w / 2, cy - h / 2, w, h, faceLeft ? frameU + float(s.w) : frameU, float(s.v),
         faceLeft ? -float(s.w) : float(s.w), float(s.h), colour);
}

// One ghost of the chase: body sprite 260 (two legged frames at i = 0, 1), tinted by
// `colour` (its alpha carries the fade), with white eyes and a blue pupil that leans by
// `eyesDir`.
void Hud::ghostOne(float cx, float cy, float scale, uint32_t colour, int frame, float eyesDir) {
    const HudArt::Sprite g = art_.sprite(260);
    const int wobble = (frame < 0 ? 0 : frame / 8) % 2;  // the skirt's legs, swapping
    const uint32_t al = colour & 0xff;
    const float w = float(g.w) * scale, h = float(g.h) * scale, x = cx - w / 2, y = cy - h / 2;
    quad(Renderer::kArt, x, y, w, h, float(g.u + wobble * g.w), float(g.v), float(g.w), float(g.h), colour);
    for (int e = 0; e < 2; ++e) {  // two eyes, white with a blue pupil
        const float ex = x + w * 0.22f + float(e) * w * 0.34f, ey = y + h * 0.26f;
        spot(HudArt::kWhite, ex, ey, w * 0.26f, h * 0.3f, 0xffffff00 | al);
        spot(HudArt::kWhite, ex + w * 0.08f + eyesDir * 1.5f, ey + h * 0.1f, w * 0.14f, h * 0.17f, 0x2038c800 | al);
    }
}

// The gap, in the original's bold round digit font (sprite 239, digits only); the sign and
// the ' " separators are drawn as the original's thin marks in the number's own colour.
void Hud::bigNumber(const std::string& s, float x, float y, float scale, uint32_t colour) {
    const HudArt::Sprite d = art_.sprite(239);  // 20x22, digits 0-9
    const float w = float(d.w) * scale, h = float(d.h) * scale * 1.1f;  // the original's digits run a touch tall
    auto bar = [&](float bx, float by, float bw, float bh) { spot(HudArt::kWhite, x + bx, y + by, bw, bh, colour); };
    for (char c : s) {
        if (c >= '0' && c <= '9') {
            quad(Renderer::kArt, x, y, w, h, float(d.u + (c - '0') * d.w), float(d.v), float(d.w), float(d.h), colour);
            x += w * 1.2f;
        } else if (c == '-' || c == '+') {
            bar(w * 0.06f, h * 0.44f, w * 0.48f, h * 0.14f);
            if (c == '+') bar(w * 0.25f, h * 0.26f, w * 0.14f, h * 0.5f);
            x += w * 0.76f;
        } else if (c == '\'') {
            bar(w * 0.08f, h * 0.03f, w * 0.16f, h * 0.36f);
            x += w * 0.64f;
        } else if (c == '"') {
            bar(w * 0.08f, h * 0.03f, w * 0.16f, h * 0.36f);
            bar(w * 0.30f, h * 0.03f, w * 0.16f, h * 0.36f);
            x += w * 1.04f;
        }
    }
}

// The Grand Prix section display, as the original plays it: at each section the heading
// flares in, then the gap to the leader shows in green while Pac-Man chases the leader's
// ghost (behind) or flees the pack (leading), then it all fades. One timed animation over
// 0..kSectorFrames, driven by the same counter a sector uses.
void Hud::section(int ms, const std::string& name, bool leading, int frame) {
    if (!ready() || frame < 0 || frame >= kSectorFrames) return;
    side(Left);
    // 1) The spot flares up and the words follow, as a sector's heading does, then fades as
    // the chase comes in so it does not sit under the ghost.
    const float glow = frame < 24 ? ease(frame, 24, 230) : inAndOut(frame, 1, 70, 100, 150);
    quad(Renderer::kArt, 25, 403, 28, 28, 84, 182, 28, 28, faded(0x40404000, glow));
    const float head = inAndOut(frame - 6, 20, 46, 66, 120);
    if (head > 0) {
        text(16, 54, 409, "SECTION TIME INFORMATION", faded(0x6e6b6900, head));
        line(50, 374, 425, faded(0x5e0f0400, head), faded(0x5e0f0400, head));
    }
    // 2) The gap, the chase and the name fade in once the heading has shown, hold, then go.
    const float a = inAndOut(frame - 58, 22, 124, 156, 128);
    if (a <= 0) return;
    const int chomp = frame - 58;
    char b[32];
    const int t = std::min(std::abs(ms), 599999);
    std::snprintf(b, sizeof b, "%c%d'%02d\"%03d", ms < 0 ? '-' : '+', t / 60000, t / 1000 % 60, t % 1000);
    constexpr float kScale = 0.72f, rowY = 402;
    bigNumber(b, 83, 370, kScale, faded(kShadow, a));         // its shadow, a touch down-right
    bigNumber(b, 81, 368, kScale, faded(0x10e61000, a));      // the gap, in green
    if (!leading) {
        // Behind the leader: its ghost on the left, Pac-Man chasing in from the right.
        constexpr float ghostX = 35, pacRest = 150;
        const float pacX = pacRest + (1 - a / 128) * 28;  // slides in as it fades in
        const uint32_t red = faded(0xd0281800, a);
        spot(HudArt::kWhite, ghostX + 18, rowY - 1.5f, pacX - ghostX - 30, 3, red);  // the arrow's shaft
        for (int k = 0; k < 4; ++k) spot(HudArt::kWhite, ghostX + 14 + float(k), rowY - 1.5f - float(k), 2, 3 + float(k) * 2, red);  // its head, left-pointing
        ghostOne(ghostX, rowY, 1.0f, faded(0x2850d800, a), frame, 0);
        pacman(pacX, rowY, 1.0f, faded(0xf0d82000, a), chomp, true);
    } else {
        // Leading: Pac-Man ahead, the pack streaming behind on a yellow dotted line.
        static const uint32_t pack[4] = {0xea101c00, 0x00a9cb00, 0xcc851200, 0xf0a0d000};
        for (int d = 0; d < 3; ++d) spot(HudArt::kWhite, 44 + float(d) * 8, rowY - 1, 3, 3, faded(0xf0d82000, a));  // the dots
        pacman(26, rowY, 1.0f, faded(0xf0d82000, a), chomp, false);
        for (int i = 0; i < 4; ++i) ghostOne(72 + float(i) * 26, rowY, 0.95f, faded(pack[i], a), frame + i * 4, 0);
    }
    text(16, 120, 420, name, faded(art_.colour(kWhite), a));
}

// ---- What comes and goes ----

void Hud::sector(const Sector& s, int frame) {
    if (!ready() || frame < 0 || frame >= kSectorFrames) return;
    side(Left);
    if (frame < 120) {
        // A spot flares up, and the words follow.
        const float glow = frame < 24 ? ease(frame, 24, 230) : frame < 40 ? lerp(230, 127, float(frame - 24) / 16) : inAndOut(frame, 1, 90, 120, 127), words = frame < 40 ? 0 : inAndOut(frame - 40, 30, 50, 80, 127);
        quad(Renderer::kArt, 25, 403, 28, 28, 84, 182, 28, 28, faded(0x40404000, glow));
        if (words > 0) {
            text(16, 54, 409, "SECTOR TIME INFORMATION", faded(0x6e6b6900, words));
            line(50, 374, 425, faded(0x5e0f0400, words), faded(0x5e0f0400, words));
        }
        return;
    }
    const float a = inAndOut(frame - 120, 30, 210, 240, 128);
    spot(HudArt::kPanel, -1, 343, 384, 104, faded(0x60606000, a / 2));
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
