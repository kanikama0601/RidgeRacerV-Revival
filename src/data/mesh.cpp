#include "data/mesh.h"

#include <algorithm>
#include <cmath>

namespace rrv {
namespace {
// CLAMP: WMS/WMT 0 repeat, 1 clamp, 2 region clamp, 3 region repeat (u & MIN | MAX).
struct Wrap {
    explicit Wrap(uint64_t c) : ms(c & 3), mt((c >> 2) & 3), minu((c >> 4) & 1023), maxu((c >> 14) & 1023), minv((c >> 24) & 1023), maxv((c >> 34) & 1023) {}
    int ms, mt, minu, maxu, minv, maxv;
    static int axis(int v, int size, int mode, int lo, int hi) {
        switch (mode) {
            case 0: return v & (size - 1);
            case 1: return std::min(std::max(v, 0), size - 1);
            case 2: return std::min(std::max(v, lo), hi) & (size - 1);
            default: return ((v & lo) | hi) & (size - 1);
        }
    }
};
}  // namespace

void TexturePool::Coverage::count(uint32_t texel) {
    const uint32_t a = texel >> 24;
    ++(a < 13 ? clear : a < 250 ? between : full);
}
// A few soft texels are only the edges of a cut-out.
Layer TexturePool::Coverage::layer() const {
    return clear + between == 0 ? kOpaque : between * 5 < between + full ? kCutout : kSoft;
}

TexturePool::Period TexturePool::period(Key k) {
    const Wrap w(k.second);
    const int tw = 1 << ((k.first >> 26) & 15), th = 1 << ((k.first >> 30) & 15);
    return {w.ms == 0 ? tw : w.ms == 3 ? w.minu + 1 : 0, w.mt == 0 ? th : w.mt == 3 ? w.minv + 1 : 0};
}

bool TexturePool::fit(Key k, Bounds b, Rect& r, float& dx, float& dy) {
    const Period p = period(k);
    const int tw = 1 << ((k.first >> 26) & 15), th = 1 << ((k.first >> 30) & 15);
    dx = p.w ? -std::floor((b.x0 + 0.25f) / p.w) * p.w : 0;
    dy = p.h ? -std::floor((b.y0 + 0.25f) / p.h) * p.h : 0;
    const float x1 = b.x1 + dx, y1 = b.y1 + dy;
    if ((p.w && x1 > p.w + 0.5f) || (p.h && y1 > p.h + 0.5f)) return false;
    const int lw = p.w ? p.w : tw, lh = p.h ? p.h : th;
    r.x0 = std::min(std::max(int(std::floor(b.x0 + dx)), 0), lw - 1);
    r.y0 = std::min(std::max(int(std::floor(b.y0 + dy)), 0), lh - 1);
    r.x1 = std::min(std::max(int(std::ceil(x1)), r.x0 + 1), lw);
    r.y1 = std::min(std::max(int(std::ceil(y1)), r.y0 + 1), lh);
    return true;
}

void TexturePool::add(Key k, Bounds b) {
    Use& use = uses_[k];
    Rect r;
    float dx, dy;
    if (!fit(k, b, r, dx, dy)) { use.tiled = true; return; }
    auto& v = use.slots;
    for (bool again = true; again;) {  // merge with everything it touches
        again = false;
        for (size_t i = 0; i < v.size(); ++i) {
            const Rect q = v[i].r;
            if (r.x0 >= q.x0 && r.y0 >= q.y0 && r.x1 <= q.x1 && r.y1 <= q.y1) return;
            if (r.x0 < q.x1 && q.x0 < r.x1 && r.y0 < q.y1 && q.y0 < r.y1) {
                r = {std::min(r.x0, q.x0), std::min(r.y0, q.y0), std::max(r.x1, q.x1), std::max(r.y1, q.y1)};
                v.erase(v.begin() + long(i));
                again = true;
                break;
            }
        }
    }
    Slot s;
    s.r = r;
    v.push_back(s);
}

void TexturePool::build(const GsMem& gs) {
    constexpr int kGutter = 2;
    std::vector<Slot*> order;
    for (auto& kv : uses_) {
        if (kv.second.tiled) kv.second.slots.clear();  // the repeating page serves these too
        for (auto& s : kv.second.slots) { s.zoom = zoom(kv.first); order.push_back(&s); }
    }
    std::stable_sort(order.begin(), order.end(), [](const Slot* a, const Slot* b) { return (a->r.y1 - a->r.y0) * a->zoom > (b->r.y1 - b->r.y0) * b->zoom; });

    int x = 8, y = 0, row = 8;  // the corner is kept for the white texels
    pages.push_back({kAtlas, 8, false, {}});
    for (Slot* s : order) {
        const int w = (s->r.x1 - s->r.x0) * s->zoom + 2 * kGutter, h = (s->r.y1 - s->r.y0) * s->zoom + 2 * kGutter;
        if (x + w > kAtlas) { x = 0; y += row; row = 0; }
        if (y + h > kAtlas) { pages.push_back({kAtlas, 0, false, {}}); x = y = row = 0; }
        s->page = int(pages.size()) - 1; s->x = x + kGutter; s->y = y + kGutter;
        x += w;
        row = std::max(row, h);
        pages.back().h = std::max(pages.back().h, y + h);
    }
    for (Page& p : pages) {
        int h = 64;
        while (h < p.h) h *= 2;
        p.h = h;
        p.px.assign(size_t(p.w) * h, 0);
    }
    for (int i = 0; i < 16; ++i) pages[0].px[size_t(i / 4) * kAtlas + i % 4] = 0xffffffffu;

    for (auto& kv : uses_) {
        const Sampler tex(gs, kv.first.first);
        const Wrap wrap(kv.first.second);
        auto fetch = [&](int px, int py) {
            return tex(uint32_t(Wrap::axis(px, tex.w, wrap.ms, wrap.minu, wrap.maxu)), uint32_t(Wrap::axis(py, tex.h, wrap.mt, wrap.minv, wrap.maxv)));
        };
        const int z = zoom(kv.first);
        if (kv.second.tiled) {
            const Period p = period(kv.first);
            Page pg{(p.w ? p.w : tex.w) * z, (p.h ? p.h : tex.h) * z, true, {}};
            // GL wants powers of two at least 8 texels wide; repeat small tiles.
            while (pg.w < 8) pg.w *= 2;
            while (pg.h < 8) pg.h *= 2;
            pg.px.resize(size_t(pg.w) * pg.h);
            for (int j = 0; j < pg.h; ++j)
                for (int i = 0; i < pg.w; ++i) {
                    const uint32_t c = fetch(i / z, j / z);
                    kv.second.tile.seen.count(c);
                    pg.px[size_t(j) * pg.w + i] = c;
                }
            kv.second.tile.page = int(pages.size());
            pages.push_back(std::move(pg));
            continue;
        }
        for (Slot& s : kv.second.slots) {
            Page& pg = pages[s.page];
            const int w = (s.r.x1 - s.r.x0) * z, h = (s.r.y1 - s.r.y0) * z;
            for (int j = -kGutter; j < h + kGutter; ++j)
                for (int i = -kGutter; i < w + kGutter; ++i) {
                    const uint32_t c = fetch(s.r.x0 + std::min(std::max(i, 0), w - 1) / z, s.r.y0 + std::min(std::max(j, 0), h - 1) / z);
                    s.seen.count(c);
                    pg.px[size_t(s.y + j) * pg.w + s.x + i] = c;
                }
        }
    }
}

TexturePool::Place TexturePool::place(Key k, Bounds b) const {
    Place out;
    auto it = uses_.find(k);
    if (it == uses_.end()) return out;
    const Use& use = it->second;
    if (use.tiled) {
        const Page& p = pages[use.tile.page];
        out.page = use.tile.page;
        out.sx = float(zoom(k)) / p.w;
        out.sy = float(zoom(k)) / p.h;
        // Keep coordinates near zero: half the precision is lost by 4 k tiles.
        out.ox = -std::floor(b.x0 * out.sx);
        out.oy = -std::floor(b.y0 * out.sy);
        out.layer = use.tile.seen.layer();
        return out;
    }
    Rect r;
    float dx, dy;
    if (!fit(k, b, r, dx, dy)) return out;
    for (const Slot& s : use.slots)
        if (r.x0 >= s.r.x0 && r.y0 >= s.r.y0 && r.x1 <= s.r.x1 && r.y1 <= s.r.y1) {
            const Page& p = pages[s.page];
            out.page = s.page;
            out.sx = float(s.zoom) / p.w;
            out.sy = float(s.zoom) / p.h;
            out.ox = (dx - s.r.x0) * out.sx + float(s.x) / p.w;
            out.oy = (dy - s.r.y0) * out.sy + float(s.y) / p.h;
            out.layer = s.seen.layer();
            break;
        }
    return out;
}

}  // namespace rrv
