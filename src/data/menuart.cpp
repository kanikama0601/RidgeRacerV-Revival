#include "data/menuart.h"

#include <algorithm>

#include "data/bytes.h"
#include "data/gsmem.h"

namespace rrv {
namespace {
// Entries of R5.ALL: the plates and fonts, then the main menu's own pictures. Both are
// uploads to the GS as they stand.
constexpr int kFiles[] = {515, 761};
// Addresses in the executable.
constexpr uint32_t kSpriteTable = 0x3044f8, kFontTable = 0x305a20, kAdvances = 0x305b90, kCells = 0x3060d0;
constexpr int kGap = 2;  // between pictures, so that filtering does not reach the next

// Copies part of a texture, with its colours multiplied by how solid they are.
void copy(const GsMem& gs, uint64_t tex0, int u, int v, int w, int h, Page& to, int x, int y) {
    const Sampler from(gs, tex0);
    w = std::min({w, from.w - u, to.w - x});
    h = std::min({h, from.h - v, to.h - y});
    for (int j = 0; j < h; ++j)
        for (int i = 0; i < w; ++i) {
            const uint32_t c = from(uint32_t(u + i), uint32_t(v + j)), a = c >> 24;
            auto part = [&](int k) { return ((c >> k & 255) * a + 127) / 255 << k; };
            to.px[size_t(y + j) * size_t(to.w) + size_t(x + i)] = part(0) | part(8) | part(16) | a << 24;
        }
}
}  // namespace

constexpr int MenuArt::kSprites[];
constexpr int MenuArt::kFonts[];

const MenuArt::Sprite& MenuArt::sprite(int id) const {
    const int* at = std::find(std::begin(kSprites), std::end(kSprites), id);
    return sprites_[at == std::end(kSprites) ? 0 : at - kSprites];
}

const MenuArt::Font& MenuArt::font(int id) const {
    const int* at = std::find(std::begin(kFonts), std::end(kFonts), id);
    return fonts_[at == std::end(kFonts) ? 0 : at - kFonts];
}

float MenuArt::width(int id, const char* s) const {
    const Font& f = font(id);
    float w = 0;
    for (; f.advance && *s; ++s)
        if (uint8_t(*s) >= 32 && uint8_t(*s) < 128) w += f.advance[uint8_t(*s) - 32];
    return w;
}

bool MenuArt::load(Disc& disc, Page& page) {
    ready_ = false;
    const uint8_t* sprites = disc.table(kSpriteTable);
    const uint8_t* fonts = disc.table(kFontTable);
    if (!sprites || !fonts) return false;
    GsMem gs;
    std::vector<uint8_t> d;
    for (int f : kFiles)
        if (!disc.load(f, d) || !gs.upload(d.data(), d.size())) return false;

    // What goes in the page, with where it comes from.
    struct Piece { uint64_t tex0; int u, v, w, h; Sprite* sprite; Font* font; };
    std::vector<Piece> pieces;
    for (size_t i = 0; i < sizeof kFonts / sizeof kFonts[0]; ++i) {
        const uint8_t* p = fonts + size_t(kFonts[i]) * 16;
        const size_t k = size_t(kFonts[i]) % 12;
        auto cell = [&](int what) { return int(u16(disc.table(kCells) + size_t(what) * 32 + k * 2)); };
        Font& f = fonts_[i];
        f = {cell(0), cell(1), cell(2), 0, 0, reinterpret_cast<const int8_t*>(disc.table(kAdvances) + k * 96)};
        if (f.columns < 1 || f.w < 1 || f.h < 1) return false;
        pieces.push_back({u64(p), u16(p + 8), u16(p + 10), f.w * f.columns, (96 + f.columns - 1) / f.columns * f.h, nullptr, &f});
    }
    for (size_t i = 0; i < sizeof kSprites / sizeof kSprites[0]; ++i) {
        const uint8_t* p = sprites + size_t(kSprites[i]) * 24;
        auto at = [&](int k) { return int(int16_t(u16(p + 8 + k * 2))); };
        Sprite& s = sprites_[i];
        s = {at(0), at(1), at(4), at(5), 0, 0};
        if (s.w < 1 || s.h < 1) return false;
        pieces.push_back({u64(p), at(2), at(3), s.w, s.h, &s, nullptr});
    }

    // Rows, tallest first.
    page = {kW, kH, false, std::vector<uint32_t>(size_t(kW) * kH)};
    std::stable_sort(pieces.begin(), pieces.end(), [](const Piece& a, const Piece& b) { return a.h > b.h; });
    int x = 0, y = 0, row = 0;
    for (Piece& p : pieces) {
        if (x + p.w > kW) { x = 0; y += row + kGap; row = 0; }
        if (y + p.h > kH) return false;
        copy(gs, p.tex0, p.u, p.v, p.w, p.h, page, x, y);
        if (p.sprite) { p.sprite->u = x; p.sprite->v = y; }
        if (p.font) { p.font->u = x; p.font->v = y; }
        x += p.w + kGap;
        row = std::max(row, p.h);
    }
    ready_ = true;
    return true;
}

}  // namespace rrv
