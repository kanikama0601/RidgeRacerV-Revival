#include "game/menus.h"

#include <algorithm>

namespace rrv {
namespace {
// Addresses of the executable's words.
constexpr uint32_t kTitle = 0x32c218, kMainMenu = 0x32c228, kTicker = 0x32bdb8;
constexpr int kTickerLines = 20, kTickerStride = 56;

// The original gives its colours as the GS takes them, alpha first; here red is first.
constexpr uint32_t gs(uint32_t abgr) { return (abgr & 0xff) << 24 | (abgr >> 8 & 0xff) << 16 | (abgr >> 16 & 0xff) << 8 | abgr >> 24; }
constexpr uint32_t kWhite = gs(0x8079797a), kBlack = gs(0x80000000), kOrange = gs(0x80005980), kPlate = gs(0x40000000), kDot = gs(0x60000000),
                   kGreen = gs(0x80007300);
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
}  // namespace

bool Menus::load(Disc& disc) {
    Page page;
    if (!art_.load(disc, page)) return false;
    title_ = disc.text(kTitle);
    mainMenu_ = disc.text(kMainMenu);
    ticker_.clear();
    for (int i = 0; i < kTickerLines; ++i) ticker_.push_back(disc.text(kTicker + uint32_t(i * kTickerStride)));
    // Where the original ends the two plates, past the end of their words.
    titleEnd_ = 257 - 20 - art_.width(2, title_.c_str());
    labelEnd_ = 193 - 90 - art_.width(6, mainMenu_.c_str());
    r_.setHudPage(Renderer::kMenu, page);
    return true;
}

// ---- On the original's 640 by 448 screen, which filled a 4:3 one ----

void Menus::side(Side s) {
    scaleY_ = float(r_.height()) / 448;
    scaleX_ = float(r_.height()) * (4 / 3.f) / 640;
    const float spare = float(r_.width()) - 640 * scaleX_;
    x_ = s == Left ? 0 : s == Right ? spare : spare / 2;
}

void Menus::quad(float x, float y, float w, float h, float u, float v, float uw, float vh, uint32_t colour) {
    const float pw = MenuArt::kW, ph = MenuArt::kH;
    const float x0 = x_ + x * scaleX_, y0 = y * scaleY_, x1 = x0 + w * scaleX_, y1 = y0 + h * scaleY_;
    auto corner = [&](bool right, bool low) {
        return Renderer::HudCorner{right ? x1 : x0, low ? y1 : y0, (right ? u + uw : u) / pw, (low ? v + vh : v) / ph, colour,
                                   {(u + 0.5f) / pw, (v + 0.5f) / ph, (u + uw - 0.5f) / pw, (v + vh - 0.5f) / ph}};
    };
    const Renderer::HudCorner a = corner(false, false), b = corner(true, false), c = corner(false, true), d = corner(true, true);
    const Renderer::HudCorner all[6] = {a, b, c, c, b, d};
    r_.hudTriangles(Renderer::kMenu, all, 6);
}

void Menus::sprite(int id, float x, float y, uint32_t colour, float w) {
    const MenuArt::Sprite& s = art_.sprite(id);
    const float uw = w < 0 ? float(s.w) : std::min(w, float(s.w));
    quad(x + float(s.x), y + float(s.y), uw, float(s.h), float(s.u), float(s.v), uw, float(s.h), colour);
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

// A plate's picture is its rounded start; one longer than it is drawn on with its middle.
void Menus::plate(int body, int end, float x, float y, float to) {
    const MenuArt::Sprite& s = art_.sprite(body);
    const float w = to - x;
    if (w <= float(s.w)) sprite(body, x, y, kPlate, w);
    else {
        const float round = float(s.h);
        sprite(body, x, y, kPlate, round);
        quad(x + round, y + float(s.y), w - round, float(s.h), float(s.u) + round, float(s.v), float(s.w) - round, float(s.h), kPlate);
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

void Menus::top(int frame, int chosen, const bool enabled[kTopItems]) {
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
            sprite(157 + i, 502, y + 27, enabled[i] ? kBlack : kOffShadow);
            sprite(157 + i, 500, y + 25, enabled[i] ? kWhite : kOff);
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
