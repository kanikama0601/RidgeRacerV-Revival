#include "data/menuart.h"

#include <algorithm>

#include "data/bytes.h"
#include "data/gsmem.h"

namespace rrv {
namespace {
// Entries of R5.ALL that the original sends to the GS before it draws from them; a bundle's
// part where `part` is not -1. Some share the same place there, so each group is apart.
struct Upload { int file, part; };
// The plates, fonts and tiles, then the main menu's own pictures.
const Upload kMenuFiles[] = {{515, -1}, {761, -1}};
// The car makers' emblems, which sit in GS memory where the plates otherwise lie.
const Upload kEmblems[] = {{760, -1}};
// The information panel, sent again each frame before it is drawn.
const Upload kPanel[] = {{758, -1}};
// What the shared bundle sends just before the buttons under the panel are drawn: the
// letters of their words, then the buttons.
const Upload kGuide[] = {{524, 3}, {524, 9}};
// The race's own page, whose bar and words the menu after a race is drawn with.
const Upload kAfterRace[] = {{524, 2}};
// NEW ENTRY's four paints (99 to 102), and the radio's mark on its WELCOME (218).
const Upload kPaints[] = {{755, -1}};
const Upload kRadio[] = {{759, -1}};
// OPTION's own page; the radio's run's, and its two fonts (13 and 17).
const Upload kOptionPage[] = {{799, -1}};
const Upload kFmPage[] = {{521, -1}};
const Upload kFmFont[] = {{522, -1}}, kFmSmallFont[] = {{523, -1}};
// The information's letters, sent each frame before they are drawn.
const Upload kInfo[] = {{525, -1}};
// Addresses in the executable.
constexpr uint32_t kSpriteTable = 0x3044f8, kSecondTable = 0x3061f0, kFontTable = 0x305a20, kAdvances = 0x305b90, kCells = 0x3060d0;
constexpr uint64_t kDotTexture = 0x2006840621413380;  // F_2755d8
constexpr int kInfoHeight = 388;  // of file 525's letters
constexpr int kGap = 2;           // between pictures, so that filtering does not reach the next

bool upload(Disc& disc, const Upload* list, size_t n, GsMem& gs) {
    std::vector<uint8_t> d;
    for (size_t i = 0; i < n; ++i) {
        if (!disc.load(list[i].file, d)) return false;
        const uint8_t* p = d.data();
        size_t size = d.size();
        if (list[i].part >= 0) {
            const uint32_t k = uint32_t(list[i].part), count = size >= 4 ? u32(p) : 0;
            if (k >= count || size < 8 + 4 * size_t(count)) return false;
            const uint32_t from = u32(p + 4 + 4 * k), to = k + 1 < count ? u32(p + 8 + 4 * k) : uint32_t(size);
            if (from > to || to > size) return false;
            p += from;
            size = to - from;
        }
        if (!gs.upload(p, size)) return false;
    }
    return true;
}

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

bool MenuArt::copyPart(const std::vector<uint8_t>& bundle, int part, uint64_t tex0, int u, int v, int w, int h, Page& to, int x, int y) {
    const uint32_t k = uint32_t(part), count = bundle.size() >= 4 ? u32(bundle.data()) : 0;
    if (k >= count || bundle.size() < 8 + 4 * size_t(count)) return false;
    const uint32_t from = u32(&bundle[4 + 4 * k]), end = k + 1 < count ? u32(&bundle[8 + 4 * k]) : uint32_t(bundle.size());
    if (from > end || end > bundle.size()) return false;
    GsMem gs;
    if (!gs.upload(&bundle[from], end - from)) return false;
    copy(gs, tex0, u, v, w, h, to, x, y);
    return true;
}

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
    if (!sprites || !fonts || !disc.table(kCells) || !disc.table(kAdvances)) return false;
    GsMem menu, emblems, panel, guide, info, paints, radio, after, option, fm, fmFont, fmSmall;
    if (!upload(disc, kMenuFiles, sizeof kMenuFiles / sizeof kMenuFiles[0], menu) || !upload(disc, kEmblems, 1, emblems) ||
        !upload(disc, kPanel, 1, panel) || !upload(disc, kGuide, sizeof kGuide / sizeof kGuide[0], guide) || !upload(disc, kInfo, 1, info) ||
        !upload(disc, kPaints, 1, paints) || !upload(disc, kRadio, 1, radio) || !upload(disc, kAfterRace, 1, after) ||
        !upload(disc, kOptionPage, 1, option) || !upload(disc, kFmPage, 1, fm) || !upload(disc, kFmFont, 1, fmFont) || !upload(disc, kFmSmallFont, 1, fmSmall))
        return false;
    auto from = [&](int sprite) -> const GsMem& {
        if (sprite >= 99 && sprite <= 102) return paints;
        if (sprite == 218) return radio;
        if ((sprite >= 49 && sprite <= 53) || sprite == 135 || sprite == 136) return option;
        if (sprite >= kSecond + 280 && sprite <= kSecond + 289) return fm;
        if (sprite == 166 || sprite == 168 || sprite == 170 || sprite >= kSecond) return after;
        return (sprite >= 17 && sprite <= 24) || (sprite >= 96 && sprite <= 98) ? emblems : sprite == 27 ? panel : sprite >= 71 && sprite <= 81 ? guide : menu;
    };

    // What goes in the page, with where it comes from.
    struct Piece { const GsMem* gs; uint64_t tex0; int u, v, w, h; Sprite* sprite; Font* font; bool letters; bool dot = false; };
    std::vector<Piece> pieces;
    for (size_t i = 0; i < sizeof kFonts / sizeof kFonts[0]; ++i) {
        const uint8_t* p = fonts + size_t(kFonts[i]) * 16;
        const size_t k = size_t(kFonts[i]) % 12;
        auto cell = [&](int what) { return int(u16(disc.table(kCells) + size_t(what) * 32 + k * 2)); };
        Font& f = fonts_[i];
        f = {cell(0), cell(1), cell(2), 0, 0, reinterpret_cast<const int8_t*>(disc.table(kAdvances) + k * 96)};
        if (f.columns < 1 || f.w < 1 || f.h < 1) return false;
        pieces.push_back({kFonts[i] == 15 ? &guide : kFonts[i] == 13 ? &fmFont : kFonts[i] == 17 ? &fmSmall : &menu, u64(p), u16(p + 8), u16(p + 10), f.w * f.columns, (96 + f.columns - 1) / f.columns * f.h,
                          nullptr, &f, false});
    }
    for (size_t i = 0; i < sizeof kSprites / sizeof kSprites[0]; ++i) {
        const uint8_t* p = kSprites[i] >= kSecond ? disc.table(kSecondTable + uint32_t(kSprites[i] - kSecond) * 24) : sprites + size_t(kSprites[i]) * 24;
        if (!p) return false;
        auto at = [&](int k) { return int(int16_t(u16(p + 8 + k * 2))); };
        Sprite& s = sprites_[i];
        s = {at(0), at(1), at(4), at(5), 0, 0};
        if (s.w < 1 || s.h < 1) return false;
        int w = s.w, h = s.h;
        extent(kSprites[i], w, h);
        pieces.push_back({&from(kSprites[i]), u64(p), at(2), at(3), w, h, &s, nullptr, false});
    }
    // The letters are drawn with the first sprite's texture, from its corner.
    pieces.push_back({&info, u64(sprites), 0, 0, kGlyph * kGlyphColumns, kInfoHeight, nullptr, nullptr, true});
    pieces.push_back({&menu, kDotTexture, 0, 0, int(kDotW) + 1, int(kDotH) + 2, nullptr, nullptr, false, true});
    pieces.push_back({nullptr, 0, 0, 0, 4, 4, nullptr, nullptr, false});  // plain

    // Rows, tallest first.
    page = {kW, kH, false, std::vector<uint32_t>(size_t(kW) * kH)};
    std::stable_sort(pieces.begin(), pieces.end(), [](const Piece& a, const Piece& b) { return a.h > b.h; });
    int x = 0, y = 0, row = 0;
    for (Piece& p : pieces) {
        if (x + p.w > kW) { x = 0; y += row + kGap; row = 0; }
        if (y + p.h > kH) return false;
        if (p.gs) copy(*p.gs, p.tex0, p.u, p.v, p.w, p.h, page, x, y);
        else {
            // Half white: what the GS draws without a picture has its colour as given, 0xff
            // full, where a picture's colour is doubled.
            for (int j = 0; j < p.h; ++j) std::fill_n(&page.px[size_t(y + j) * kW + size_t(x)], p.w, 0xff808080u);
            whiteU = (float(x) + 2) / kW;
            whiteV = (float(y) + 2) / kH;
        }
        if (p.sprite) { p.sprite->u = x; p.sprite->v = y; }
        if (p.font) { p.font->u = x; p.font->v = y; }
        if (p.dot) { dotU = x; dotV = y; }
        if (p.letters) { glyphU = x; glyphV = y; glyphRows = p.h / kGlyph; }
        x += p.w + kGap;
        row = std::max(row, p.h);
    }
    ready_ = true;
    return true;
}

}  // namespace rrv
