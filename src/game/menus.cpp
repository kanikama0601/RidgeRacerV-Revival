#include "game/menus.h"

#include <algorithm>
#include <cmath>
#include <cstdio>

#include "data/bytes.h"

namespace rrv {
namespace {
// Addresses of the executable's words and tables.
constexpr uint32_t kTitle = 0x32c218, kMainMenu = 0x32c228, kTicker = 0x32bdb8;
constexpr int kTickerLines = 20, kTickerStride = 56;
constexpr uint32_t kAdvances = 0x305b90;      // each font's steps, 96 to a font, by its number mod 12
constexpr uint32_t kGlyphSteps = 0x306130;    // the information's first 95 letters'; the rest are 16
constexpr uint32_t kLogoSteps = 0x307ed0;     // the team's name's letters', as floats, from ' '
constexpr uint32_t kTeamColours = 0x3043f8;   // a new team's colours: four of red, green, blue
constexpr uint32_t kDistanceWord = 0x32b6a0, kKm = 0x332990;
constexpr uint32_t kGuideWords[3] = {0x32ec40, 0x32ec88, 0x32ecb0};
// Entries of R5.ALL: the table of colours (after a head of 32), the moving pictures of the
// choices, the team's name's letters, the information's messages.
constexpr int kColourFile = 510, kClipFile = 682, kLogoFile = 511, kMessageFile = 526;
constexpr int kFirstClip = 3;  // of 682's parts: those before are how it is sent
constexpr int kPictureW = 640, kPictureH = 160;

// The original gives its colours as the GS takes them, alpha first; here red is first.
constexpr uint32_t gs(uint32_t abgr) { return (abgr & 0xff) << 24 | (abgr >> 8 & 0xff) << 16 | (abgr >> 16 & 0xff) << 8 | abgr >> 24; }
constexpr uint32_t kWhite = gs(0x8079797a), kBlack = gs(0x80000000), kOrange = gs(0x80005980), kPlate = gs(0x40000000), kDot = gs(0x60000000),
                   kGreen = gs(0x80007300), kGrey = gs(0x80808080);
constexpr uint32_t kOff = 0x7a797938, kOffShadow = 0x00000038;  // here: what cannot be chosen

// The words at the foot of the main menu run up two eighths of a row each frame, a line
// every 104, and come in and go out over these heights.
constexpr int kTickerFrom = 3576, kTickerLine = 104, kTickerTop = 3448, kTickerFull = 3200, kTickerFullTo = 2784, kTickerGone = 2688;
int tickerAlpha(int y) {
    static const uint8_t kOut[12] = {0x08, 0x11, 0x1a, 0x23, 0x2c, 0x35, 0x3e, 0x46, 0x4e, 0x54, 0x57, 0x58};
    static const uint8_t kIn[31] = {0x59, 0x58, 0x57, 0x57, 0x55, 0x54, 0x53, 0x50, 0x4e, 0x4b, 0x48, 0x45, 0x42, 0x3e, 0x3b, 0x37,
                                    0x34, 0x30, 0x2c, 0x29, 0x25, 0x22, 0x1e, 0x1a, 0x17, 0x13, 0x0f, 0x0c, 0x08, 0x05, 0x01};
    if (y < kTickerGone || y >= kTickerTop) return 0;
    if (y < kTickerFullTo) return kOut[(y - kTickerGone) / 8];
    if (y < kTickerFull) return 0x59;
    return kIn[(y - kTickerFull) / 8];
}

// A bundle's part `k`: where it starts and how long it is; false if there is no such.
bool part(const std::vector<uint8_t>& d, uint32_t k, size_t& from, size_t& size) {
    const uint32_t count = d.size() >= 4 ? u32(d.data()) : 0;
    if (k >= count || d.size() < 8 + 4 * size_t(count)) return false;
    from = u32(&d[4 + 4 * k]);
    const size_t to = k + 1 < count ? u32(&d[8 + 4 * k]) : d.size();
    if (from > to || to > d.size()) return false;
    size = to - from;
    return true;
}
}  // namespace

bool Menus::load(Disc& disc) {
    Page page;
    if (!art_.load(disc, page)) return false;
    advances_ = disc.table(kAdvances);
    glyphSteps_ = disc.table(kGlyphSteps);
    logoSteps_ = disc.table(kLogoSteps);
    const uint8_t* team = disc.table(kTeamColours);
    if (!advances_ || !glyphSteps_ || !logoSteps_ || !disc.table(kLogoSteps - 128) || !team) return false;
    if (!disc.load(kColourFile, colours_) || colours_.size() < 32 + 256 * 4) return false;
    if (!disc.load(kClipFile, clips_) || !disc.load(kLogoFile, logoFont_) || !disc.load(kMessageFile, messages_)) return false;
    // The three lines take a new team's first colour, its second, then its first, each 30
    // brighter.
    teamColours_.clear();
    for (int i : {0, 1, 0}) {
        const uint8_t* c = team + 3 * i;
        teamColours_.push_back(uint32_t(c[0] + 30) << 24 | uint32_t(c[1] + 30) << 16 | uint32_t(c[2] + 30) << 8 | 0x80);
    }
    for (int i = 0; i < 3; ++i) guideWords_[i] = disc.text(kGuideWords[i]);
    distanceWord_ = disc.text(kDistanceWord);
    kmWord_ = disc.text(kKm);
    title_ = disc.text(kTitle);
    mainMenu_ = disc.text(kMainMenu);
    ticker_.clear();
    for (int i = 0; i < kTickerLines; ++i) ticker_.push_back(disc.text(kTicker + uint32_t(i * kTickerStride)));
    // Where the original ends the two plates, past the end of their words.
    titleEnd_ = 257 - 20 - art_.width(2, title_.c_str());
    labelEnd_ = 193 - 90 - art_.width(6, mainMenu_.c_str());
    r_.setHudPage(Renderer::kMenu, page);
    picture_ = {kPictureW, kPictureH, false, std::vector<uint32_t>(size_t(kPictureW) * kPictureH)};
    r_.setHudPage(Renderer::kMenuPicture, picture_);
    pictureClip_ = pictureFrame_ = -1;
    resetPanel();
    return true;
}

void Menus::resetPanel() {
    infoMessage_ = -1;
    guideWanted_ = guideShown_ = 0;
    guideStep_ = 9;
}

// ---- On the original's 640 by 448 screen, which filled a 4:3 one ----

void Menus::side(Side s) {
    scaleY_ = float(r_.height()) / 448;
    scaleX_ = float(r_.height()) * (4 / 3.f) / 640;
    const float spare = float(r_.width()) - 640 * scaleX_;
    x_ = s == Left ? 0 : s == Right ? spare : spare / 2;
}

void Menus::quad(Renderer::HudPage page, float x, float y, float w, float h, float u, float v, float uw, float vh, float pw, float ph, uint32_t colour) {
    const float x0 = x_ + x * scaleX_, y0 = y * scaleY_, x1 = x0 + w * scaleX_, y1 = y0 + h * scaleY_;
    auto corner = [&](bool right, bool low) {
        return Renderer::HudCorner{right ? x1 : x0, low ? y1 : y0, (right ? u + uw : u) / pw, (low ? v + vh : v) / ph, colour,
                                   {(u + 0.5f) / pw, (v + 0.5f) / ph, (u + uw - 0.5f) / pw, (v + vh - 0.5f) / ph}};
    };
    const Renderer::HudCorner a = corner(false, false), b = corner(true, false), c = corner(false, true), d = corner(true, true);
    const Renderer::HudCorner all[6] = {a, b, c, c, b, d};
    r_.hudTriangles(page, all, 6);
}

void Menus::across(Renderer::HudPage page, float x, float y, float w, float h, float u, float v, float pw, float ph, uint32_t colour) {
    const float left = screenLeft(), right = screenRight();
    if (x > left) quad(page, left, y, x - left, h, u, v, 1, h, pw, ph, colour);
    quad(page, x, y, w, h, u, v, w, h, pw, ph, colour);
    if (x + w < right) quad(page, x + w, y, right - x - w, h, u + w - 1, v, 1, h, pw, ph, colour);
}

float Menus::screenRight() const { return (float(r_.width()) - x_) / scaleX_; }

// The original puts a sprite a row and a column before the place it is given.
void Menus::sprite(int id, float x, float y, uint32_t colour, float w) {
    const MenuArt::Sprite& s = art_.sprite(id);
    const float uw = w < 0 ? float(s.w) : std::min(w, float(s.w));
    quad(x + float(s.x) - 1, y + float(s.y) - 1, uw, float(s.h), float(s.u), float(s.v), uw, float(s.h), colour);
}

float Menus::text(int font, float x, float y, const std::string& s, uint32_t colour) {
    const MenuArt::Font& f = art_.font(font);
    const float from = x;
    for (char ch : s) {
        const int g = uint8_t(ch) - 32;
        if (g < 0 || g > 95) continue;
        if (g) quad(x, y, float(f.w), float(f.h), float(f.u + g % f.columns * f.w), float(f.v + g / f.columns * f.h), float(f.w), float(f.h), colour);
        x += f.advance[g];
    }
    return x - from;
}

int Menus::width(int font, const std::string& s) const {
    const int8_t* step = reinterpret_cast<const int8_t*>(advances_ + size_t(font % 12) * 96);
    int w = 0;
    for (char ch : s)
        if (uint8_t(ch) >= 32 && uint8_t(ch) < 128) w += step[uint8_t(ch) - 32];
    return w;
}

void Menus::triangle(const float* xy, const uint32_t* colours) {
    Renderer::HudCorner c[3];
    const float u = art_.whiteU, v = art_.whiteV;
    for (int i = 0; i < 3; ++i) c[i] = {x_ + xy[2 * i] * scaleX_, xy[2 * i + 1] * scaleY_, u, v, colours[i], {u, v, u, v}};
    r_.hudTriangles(Renderer::kMenu, c, 3);
}

// A line of the original's, which the GS draws on its rows of two (it draws a field), to
// its end and not on it.
void Menus::line(float x0, float y0, float x1, float y1, uint32_t c0, uint32_t c1) {
    float ax, ay, bx, by;
    if (y0 == y1) {
        ax = std::min(x0, x1), bx = std::max(x0, x1);
        ay = float(int(y0) & ~1), by = ay + 2;
    } else {
        ax = x0, bx = x0 + 1;
        ay = float(int(std::min(y0, y1)) & ~1), by = float((int(std::max(y0, y1)) - 1) & ~1) + 2;
    }
    const bool along = y0 == y1;
    const uint32_t first = along && x1 < x0 ? c1 : c0, last = along && x1 < x0 ? c0 : c1;
    const float a[6] = {ax, ay, bx, ay, ax, by}, b[6] = {ax, by, bx, ay, bx, by};
    const uint32_t ca[3] = {first, along ? last : first, first}, cb[3] = {first, along ? last : first, along ? last : first};
    triangle(a, ca);
    triangle(b, cb);
}

void Menus::rect(float x, float y, float w, float h, uint32_t colour) {
    const float a[6] = {x, y, x + w, y, x, y + h}, b[6] = {x, y + h, x + w, y, x + w, y + h};
    const uint32_t c[3] = {colour, colour, colour};
    triangle(a, c);
    triangle(b, c);
}

uint32_t Menus::colour(int i) const {
    const uint8_t* c = &colours_[32 + size_t(i) * 4];
    return uint32_t(c[0]) << 24 | uint32_t(c[1]) << 16 | uint32_t(c[2]) << 8 | c[3];
}

// A plate's picture is its rounded start; one longer than it is drawn on with its middle.
void Menus::plate(int body, int end, float x, float y, float to) {
    const MenuArt::Sprite& s = art_.sprite(body);
    const float w = to - x;
    if (w <= float(s.w)) sprite(body, x, y, kPlate, w);
    else {
        const float round = float(s.h);
        sprite(body, x, y, kPlate, round);
        quad(x + round - 1, y + float(s.y) - 1, w - round, float(s.h), float(s.u) + round, float(s.v), float(s.w) - round, float(s.h), kPlate);
    }
    sprite(end, to, y, kPlate);
}

void Menus::quiet(const std::string& s, float x, float y8, int alpha) {
    if (alpha <= 0) return;
    // Drawn three times, an eighth of a row less than a row apart, and its name darker.
    const uint32_t side = uint32_t(std::max(0, alpha - 60)), name = uint32_t(std::max(0, alpha - 21));
    text(5, x, y8 / 8, s, 0x30303000 | uint32_t(alpha));
    for (float d : {6.f, -6.f}) text(5, x, (y8 + d) / 8, s, 0x30303000 | side);
    if (s.empty() || s[0] != '[') return;
    const std::string first = s.substr(0, s.find(']') + 1);
    for (float d : {6.f, -6.f}) text(5, x, (y8 + d) / 8, first, 0x1c1c1c00 | name);
}

void Menus::backdrop() {
    // The original's moving picture behind the menus is not drawn here.
    r_.rect(0, 0, float(r_.width()), float(r_.height()), 0x808080ff);
}

void Menus::header(const std::string& label) {
    side(Left);
    const float titleTo = 20 + art_.width(2, title_.c_str()) + titleEnd_, labelTo = 90 + art_.width(6, label.c_str()) + labelEnd_;
    plate(83, 87, 78, 36, labelTo);
    text(6, 90, 40, label, kGreen);
    plate(85, 89, 8, 10, titleTo);
    text(2, 20, 13, title_, kWhite);
    text(2, 20, 13, title_.substr(0, 1), kOrange);
}

// ---- The main menu, in the original's order of drawing ----

void Menus::top(int frame, int chosen) {
    if (!ready()) return;
    backdrop();
    side(Right);
    const float chosenY = float(128 + 60 * chosen);
    sprite(164, 528, chosenY, kBlack);
    for (int i = kTopItems - 1; i >= 0; --i) {
        const float y = float(128 + 60 * i);
        sprite(163, 528, y, i == chosen ? kOrange : kBlack);
        if (i == chosen) {
            sprite(151 + i, 2, y + 24, kBlack);
            sprite(151 + i, 0, y + 22, kWhite);
        } else {
            sprite(157 + i, 502, y + 27, kBlack);
            sprite(157 + i, 500, y + 25, kWhite);
        }
    }
    header(mainMenu_);
    // When the last line has gone the first comes again (an assumption: the original was not
    // watched that long).
    const int period = (kTickerLines * kTickerLine + kTickerFrom - kTickerGone) / 2, at = frame % period;
    for (int i = kTickerLines - 1; i >= 0; --i) {
        const int y = kTickerFrom + kTickerLine * i - 2 * at;
        quiet(ticker_[size_t(i)], 14, float(y), tickerAlpha(y));
    }
    side(Right);
    sprite(162, 544, 82, kDot);
    sprite(162, 544, 25, kDot);
    sprite(165, 484, 64, kBlack);
    sprite(165, 482, 62, kWhite);
}

// ---- The choice of mode ----

// The original's tiles fill its screen, ten across and eight down, each one of four turned
// on a step every two frames. Here they go on past its sides to fill a wider screen.
void Menus::tiles(int frame) {
    const float left = screenLeft(), right = screenRight();
    for (int c = int(std::floor(left / 64)); c * 64 < right; ++c)
        for (int r = 0; r < 8; ++r) {
            const int k = ((frame / 2 + c * 10 + r) % 4 + 4) % 4;
            sprite(116 + k, float(c * 64), float(r * 64), kGrey);
        }
}

// One frame of a choice's moving picture: runs of (index, more) bytes, then the palette's
// 1024 bytes the same way, its colours in the GS's order of a palette.
void Menus::picture(int clip, int frame, bool swap) {
    if (clip != pictureClip_ || frame != pictureFrame_ || swap != pictureSwap_) {
        pictureClip_ = clip;
        pictureFrame_ = frame;
        pictureSwap_ = swap;
        size_t from = 0, size = 0;
        if (!part(clips_, uint32_t(kFirstClip + clip), from, size) || size < 8) return;
        const uint8_t* e = &clips_[from];
        if (frame < 0 || uint32_t(frame) >= u32(e) || size < 8 + 4 * size_t(frame)) return;
        size_t at = u32(e + 4 + 4 * size_t(frame));
        std::vector<uint8_t> index(size_t(kPictureW) * kPictureH), palette(1024);
        for (std::vector<uint8_t>* to : {&index, &palette}) {
            for (size_t i = 0; i < to->size();) {
                if (at + 2 > size) return;
                const uint8_t v = e[at];
                const size_t n = size_t(e[at + 1]) + 1;
                at += 2;
                std::fill_n(to->begin() + std::ptrdiff_t(i), std::min(n, to->size() - i), v);
                i += n;
            }
        }
        if (swap)
            for (size_t i = 0; i < 1024; i += 4) std::swap(palette[i], palette[i + 1]);
        for (size_t i = 0; i < index.size(); ++i) {
            const int k = index[i], c = ((k & 0xe7) | (k & 8) << 1 | (k & 16) >> 1) * 4;
            const uint32_t a = palette[size_t(c + 3)] >= 0x80 ? 255 : palette[size_t(c + 3)] * 2u;
            auto part = [&](int j) { return (palette[size_t(c + j)] * a + 127) / 255; };
            picture_.px[i] = part(0) | part(1) << 8 | part(2) << 16 | a << 24;
        }
        r_.updateHudPage(Renderer::kMenuPicture, picture_);
    }
    across(Renderer::kMenuPicture, -1, 111, kPictureW, kPictureH, 0, 0, kPictureW, kPictureH, kGrey);
}

// A flat triangle pointing up, down, left or right from `x`, `y`.
void Menus::arrow(float x, float y, float size, int dir, uint32_t c) {
    float p[6];
    if (dir == 0 || dir == 1) {
        const float tip = 5 * size / 6;
        p[0] = x, p[1] = dir == 0 ? y - tip : y + tip, p[2] = x - size / 2, p[3] = y, p[4] = x + size / 2, p[5] = y;
    } else {
        p[0] = dir == 2 ? x - size : x + size, p[1] = y, p[2] = x, p[3] = y - size / 2, p[4] = x, p[5] = y + size / 2;
    }
    const uint32_t cs[3] = {c, c, c};
    triangle(p, cs);
}

// The team's name, in letters of flat strips, centred on `x`. The original measures it from
// its second letter to past its end, with what lies before the table for that end.
void Menus::logo(const std::string& name, float x, float y, float scale) {
    if (name.empty()) return;
    auto step = [&](int c) { return f32(logoSteps_ + 4 * (int8_t(uint8_t(c) - 33) + 1)); };
    float w = 0;
    for (size_t i = 1; i <= name.size(); ++i) w += (step(i < name.size() ? name[i] : 0) + 90) * scale * 0.0625f;
    x += -w * 0.5f;
    const uint32_t count = logoFont_.size() >= 4 ? u32(logoFont_.data()) : 0;
    for (size_t i = 0; i < name.size(); ++i) {
        const int g = int(uint8_t(name[i])) - 33;
        if (g >= 0 && uint32_t(g) < count && logoFont_.size() >= 8 + 4 * size_t(g)) {
            size_t at = u32(&logoFont_[4 + 4 * size_t(g)]);
            const int strips = at + 4 <= logoFont_.size() ? u16(&logoFont_[at]) : 0;
            at += 4;
            for (int s = 0; s < strips && at + 4 <= logoFont_.size(); ++s) {
                const uint32_t n = u32(&logoFont_[at]);
                at += 4;
                if (at + 8 * size_t(n) > logoFont_.size()) return;
                // A strip: each corner after the second makes a triangle with the two before.
                float p[6] = {};
                uint32_t c[3] = {};
                for (uint32_t k = 0; k < n; ++k, at += 8) {
                    std::rotate(p, p + 2, p + 6);
                    std::rotate(c, c + 1, c + 3);
                    p[4] = x + float(s16(&logoFont_[at])) / 16 * scale;
                    p[5] = y + float(s16(&logoFont_[at + 2])) / 16 * 0.92f * scale;
                    c[2] = colour(u16(&logoFont_[at + 6]) + 0xb3);
                    if (k >= 2) triangle(p, c);
                }
            }
        }
        if (i + 1 < name.size()) x += (step(name[i]) + step(name[i + 1]) + 180) * scale * 0.03125f;
    }
}

// The team above: its number and name, its colours, how far it has driven.
void Menus::team(const Team& t) {
    const float scale = 0.535f;
    float w = 0;
    for (size_t i = 1; i <= t.name.size(); ++i) w += (f32(logoSteps_ + 4 * (int8_t(uint8_t(i < t.name.size() ? t.name[i] : 0) - 33) + 1)) + 90) * scale * 0.0625f;
    const float nameX = t.name.empty() ? 366 : 366 - w * 0.5f;
    const uint32_t km = t.metres / 1000;
    char b[64];
    if (km / 1000 == 0) std::snprintf(b, sizeof b, "%u", km);
    else if (km / 1000000 == 0) std::snprintf(b, sizeof b, "%u,%03u", km / 1000, km % 1000);
    else std::snprintf(b, sizeof b, "%u,%03u,%03u", km / 1000000, km / 1000 % 1000, km % 1000);
    const std::string distance = distanceWord_ + b + kmWord_;
    // It is placed by the steps of a font other than its own.
    text(5, float(620 - width(4, distance)), 54, distance, colour(251));
    line(190, 50, 553, 50, teamColours_[2], 0);
    line(141, 46, 513, 46, teamColours_[1], 0);
    line(164, 42, 533, 42, teamColours_[0], 0);
    std::snprintf(b, sizeof b, "no.%02d", t.number);
    text(1, float(int(nameX) - 108), 21, b, colour(251));
    logo(t.name, 366, 36, scale);
}

// The information: a message of the first of bundle 526's tables, typed out a little more
// each frame, each letter drawn three times a row apart and coming in over sixteen letters.
void Menus::info(int message) {
    size_t from = 0, size = 0;
    if (!part(messages_, 0, from, size) || size < 4) return;
    const uint8_t* table = &messages_[from];
    if (message >= int(u16(table))) message = 0;
    if (message != infoMessage_) {
        infoMessage_ = message;
        infoShown_ = 0;
        infoSpeed_ = 11;
    }
    if (size < 8 + 4 * size_t(message)) return;
    size_t at = u32(table + 4 + 4 * size_t(message));
    const int shown = infoShown_ >> 4;
    int x = 80, y = 377;
    for (int i = 0; at + 2 <= size; ++at, ++at) {
        const int c = u16(table + at);
        if (c == 1 || x >= 497) { x = 80; y += 17; }
        if (c >= 64) {
            const int g = c - 64, ahead = shown - i;
            const int alpha = ahead >= 16 ? 0x7f : (ahead * 8) & 0xff;
            if (g / MenuArt::kGlyphColumns < art_.glyphRows) {
                const float u = float(art_.glyphU + g % MenuArt::kGlyphColumns * MenuArt::kGlyph), v = float(art_.glyphV + g / MenuArt::kGlyphColumns * MenuArt::kGlyph);
                int d = -1;
                for (int part : {35, 75, 35}) {
                    quad(float(x), float(y + d++), 16, 16, u, v, 16, 16, uint32_t(int8_t(alpha) * part / 100) & 0xff);
                }
            }
            x += g < 95 ? u16(glyphSteps_ + 2 * size_t(g)) : 16;
        } else if (c >= 2 && c <= 11) infoSpeed_ = 4 * c - 3;
        else if (c == 12) infoSpeed_ *= 2;
        else if (c == 13) infoSpeed_ >>= 1;
        else if (c == 14) infoSpeed_ += 2;
        else if (c == 15) infoSpeed_ -= 2;
        if (c == 0 || c == 37 || ++i >= shown) break;
    }
    if (infoShown_ <= 0xea5f) infoShown_ = (infoShown_ + infoSpeed_) & 0xffff;
}

// The buttons' words under the panel. When they change the old fade out and the new in, a
// sixteenth of the way each frame.
void Menus::guide(int kind) {
    if (kind != guideWanted_) { guideWanted_ = kind; guideStep_ = -8; }
    const bool changing = guideStep_ <= 8;
    const int a = changing ? std::abs(guideStep_) << 4 : 0x80;
    if (changing && guideStep_ == 0) guideShown_ = guideWanted_;
    buttons(guideShown_, uint32_t(0x18181800) | uint32_t(a), uint32_t(a));
    if (changing) ++guideStep_;
}

void Menus::buttons(int kind, uint32_t c, uint32_t lines) {
    auto bar = [&](float x) { line(x + 1, 419, x + 1, 433, lines, lines); line(x, 419, x, 433, lines, lines); };
    auto ok = [&](float x) { text(15, x + 16, 421, guideWords_[1], c); sprite(77, x, 420, c); };
    if (kind == 1) {
        text(15, 366, 421, guideWords_[2], c);
        sprite(79, 350, 420, c);
        bar(340);
        ok(216);
        bar(206);
        text(15, 136, 421, guideWords_[0], c);
        sprite(72, 116, 420, c);
        sprite(75, 101, 420, c);
        sprite(71, 86, 420, c);
    } else if (kind == 11) {
        ok(86);
    }
}

// Drawn from the bottom up, the reverse of the original's order of calls. On a wider screen
// what is centred stays in the middle; the background, the band of the picture and the panel
// reach out to the sides, and the arrows keep their distance from them.
void Menus::modes(const Modes& m, const Team& t) {
    if (!ready()) return;
    side(Centre);
    const float left = screenLeft(), right = screenRight(), wide = right - left;
    // Behind: the tiles, darkened and lined. Here these reach past the original's sides.
    tiles(m.frame);
    rect(left, 0, wide, 448, colour(129));
    for (int y = 444; y >= 0; y -= 4) line(left, float(y), left + wide, float(y), colour(128), colour(128));
    rect(left, 0, wide, 448, colour(135));
    line(left, 271, left + wide, 271, colour(246), colour(246));
    line(left, 109, left + wide, 109, colour(246), colour(246));
    picture(m.clip, m.counter / 2, m.swap);
    auto centred = [&](int font, float y, const std::string& s) { text(font, float(320 - width(font, s) / 2), y, s, colour(251)); };
    centred(5, 322, m.notes[1]);
    centred(5, 308, m.notes[0]);
    centred(7, 288, "\"" + m.name + "\"");
    line(128, 103, 512, 103, colour(243), colour(243));
    centred(1, 86, m.title);
    arrow(right - 640 + 567, 194, 28, 3, kBlack);
    arrow(left + 86, 194, 28, 2, kBlack);
    if (m.fade > 0) rect(left, 0, wide, 448, uint32_t(m.fade));
    // Above that fade: the panel with its buttons, its words, and the team.
    const MenuArt::Sprite& panel = art_.sprite(27);
    across(Renderer::kMenu, float(panel.x - 1), float(panel.y - 1), float(panel.w), float(panel.h), float(panel.u), float(panel.v), MenuArt::kW, MenuArt::kH, kGrey);
    guide(1);
    info(m.info);
    team(t);
}

// ---- Laid out here ----

void Menus::list(const std::string& label, const std::vector<Item>& items, int chosen, const std::string& note) {
    if (!ready()) return;
    backdrop();
    header(label);
    side(Left);
    for (size_t i = 0; i < items.size(); ++i) {
        const Item& it = items[i];
        const float y = float(96 + 36 * int(i));
        const bool on = int(i) == chosen;
        sprite(162, 26, y - 4, on ? kOrange : kDot);
        text(2, 74, y + 2, it.name, it.enabled ? kBlack : kOffShadow);
        text(2, 72, y, it.name, !it.enabled ? kOff : on ? kOrange : kWhite);
        if (it.value.empty()) continue;
        text(2, 362, y + 2, it.value, kBlack);
        text(2, 360, y, it.value, on ? kOrange : kWhite);
    }
    quiet(note, 14, 3240, 0x59);
}

void Menus::message(const std::string& label, const std::string& s) {
    if (!ready()) return;
    backdrop();
    header(label);
    side(Centre);
    const float x = 320 - art_.width(6, s.c_str()) / 2;
    text(6, x + 2, 218, s, kBlack);
    text(6, x, 216, s, kWhite);
}

}  // namespace rrv
