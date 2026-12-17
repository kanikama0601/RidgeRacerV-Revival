#include "data/hudart.h"

#include <algorithm>

#include "data/bytes.h"
#include "data/gsmem.h"

namespace rrv {
namespace {
// Entries of R5.ALL.
constexpr int kColours = 510, kCommon = 524, kMaps = 674, kNeedles = 683, kBars = 694, kMeters = 704;
// Addresses in the executable.
constexpr uint32_t kFonts = 0x305a20, kAdvances = 0x305b90, kCells = 0x3060d0, kSprites = 0x3061f0, kNeedlePlaces = 0x307d20, kLetterWidths = 0x307ed0,
                   kRecords = 0x30a3f8, kSectors = 0x30a7e8, kGapAdvances = 0x32a558;
// SECTOR TIME INFORMATION, RACE INFORMATION, QUALIFY LIMIT, RANK.
constexpr uint32_t kWords[6] = {0x32a648, 0x32a630, 0x32a620, 0x332658, 0x32a5f8, 0x32a608};
// What each car's rev counter is made of; -1: nothing.
struct Meter { int8_t needle, bar, day, night; };
// By car, as the executable's tables at 0x32a0c0 (needle, bar, day, night) have them.
const Meter kMeter[27] = {
    {0, -1, 0, 2}, {0, -1, 0, 2}, {1, -1, 1, 2}, {2, -1, 3, 5}, {2, -1, 3, 5}, {3, -1, 4, 5}, {-1, 0, 6, 8}, {-1, 0, 6, 8},
    {-1, 1, 7, 8}, {-1, 2, 9, 11}, {-1, 3, 10, 11}, {-1, 3, 10, 11}, {4, -1, 12, 14}, {4, -1, 12, 14}, {5, -1, 13, 14}, {6, -1, 15, 17},
    {6, -1, 15, 17}, {7, -1, 16, 17}, {8, -1, 18, 19}, {-1, 4, 20, 21}, {9, -1, 22, 23}, {10, -1, 24, 25},
    {-1, 5, 26, 27}, {-1, 6, 28, 29}, {-1, 7, 30, 31}, {-1, 8, 32, 33}, {-1, 9, 34, 35},
};

// Copies part of a texture, with its colours multiplied by how solid they are.
void copy(const GsMem& gs, uint64_t tex0, int u, int v, int w, int h, Page& to, int x, int y, int atLeast = 0) {
    const Sampler from(gs, tex0);
    w = std::min({w, from.w - u, to.w - x});
    h = std::min({h, from.h - v, to.h - y});
    for (int j = 0; j < h; ++j)
        for (int i = 0; i < w; ++i) {
            const uint32_t c = from(uint32_t(u + i), uint32_t(v + j)), a = c >> 24;
            auto part = [&](int k) { return ((c >> k & 255) * a + 127) / 255 << k; };
            to.px[size_t(y + j) * size_t(to.w) + size_t(x + i)] = int(a) < atLeast ? 0 : part(0) | part(8) | part(16) | a << 24;
        }
}
Page blank(int w, int h) { return {w, h, false, std::vector<uint32_t>(size_t(w) * size_t(h))}; }
}  // namespace

const HudArt::Spot HudArt::spots[kSpots] = {{0, 520, 384, 104}, {0, 640, 256, 256}, {520, 420, 144, 28}, {300, 640, 160, 112}, {432, 640, 24, 18}, {780, 400, 120, 88}, {600, 560, 4, 4}};

HudArt::Sprite HudArt::sprite(int id) const {
    const uint8_t* p = tables_ + (kSprites - kFonts) + size_t(id) * 24 + 8;
    auto at = [&](int i) { return int(int16_t(u16(p + i * 2))); };
    return {at(0), at(1), at(2), at(3), at(4), at(5)};
}

float HudArt::letterWidth(char c) const { return c < 32 || c > 126 ? 0 : f32(tables_ + (kLetterWidths - kFonts) + size_t(c - 32) * 4); }

int HudArt::gapAdvance(int glyph) const { return glyph < 0 || glyph > 14 ? 0 : int(u32(tables_ + (kGapAdvances - kFonts) + size_t(glyph) * 4)); }

std::string HudArt::words(Words w) const {
    const char* p = reinterpret_cast<const char*>(tables_ + (kWords[w] - kFonts));
    size_t n = 0;
    while (n < 32 && p[n]) ++n;
    return std::string(p, n);
}

void HudArt::readShape(const uint8_t* p, const uint8_t* end, Shape& out) {
    out.clear();
    if (p + 4 > end) return;
    int strips = u16(p);
    p += 4;
    for (; strips > 0 && p + 4 <= end; --strips) {
        const uint32_t n = u32(p);
        p += 4;
        if (n > 4096 || p + size_t(n) * 8 > end) return;
        auto at = [&](uint32_t i) { return Vec3{float(int16_t(u16(p + i * 8))), float(int16_t(u16(p + i * 8 + 2))), 0}; };
        for (uint32_t i = 2; i < n; ++i) out.push_back({{at(i - 2), at(i - 1), at(i)}, u16(p + i * 8 + 6)});
        p += size_t(n) * 8;
    }
}

bool HudArt::loadCourse(Disc& disc, int course, Page& art) {
    tables_ = disc.table(kFonts);
    if (!tables_) return false;
    std::vector<uint8_t> d;
    if (!disc.load(kColours, d) || d.size() < 32 + 1024) return false;
    for (size_t i = 0; i < 256; ++i) palette_[i] = uint32_t(d[32 + i * 4]) << 24 | uint32_t(d[33 + i * 4]) << 16 | uint32_t(d[34 + i * 4]) << 8 | d[35 + i * 4];
    for (int c = 0; c < 3; ++c)
        for (int k = 0; k < 7; ++k) {
            record[c][k] = int(u32(tables_ + (kRecords - kFonts) + size_t(c * 56 + k * 4)));
            for (int s = 0; s < 3; ++s) sector[c][k][s] = int(u32(tables_ + (kSectors - kFonts) + size_t(c * 168 + k * 12 + s * 4)));
        }

    if (!disc.load(kCommon, d) || d.size() < 48) return false;
    const uint8_t *data = d.data(), *end = data + d.size();
    auto part = [&](int i, GsMem& gs) { return u32(data + i * 4) < d.size() && gs.upload(data + u32(data + i * 4), d.size() - u32(data + i * 4)) > 0; };
    const uint32_t letters = u32(data + 4);
    if (size_t(letters) + 4 + 94 * 4 > d.size()) return false;
    for (size_t i = 0; i < 94; ++i) {
        const uint32_t o = u32(data + letters + 4 + i * 4);
        if (o && letters + o < d.size()) readShape(data + letters + o, end, letters_[i + 1]);
    }

    art = blank(kW, kH);
    auto put = [&](const GsMem& gs, uint64_t tex0, int u, int v, int spot) { copy(gs, tex0, u, v, spots[spot].w, spots[spot].h, art, spots[spot].u, spots[spot].v); };
    {
        GsMem gs;
        if (!part(3, gs)) return false;
        copy(gs, 0x2003dc0665421a80, 0, 0, 512, 512, art, 0, 0);
    }
    static const struct { int part, u, v; } kAt[5] = {{4, 520, 0}, {4, 768, 0}, {4, 520, 250}, {6, 768, 97}, {6, 768, 194}};
    for (int i = 0; i < 5; ++i) {
        GsMem gs;
        if (!part(kAt[i].part, gs)) return false;
        const uint8_t* p = tables_ + size_t(14 + i) * 16;
        const size_t k = size_t(14 + i) % 12;
        auto cell = [&](int what) { return int(u16(tables_ + (kCells - kFonts) + size_t(what) * 32 + k * 2)); };
        Font& f = fonts[i];
        f = {cell(0), cell(1), cell(2), kAt[i].u, kAt[i].v, reinterpret_cast<const int8_t*>(tables_ + (kAdvances - kFonts) + k * 96)};
        if (f.columns < 1) return false;
        copy(gs, u64(p), u16(p + 8), u16(p + 10), f.w * f.columns, (96 + f.columns - 1) / f.columns * f.h, art, f.u, f.v);
    }
    GsMem pause, panel, replay;
    if (!part(7, pause) || !part(8, panel) || !part(9, replay)) return false;
    put(pause, 0x2003dc0661411a80, 0, 0, kDisc);
    // The pause menu's rows (its words, then [Chance ], each 132 by 16), from u 132 its mark
    // (16 by 18 and 8 by 10), from u 144 v 288 the chance digits 0 to 3 (16 by 16): one copy.
    put(pause, 0x2003dc2661411a80, 0, 256, kPauseWords);
    put(panel, 0x2003dc05e5419a80, 0, 0, kPanel);
    put(replay, 0x2003dc05e1411a80, 0, 0, kReplay);
    for (int y = 0; y < 4; ++y)
        for (int x = 0; x < 4; ++x) art.px[size_t(spots[kWhite].v + y) * kW + size_t(spots[kWhite].u + x)] = 0xffffffff;

    if (!disc.load(kMaps + course, d) || d.size() < 16 || u32(&d[4]) >= d.size()) return false;
    GsMem map;
    if (!map.upload(&d[u32(&d[4])], d.size() - u32(&d[4]))) return false;
    put(map, u64(tables_ + (kSprites - kFonts) + 237 * 24), 0, 0, kMap);
    return true;
}

bool HudArt::loadMeter(Disc& disc, int type, Page& meter, Page& barPage) {
    needleMissing_ = true;
    if (!tables_ || type < 0 || type >= int(sizeof kMeter / sizeof kMeter[0])) return false;
    const Meter& m = kMeter[type];
    std::vector<uint8_t> d;
    GsMem gs;
    meter = blank(kMeterW, kMeterH);
    barPage = blank(256, 512);
    bar = m.bar >= 0;
    std::vector<uint8_t> barData;
    if (bar && !disc.load(kBars + m.bar, barData)) return false;
    for (int night = 0; night < 2; ++night) {
        if (!disc.load(kMeters + (night ? m.night : m.day), d) || !gs.upload(d.data(), d.size())) return false;
        for (int i = 0; i < 8; ++i) {
            const int id = type * 8 + i;
            const Sprite s = sprite(id);
            // Digits lie five to a row, gears in one; the last car but one has reverse first.
            const int across = i == 6 ? 5 : i == 5 ? (type == 20 ? 7 : 6) : 1, down = i == 6 ? 2 : 1;
            // One bar is cut out by the dial over it, where that is solid enough.
            copy(gs, u64(tables_ + (kSprites - kFonts) + size_t(id) * 24), s.u, s.v, s.w * across, s.h * down, meter, s.u, s.v + night * kMeterW, type == 19 && i == 1 ? 130 : 0);
        }
        if (!bar) continue;
        const int id = barSprite(type);
        const Sprite s = sprite(id);
        // The bar takes the dial's place in the memory, and its colours.
        GsMem under;
        for (int k = 0; k <= night; ++k)
            if (!disc.load(kMeters + (k ? m.night : m.day), d) || !under.upload(d.data(), d.size())) return false;
        if (!under.upload(barData.data(), barData.size())) return false;
        const Sampler from(under, u64(tables_ + (kSprites - kFonts) + size_t(id) * 24), true);
        for (int y = 0; y < s.h && y < 256; ++y)
            for (int x = 0; x < s.w && x < 256; ++x) barPage.px[size_t(y + night * 256) * 256 + size_t(x)] = from(uint32_t(s.u + x), uint32_t(s.v + y));
    }
    needle.clear();
    if (m.needle >= 0) {
        if (!disc.load(kNeedles + m.needle, d) || d.size() < 0x40) return false;
        needleFrom = u16(&d[16]);
        needleTo = u16(&d[18]);
        for (size_t i = 0; i < 3; ++i) needleRate[i] = f32(&d[24 + i * 4]);
        const uint32_t from = u32(&d[0x34]);
        if (0x30 + size_t(from) < d.size()) readShape(&d[0x30 + size_t(from)], d.data() + d.size(), needle);
    }
    const uint8_t* p = tables_ + (kNeedlePlaces - kFonts) + size_t(type) * 16;
    needleX = f32(p);
    needleY = f32(p + 4);
    needleScale = f32(p + 8);
    needleMissing_ = false;
    return true;
}

}  // namespace rrv
