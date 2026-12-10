#include "data/sequence.h"

#include <algorithm>
#include <tuple>

#include "data/bytes.h"
#include "data/gsmem.h"
#include "data/lzss.h"

namespace rrv {
namespace {

constexpr uint32_t kFontTable = 0x305a20, kAdvances = 0x305b90, kCells = 0x3060d0;
constexpr int kGap = 2;

void copyPremul(const GsMem& gs, uint64_t tex0, int u, int v, int w, int h, Page& to, int dx, int dy) {
    const Sampler from(gs, tex0);
    const int cw = std::min({w, from.w - u, to.w - dx});
    const int ch = std::min({h, from.h - v, to.h - dy});
    for (int j = 0; j < ch; ++j) {
        for (int i = 0; i < cw; ++i) {
            const uint32_t c = from(uint32_t(u + i), uint32_t(v + j)), a = c >> 24;
            auto chnl = [&](int k) { return ((c >> k & 255) * a + 127) / 255 << k; };
            to.px[size_t(dy + j) * size_t(to.w) + size_t(dx + i)] = chnl(0) | chnl(8) | chnl(16) | (a << 24);
        }
    }
}

bool uploadPart(const uint8_t* data, size_t size, bool compressed, GsMem& gs) {
    if (!compressed) return gs.upload(data, size);
    std::vector<uint8_t> unpacked;
    if (!lzssUnpackSeq(data, size, unpacked)) return false;
    return gs.upload(unpacked.data(), unpacked.size());
}

struct AtlasItem {
    const GsMem* gs = nullptr;
    uint64_t tex0 = 0;
    int u = 0, v = 0, w = 0, h = 0;
    bool dupX = false;
    bool fillGrid = false;
    SeqRegion* out = nullptr;
};

int ceilPow2(int v) {
    int p = 64;
    while (p < v) p <<= 1;
    return p;
}

bool packAtlas(std::vector<AtlasItem>& items, int width, Page& page) {
    std::stable_sort(items.begin(), items.end(), [](const AtlasItem& a, const AtlasItem& b) { return a.h > b.h; });
    struct Placement { size_t idx; int x, y; };
    std::vector<Placement> places;
    places.reserve(items.size());

    int x = 0, y = 0, row = 0;
    for (size_t i = 0; i < items.size(); ++i) {
        const int pw = items[i].w;
        const int ph = items[i].h;
        if (pw > width) return false;
        if (x + pw > width) { x = 0; y += row + kGap; row = 0; }
        places.push_back({i, x, y});
        x += pw + kGap;
        row = std::max(row, ph);
    }
    const int height = ceilPow2(y + row);
    page = {width, height, false, std::vector<uint32_t>(size_t(width) * size_t(height), 0u)};

    for (const Placement& pl : places) {
        AtlasItem& it = items[pl.idx];
        if (it.fillGrid) {
            // F_246558: 16x32 tile with alpha=0xc0 (1.5x) inside, 0x60 (0.75x) on x%4==0 || y%4==0 lines.
            // Rendered via glBlendFunc(GL_DST_COLOR, GL_SRC_ALPHA): dst * (src.rgb + src.a).
            // Interior: rgb=0.5 (0x80), a=1.0 (0xff) -> 1.50; Lines: rgb=0.25 (0x40), a=0.5 (0x80) -> 0.75.
            for (int py = 0; py < it.h; ++py) {
                for (int px = 0; px < it.w; ++px) {
                    const bool line = (px % 4 == 0) || (py % 8 == 0);
                    page.px[size_t(pl.y + py) * size_t(width) + size_t(pl.x + px)] = line ? 0x80404040u : 0xff808080u;
                }
            }
        } else if (it.gs) {
            if (it.dupX) {
                const int half = it.w / 2;
                copyPremul(*it.gs, it.tex0, it.u, it.v, half, it.h, page, pl.x, pl.y);
                copyPremul(*it.gs, it.tex0, it.u, it.v, half, it.h, page, pl.x + half, pl.y);
            } else {
                copyPremul(*it.gs, it.tex0, it.u, it.v, it.w, it.h, page, pl.x, pl.y);
            }
        }
        *it.out = {pl.x, pl.y, it.w, it.h};
    }
    return true;
}

bool loadFontSpec(const Disc& disc, int fontId, const GsMem& gs, SeqFont& out, std::vector<AtlasItem>& items) {
    const uint8_t* fonts = disc.table(kFontTable);
    const uint8_t* cells = disc.table(kCells);
    const uint8_t* adv = disc.table(kAdvances);
    if (!fonts || !cells || !adv) return false;

    const int t4 = fontId >= 21 ? fontId - 9 : fontId % 12;
    const uint8_t* p = fonts + size_t(fontId) * 16;
    const int cellW = int(u16(cells + size_t(t4) * 2));
    const int cellH = int(u16(cells + 32 + size_t(t4) * 2));
    const int cols = int(u16(cells + 64 + size_t(t4) * 2));
    if (cellW < 1 || cellH < 1 || cols < 1) return false;

    const int u = int(u16(p + 8));
    const int v = int(u16(p + 10));
    const int sw = cellW * cols;
    const int sh = ((96 + cols - 1) / cols) * cellH;
    out = {cellW, cellH, cols, {}, reinterpret_cast<const int8_t*>(adv + size_t(t4) * 96)};
    items.push_back({&gs, u64(p), u, v, sw, sh, false, false, &out.sheet});
    return true;
}

}  // namespace

bool SequenceBundle::load(Disc& disc, int file) {
    clear();
    if (!disc.load(file, raw_) || raw_.size() < 8) { clear(); return false; }
    const uint32_t count = u32(raw_.data());
    if (count == 0 || count > 256 || raw_.size() < 4 + size_t(count) * 4) { clear(); return false; }
    offsets_.resize(count);
    for (uint32_t i = 0; i < count; ++i) {
        offsets_[i] = u32(&raw_[4 + size_t(i) * 4]);
        if (offsets_[i] > raw_.size() || (i > 0 && offsets_[i] < offsets_[i - 1])) { clear(); return false; }
    }
    return true;
}

void SequenceBundle::clear() {
    std::vector<uint8_t>().swap(raw_);
    std::vector<uint32_t>().swap(offsets_);
}

bool SequenceBundle::partSlice(int idx, const uint8_t*& ptr, size_t& size) const {
    if (idx < 0 || idx >= int(offsets_.size())) return false;
    const uint32_t from = offsets_[idx];
    const uint32_t to = idx + 1 < int(offsets_.size()) ? offsets_[idx + 1] : uint32_t(raw_.size());
    if (from > to || to > raw_.size()) return false;
    ptr = raw_.data() + from;
    size = to - from;
    return true;
}

bool SequenceBundle::decodeSlide(int part, uint64_t tex0, int w, int h, Page& out) const {
    const uint8_t* ptr = nullptr;
    size_t sz = 0;
    if (!partSlice(part, ptr, sz)) return false;
    GsMem gs;
    if (!uploadPart(ptr, sz, true, gs)) return false;
    out = {w, h, false, std::vector<uint32_t>(size_t(w) * size_t(h), 0u)};
    copyPremul(gs, tex0, 0, 0, w, h, out, 0, 0);
    return true;
}

bool SequenceBundle::buildIntroAtlas(Disc& disc, Page& overlayPage, IntroAtlas& atlas) const {
    if (partCount() < 8) return false;
    GsMem gs[5];
    for (int i = 0; i < 5; ++i) {
        const uint8_t* p = nullptr;
        size_t sz = 0;
        if (!partSlice(3 + i, p, sz) || !uploadPart(p, sz, true, gs[i])) return false;
    }

    // Font 10 lives in the shared menu font sheets (files 515, 761).
    GsMem menuGs;
    for (int f : {515, 761}) {
        std::vector<uint8_t> d;
        if (!disc.load(f, d) || !menuGs.upload(d.data(), d.size())) return false;
    }

    std::vector<AtlasItem> items;
    auto addUv16 = [&](const GsMem& g, uint64_t tex0, uint32_t uv0, uint32_t uv1, SeqRegion* dst) {
        const int u0 = int(uv0 & 0xffffu) >> 4;
        const int v0 = int(uv0 >> 16) >> 4;
        const int u1 = int((uv1 & 0xffffu) + 15) >> 4;
        const int v1 = int((uv1 >> 16) + 15) >> 4;
        items.push_back({&g, tex0, u0, v0, std::max(1, u1 - u0), std::max(1, v1 - v0), false, false, dst});
    };

    const uint8_t* p3 = disc.table(0x303308);
    if (!p3) return false;
    for (int i = 0; i < 18; ++i) {
        const uint8_t* e = p3 + size_t(i) * 48;
        addUv16(gs[0], u64(e), u32(e + 8), u32(e + 12), &atlas.p3A[i]);
        addUv16(gs[0], u64(e + 24), u32(e + 32), u32(e + 36), &atlas.p3B[i]);
    }

    const uint8_t* p4a = disc.table(0x303668);
    const uint8_t* p4b = disc.table(0x303728);
    if (!p4a || !p4b) return false;
    for (int i = 0; i < 8; ++i) {
        const uint8_t* e = p4a + size_t(i) * 24;
        addUv16(gs[1], u64(e), u32(e + 8), u32(e + 12), &atlas.p4Phase1[i]);
    }
    for (int i = 0; i < 3; ++i) {
        const uint8_t* e = p4b + size_t(i) * 32;
        addUv16(gs[1], u64(e), u32(e + 8), u32(e + 12), &atlas.p4Phase2[i]);
    }

    const uint8_t* p5 = disc.table(0x303788);
    if (!p5) return false;
    for (int i = 0; i < 6; ++i) {
        const uint8_t* e = p5 + size_t(i) * 32;
        addUv16(gs[2], u64(e), u32(e + 8), u32(e + 12), &atlas.p5[i]);
    }

    const uint8_t* p6 = disc.table(0x3298d8);
    if (!p6) return false;
    addUv16(gs[3], u64(p6), u32(p6 + 8), u32(p6 + 12), &atlas.p6);

    // Part 7: introduction logo (0,364)-(296,420) and 26 JP subtitle lines (0, i*14)-(256, (i+1)*14).
    items.push_back({&gs[4], 0x2003da0665419a80ULL, 0, 364, 296, 56, false, false, &atlas.logo});
    for (int i = 0; i < 26; ++i)
        items.push_back({&gs[4], 0x2003da2661419a80ULL, 0, i * 14, 256, 14, false, false, &atlas.jpSub[i]});

    if (!loadFontSpec(disc, 10, menuGs, atlas.font10, items)) return false;

    if (!packAtlas(items, 1024, overlayPage)) return false;
    atlas.pageW = overlayPage.w;
    atlas.pageH = overlayPage.h;
    return true;
}

bool SequenceBundle::buildEndingAtlases(const Disc& disc, Page& overlayPage, Page& fontPage, EndingAtlas& atlas) const {
    if (partCount() < 58) return false;
    const uint8_t* p56 = nullptr;
    const uint8_t* p57 = nullptr;
    size_t sz56 = 0, sz57 = 0;
    if (!partSlice(56, p56, sz56) || !partSlice(57, p57, sz57)) return false;

    GsMem gs56, gs57;
    if (!uploadPart(p56, sz56, false, gs56) || !uploadPart(p57, sz57, false, gs57)) return false;

    std::vector<AtlasItem> ovItems;
    // F_246ea0 scrolling band: 512x16 duplicated to 1024x16 so scroll + 481px span stays inside one region.
    ovItems.push_back({&gs56, 0x20037425a5425b00ULL, 0, 16, 1024, 16, true, false, &atlas.band});
    ovItems.push_back({nullptr, 0, 0, 0, 16, 32, false, true, &atlas.grid});

    auto addUv16 = [&](uint64_t tex0, uint32_t uv0, uint32_t uv1, SeqRegion* dst) {
        const int u0 = int(uv0 & 0xffffu) >> 4;
        const int v0 = int(uv0 >> 16) >> 4;
        const int u1 = int((uv1 & 0xffffu) + 15) >> 4;
        const int v1 = int((uv1 >> 16) + 15) >> 4;
        ovItems.push_back({&gs56, tex0, u0, v0, std::max(1, u1 - u0), std::max(1, v1 - v0), false, false, dst});
    };

    const uint8_t* e1c0 = disc.table(0x3201c0);
    const uint8_t* e1e0 = disc.table(0x3201e0);
    const uint8_t* e200 = disc.table(0x320200);
    const uint8_t* e3018 = disc.table(0x303018);
    if (!e1c0 || !e1e0 || !e200 || !e3018) return false;

    addUv16(u64(e1c0), u32(e1c0 + 8), u32(e1c0 + 12), &atlas.p56_1c0);
    addUv16(u64(e1e0), u32(e1e0 + 8), u32(e1e0 + 12), &atlas.p56_1e0);
    for (int i = 0; i < 3; ++i) {
        const uint8_t* row = e200 + size_t(i) * 20;
        addUv16(0x2003740529425b00ULL, u32(row), u32(row + 4), &atlas.p56_200[i]);
    }

    // Deduplicate the 16 entries across 0x303018 (15 entries) and 0x303270 (1 entry).
    struct TimedKey { uint64_t tex0; uint32_t uv0, uv1; SeqRegion r; };
    std::vector<TimedKey> uniq;
    for (int i = 0; i < 16; ++i) {
        const uint8_t* row = e3018 + size_t(i) * 40;
        const uint64_t t0 = u64(row + 8);
        const uint32_t uv0 = u32(row + 16), uv1 = u32(row + 20);
        auto it = std::find_if(uniq.begin(), uniq.end(), [&](const TimedKey& k) {
            return k.tex0 == t0 && k.uv0 == uv0 && k.uv1 == uv1;
        });
        if (it == uniq.end()) {
            uniq.push_back({t0, uv0, uv1, {}});
        }
    }
    for (size_t u = 0; u < uniq.size(); ++u) {
        addUv16(uniq[u].tex0, uniq[u].uv0, uniq[u].uv1, &uniq[u].r);
    }

    if (!packAtlas(ovItems, 1024, overlayPage)) return false;
    atlas.overlayW = overlayPage.w;
    atlas.overlayH = overlayPage.h;

    for (int i = 0; i < 16; ++i) {
        const uint8_t* row = e3018 + size_t(i) * 40;
        const uint64_t t0 = u64(row + 8);
        const uint32_t uv0 = u32(row + 16), uv1 = u32(row + 20);
        for (const TimedKey& k : uniq) {
            if (k.tex0 == t0 && k.uv0 == uv0 && k.uv1 == uv1) { atlas.p56_timed[i] = k.r; break; }
        }
    }

    std::vector<AtlasItem> fontItems;
    if (!loadFontSpec(disc, 18, gs57, atlas.font18, fontItems) ||
        !loadFontSpec(disc, 19, gs57, atlas.font19, fontItems) ||
        !loadFontSpec(disc, 21, gs57, atlas.font21, fontItems))
        return false;
    if (!packAtlas(fontItems, 512, fontPage)) return false;
    atlas.fontW = fontPage.w;
    atlas.fontH = fontPage.h;
    return true;
}

}  // namespace rrv
