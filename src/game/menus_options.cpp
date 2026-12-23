// OPTION's screens and RIDGE CITY FM's, drawn in the original's order of calls: the first
// of them is the uppermost.
#include <algorithm>
#include <cstdio>

#include "game/ease.h"
#include "game/menus.h"
#include "game/menutext.h"

namespace rrv {
namespace {
constexpr int kOptionMessages = 8;  // the part of bundle 526 these take (0x1e2ef48)
constexpr int kListTop = 38, kListStep = 44;
}  // namespace

const char* const Menus::kOptionNames[kOptionItems] = {"CONTROLLER", "SOUND SETUP", "BRIGHTNESS", "MUSIC PLAYER", "REPLAY", "EXIT"};

// F_2902f8: the list, or its one item taken up to the top as the others go.
void Menus::optionList(const Options& o) {
    const float left = screenLeft(), right = screenRight();
    const int t = o.count, out = t - 100, c = o.at;
    const int up = f2i(ease(out, 30, float(-c * kListStep)));
    const float y = float(c * kListStep + up);
    text(0, 14, 15, "OPTION", colour(243));
    for (int k = 0; k < kOptionItems; ++k) {
        const int shade = o.off[k] ? 247 : 251;
        if (k == c) say(2, 48, y + kListTop, kOptionNames[k], shade, 0);
        else if (t < 130) say(2, 48, float(kListTop + k * kListStep), kOptionNames[k], shade, f2i(ease(out, 30, 127)));
    }
    const uint32_t rule = less(colour(243), f2i(127 - ease(t, 30, 127)));
    const float to = left + ease(t, 30, right - left);
    line(left, y + 32, to, y + 32, rule, rule);
    line(left, y + 57, to, y + 57, rule, rule);
    const float from = float(width(2, kOptionNames[c]) + 60), end = from + float(f2i(ease(out, 30, 612 - from)));
    const uint32_t along = less(colour(243), f2i(127 - ease(out, 30, 127)));
    line(from, y + 44, end, y + 44, along, along);
    const uint32_t mark = 0x80808000u | uint32_t(f2i(ease(t, 30, 127)));
    sprite(52, 0, y + 32, mark);
    sprite(53, end - 1, y + 32, mark);
}

// F_25bb10: a level's squares.
void Menus::blocks(int n, float x, float y, uint32_t c) {
    for (int k = 0; k < n; ++k) rect(x + float(18 * k), y, 14, 14, c);
}

// F_291050, with a row more for the race's song.
void Menus::optionSound(const Options& o) {
    static const char* const kRows[3] = {"BGM", "SE", "VOICE"};
    const float left = screenLeft(), right = screenRight();
    const int away = f2i(127 - ease(o.rowCount, 18, 127));
    const uint32_t plain = colour(251), rule = colour(243);
    for (int k = 0; k < 3; ++k) {
        const float y = float(140 + 25 * k);
        const bool on = o.row == k;
        if (on) say(7, 151, y, kRows[k], 248, away);
        blocks(o.volume[k], 225, y - 3, colour(on ? 240 : 243));
        sprite(136, 123, y - 2, less(plain, on ? f2i(64 - ease(o.rowCount, 18, 63)) : 64));
        text(7, 151, y, kRows[k], plain);
    }
    if (o.row == 3) say(7, 144, 250, "OUTPUT", 248, away);
    text(7, 144, 250, "OUTPUT", plain);
    say(7, 262, 250, "STEREO", 251, o.mono ? 64 : 1);
    say(7, 377, 250, "MONO", 251, o.mono ? 1 : 64);
    if (o.row == 4) say(7, 144, 283, "RACE MUSIC", 248, away);
    text(7, 144, 283, "RACE MUSIC", plain);
    text(7, 300, 283, o.song, colour(o.row == 4 ? 240 : 251));
    sprite(95, 219, 214, plain);
    line(230, 220, 444, 220, rule, rule);
    sprite(135, 442, 217, plain);
    for (int y : {120, 239, 272, 305}) line(left, float(y), right, float(y), rule, rule);
    text(7, 470, 215, "MAX", plain);
}

// F_291888: marks darker and darker to either side of the middle; under them, the level.
void Menus::optionBright(const Options& o) {
    static const uint32_t kStep[4] = {0x60606080, 0x30303080, 0x18181880, 0x0c0c0c80};
    sprite(49, 250, 135, kStep[0]);
    for (int k = 0; k < 3; ++k) {
        sprite(49, float(322 + 72 * k), 135, kStep[k + 1]);
        sprite(49, float(178 - 72 * k), 135, kStep[k + 1]);
    }
    for (int id : {50, 51}) {
        const float y = id == 50 ? 93 : 298;
        sprite(id, 300, y, 0x48484880);
        for (int k = 0; k < 4; ++k) {
            sprite(id, float(362 + 62 * k), y, kStep[k]);
            sprite(id, float(238 - 62 * k), y, kStep[k]);
        }
    }
    for (int k = 0; k <= Settings::kBrightMost; ++k)
        rect(float(222 + 18 * k), k == Settings::kBrightPlain ? 70 : 74, 14, k == Settings::kBrightPlain ? 14 : 10, colour(k <= o.brightness ? 240 : 245));
}

// This port's own, in SOUND SETUP's manner: a pad's buttons.
void Menus::optionPad(const Options& o) {
    const float left = screenLeft(), right = screenRight();
    const int away = f2i(127 - ease(o.rowCount, 18, 127));
    const uint32_t rule = colour(243);
    for (size_t k = 0; k < o.rows.size(); ++k) {
        const float y = float(92 + 29 * int(k));
        const bool on = o.row == int(k);
        if (on) say(7, 151, y, o.rows[k].name, 248, away);
        text(7, 151, y, o.rows[k].name, colour(251));
        sprite(136, 123, y - 2, less(colour(251), on ? f2i(64 - ease(o.rowCount, 18, 63)) : 64));
        const bool asks = on && o.waiting;
        if (!asks || o.frame % 40 < 28) text(7, 360, y, asks ? "PRESS A BUTTON" : o.rows[k].value, colour(on ? 240 : 251));
    }
    line(left, 78, right, 78, rule, rule);
    line(left, 300, right, 300, rule, rule);
}

// F_291cf8.
void Menus::optionTime(const Options& o) {
    static const char* const kTimes[3] = {"  DAY", "  EVENING", "  NIGHT"};  // 0x32da58
    const std::string item = kTimes[std::clamp(o.time, 0, 2)];
    text(0, 350, 70, "SELECT TIME OF DAY", colour(248));
    vectorText(item, 320 - vectorWidth(item, 1.2f) / 2, 220, 1.2f, colour(243));
    for (int k = 0; k < 2; ++k)
        arrow(k ? 560.f : 80.f, 200, 20, k ? 3 : 2, colour(o.pressed == k && o.rowCount <= 9 ? 240 : 245));
}

void Menus::options(const Options& o) {
    if (!ready()) return;
    side(Centre);
    const float left = screenLeft(), wide = screenRight() - left;
    const uint32_t black = uint32_t(std::clamp(o.fade, 0, 0x80));
    hold();
    if (o.page == Options::kList && o.fade > 0) rect(left, 0, wide, 448, black);
    optionList(o);
    if (o.page != Options::kList && o.fade > 0) rect(left, 0, wide, 448, black);
    switch (o.page) {
    case Options::kPad: optionPad(o); break;
    case Options::kSound: optionSound(o); break;
    case Options::kBright: optionBright(o); break;
    case Options::kTime: optionTime(o); break;
    default: break;
    }
    rect(left, 0, wide, 448, 0x00000080u);
    release();
    newCall();
    panel();
    guide(o.guide);
    info(o.info, kOptionMessages);
    // As the list comes and goes the panel does with it.
    if (o.page == Options::kList && o.leaving) rect(left, 0, wide, 448, black);
}

// ---- RIDGE CITY FM ----

// F_2a50d8.
void Menus::radio(const Radio& r) {
    if (!ready()) return;
    side(Centre);
    const float left = screenLeft(), right = screenRight(), wide = right - left;
    // F_2a44d8: a colour's own hue, solid as far as the words are in.
    auto in = [&](int c, float part, int most) { return (colour(c) & 0xffffff00u) | uint32_t(std::clamp(f2i(part * float(most)), 0, 128)); };
    auto say = [&](int font, float x, float y, const std::string& s, uint32_t face, uint32_t shade) { both(font, x, y, s, face, shade); };
    auto pointer = [&](float x, float y, float size, int dir, uint32_t c) { newCall(); arrow(x, y, size, dir, c); };
    hold();
    if (r.shown) {
        const uint32_t rule = in(137, r.words, 128), face = in(235, r.words, 128), shade = in(246, r.words, 128);
        auto centred = [&](const std::string& s, float y) { say(13, float((640 - width(13, s)) >> 1), y, s, face, shade); };
        line(62, 357, 578, 357, rule, rule);
        char b[32] = "TRACK: --";
        if (r.prog < 0) {
            centred("76.5Mhz RIDGE CITY FM", 368);  // 0x32de18
            centred("\"Music Player\"", 392);
        } else {
            std::snprintf(b, sizeof b, "TRACK: %02d", r.prog + 1);
            if (r.prog == 1) {  // too long for a line
                centred("Takeshi Ueda", 359);
                centred("(THE MADCAPSULEMARKETS)", 375);
            } else {
                centred(r.artist, 368);
            }
            centred("\"" + r.title + "\"", 392);
        }
        say(13, 102, 336, b, face, shade);
        if (r.repeat) say(13, float(566 - width(13, "[ REPEAT ]")), 338, "[ REPEAT ]", face, shade);
        if (r.prog >= 0) {
            // F_2a4a58
            const uint32_t white = in(243, r.words, 128);
            pointer(76, 374, float(12 + r.arrow[0]), 2, white);
            pointer(78, 376, 12, 2, shade);
            pointer(563, 374, float(12 + r.arrow[1]), 3, white);
            pointer(565, 376, 12, 3, shade);
        }
    }
    if (r.help > 0) {
        // F_2a4e68: what the buttons do, their colons in a column. The way out is this port's.
        const uint32_t face = in(235, r.help, 128), shade = in(246, r.help, 96), white = in(243, r.help, 128), black = in(246, r.help, 128);
        const std::string way = "      DIRECTIONAL BUTTON : SELECT";
        const int x = (640 - width(17, way)) >> 1, colon = x + width(17, way.substr(0, way.find(':')));
        say(17, float(x), 275, way, face, shade);
        say(17, float(colon - width(17, "START BUTTON ")), 287, "START BUTTON : REPEAT", face, shade);
        say(17, float(colon - width(17, "O BUTTON ")), 299, "O BUTTON : EXIT", face, shade);
        say(17, float(colon - width(17, "L R BUTTON ")), 311, "L R BUTTON : CHANGE CAR", face, shade);  // and this
        for (int k = 0; k < 2; ++k) {
            pointer(float(x + (k ? 13 : 4)), 280, 8, k ? 3 : 2, white);
            pointer(float(x + (k ? 15 : 6)), 282, 8, k ? 3 : 2, black);
        }
    }
    // The mark by the track, the plate; the station's mark in its four parts (0x311400).
    static const int kHue[6][4] = {{128, 128, 128, 128}, {48, 120, 96, 48}, {128, 0, 0, 96}, {128, 128, 128, 96}, {0, 0, 0, 96}, {128, 128, 128, 96}};
    for (int k = 0; k < 6; ++k) {
        const bool mark = k >= 2;
        const float part = mark ? r.logo : r.words;
        if (part <= 0 || (!mark && !r.shown)) continue;
        const uint32_t c = uint32_t(kHue[k][0]) << 24 | uint32_t(kHue[k][1]) << 16 | uint32_t(kHue[k][2]) << 8 | uint32_t(f2i(part * float(kHue[k][3])));
        sprite(MenuArt::kSecond + 280 + k, 0, k == 5 ? -3 : 0, c);
    }
    if (r.logo > 0) {
        // F_2a4548: every fourth row, from either side in turn.
        const float reach = r.logoOut ? wide - ease(60 - f2i(r.logo * 60), 60, wide) : ease(f2i(r.logo * 60), 60, wide);
        const uint32_t c = 0x00874000u | uint32_t(f2i(r.logo * 51));
        for (int y = 0; y < 448; y += 4) {
            if (y & 7) line(right - reach, float(y), right, float(y), c, c);
            else line(left, float(y), left + reach, float(y), c, c);
        }
    }
    // F_2a42d0: the noise, another of its four tiles every second frame.
    for (int y = 0; y < 448; y += 64)
        for (float x = left; x < right; x += 64)
            sprite(MenuArt::kSecond + 286 + (r.frame >> 1 & 3), x + 1, float(y + 1), 0x80808000u | uint32_t(f2i(r.words * 12)));
    if (r.logo > 0) rect(left, 0, wide, 448, 0x001e5600u | uint32_t(f2i(r.logo * 51)));
    release();
}

}  // namespace rrv
