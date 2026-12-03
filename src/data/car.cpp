// Car models: GIF strips in chunks of up to 255 quadwords, each strip naming its
// vertex layout in the last byte of its tag.
#include "data/car.h"

#include <algorithm>

#include "data/bytes.h"
#include "data/disc.h"

namespace rrv {
namespace {

struct Layout { int stride, normal, uv; };
Layout layoutOf(int type) {
    switch (type) {
        case 2: return {16, 6, -1};
        case 3: return {14, -1, 10};
        case 4: case 6: case 8: case 9: return {16, 6, 12};
        case 5: case 7: return {18, 6, 12};
        case 1: return {10, -1, -1};  // position and packed colour
        default: return {10, -1, 6};  // 10..16: unlit, mostly lamps
    }
}

struct Strip { uint64_t tex0; int type; uint32_t n; const uint8_t* p; };

// Collects the strips of one part; `o` is its offset inside `f`.
bool collect(const std::vector<uint8_t>& f, size_t o, std::vector<Strip>& out) {
    uint64_t tex0 = 0;
    for (;;) {
        if (o + 16 > f.size()) return false;
        const size_t qwc = f[o + 14];
        if (!qwc) return true;
        const size_t end = o + qwc * 16;
        if (end > f.size()) return false;
        for (size_t c = o; c + 16 <= end;) {
            const uint16_t tag = u16(&f[c]);
            const int type = f[c + 15];
            const uint32_t n = tag & 0x7fff;
            c += 16;
            if (type == 0) {
                for (uint32_t i = 0; i < n && c + 16 <= end; ++i, c += 16)
                    if (f[c + 8] == 6 || f[c + 8] == 7) tex0 = u64(&f[c]);
            } else {
                const size_t bytes = size_t(layoutOf(type).stride) * n;
                if (c + bytes > end) return false;
                out.push_back({tex0, type, n, &f[c]});
                c = (c + bytes + 15) & ~size_t(15);
            }
            if (tag & 0x8000) break;
        }
        o = end;
    }
}

TexturePool::Bounds boundsOf(const Strip& s, const Layout& l) {
    TexturePool::Bounds b{1e9f, 1e9f, -1e9f, -1e9f};
    for (uint32_t i = 0; i < s.n; ++i) {
        const float x = s16(s.p + i * l.stride + l.uv) / 8.f, y = s16(s.p + i * l.stride + l.uv + 2) / 8.f;  // 4096 = 512 texels
        b = {std::min(b.x0, x), std::min(b.y0, y), std::max(b.x1, x), std::max(b.y1, y)};
    }
    return b;
}
constexpr uint64_t kClampBoth = 5;

constexpr int kBrakeGlow = 15;

void emit(const std::vector<Strip>& strips, const TexturePool& pool, Car::Part& part, bool glow = false) {
    // Fixed studio light baked per vertex: enough shape without per-frame work.
    const Vec3 light = norm(Vec3{0.35f, 0.85f, 0.25f});
    for (const Strip& s : strips) {
        if ((s.type == kBrakeGlow) != glow) continue;
        const Layout l = layoutOf(s.type);
        TexturePool::Place at;
        if (l.uv >= 0) at = pool.place({s.tex0, kClampBoth}, boundsOf(s, l));
        const uint32_t base = uint32_t(part.vertices.size());
        if (base + s.n > 65535) return;
        for (uint32_t i = 0; i < s.n; ++i) {
            const uint8_t* p = s.p + i * l.stride;
            Vertex v{s16(p) / 256.f, -s16(p + 2) / 256.f, -s16(p + 4) / 256.f, 0, 0, 0x80, 0x80, 0x80, 0x80, 0};
            if (at.page >= 0) {
                v.u = s16(p + l.uv) / 8.f * at.sx + at.ox;
                v.v = s16(p + l.uv + 2) / 8.f * at.sy + at.oy;
            } else {
                v.u = TexturePool::kWhiteTexel / pool.pages[0].w;
                v.v = TexturePool::kWhiteTexel / pool.pages[0].h;
                if (l.normal < 0) { v.r = p[6] / 2; v.g = p[7] / 2; v.b = p[8] / 2; v.a = p[9]; }
            }
            if (l.normal >= 0) {
                const Vec3 n{s16(p + l.normal) / 4096.f, -s16(p + l.normal + 2) / 4096.f, -s16(p + l.normal + 4) / 4096.f};
                const float k = 0.55f + 0.6f * std::max(0.f, dot(n, light));
                v.r = v.g = v.b = uint8_t(clampf(k * 128, 0, 255));
            }
            part.vertices.push_back(v);
        }
        for (uint32_t i = 2; i < s.n; ++i) {
            const uint16_t a = uint16_t(base + i - 2), b = uint16_t(base + i - 1), c = uint16_t(base + i);
            if (i & 1) part.indices.insert(part.indices.end(), {b, a, c});
            else part.indices.insert(part.indices.end(), {a, b, c});
        }
    }
}

bool partStrips(const std::vector<uint8_t>& f, size_t section, uint32_t index, std::vector<Strip>& out) {
    if (section + 8 > f.size() || index >= u32(&f[section])) return false;
    const size_t e = section + 4 + size_t(index) * 8;
    return e + 8 <= f.size() && collect(f, section + u32(&f[e]), out);
}

void uploadSection(GsMem& gs, const std::vector<uint8_t>& f, uint32_t index) {
    if (f.size() < 4 + size_t(index) * 4 + 4) return;
    const uint32_t o = u32(&f[4 + index * 4]);
    if (o < f.size()) gs.upload(&f[o], f.size() - o);
}

}  // namespace

bool Car::load(Disc& files, int model, int variant) {
    if (model < 0 || model >= kModels || variant < 0 || variant >= kVariants) return false;
    const int base = 269 + model * 10;
    std::vector<uint8_t> geo, skin, paint, rims;
    if (!files.load(base, geo) || !files.load(base + 1 + variant, skin) || !files.load(base + 4 + variant, paint) || !files.load(base + 7 + variant, rims) || geo.size() < 32) return false;
    const size_t measures = u32(&geo[4]), bodySec = u32(&geo[8]), wheelSec = u32(&geo[20]);
    if (measures + 0x70 > geo.size()) return false;
    info.assign(&geo[measures], &geo[measures] + 0x70);
    for (int i = 0; i < 4; ++i) {
        const uint8_t* p = &geo[measures + 0x20 + i * 16];
        wheelPos[i] = {f32(p), -f32(p + 4), -f32(p + 8)};
    }

    std::vector<Strip> sBody, sGlass, sWheel[4];
    if (!partStrips(geo, bodySec, 0, sBody)) return false;
    partStrips(geo, bodySec, 1, sGlass);
    for (int i = 0; i < 4; ++i) partStrips(geo, wheelSec, uint32_t(i), sWheel[i]);

    auto addAll = [](TexturePool& a, const std::vector<Strip>& v) {
        for (const Strip& s : v) { const Layout l = layoutOf(s.type); if (l.uv >= 0) a.add({s.tex0, kClampBoth}, boundsOf(s, l)); }
    };
    GsMem gsBody, gsWheel;
    uploadSection(gsBody, skin, 4);
    // Some race versions only carry a test palette (pure red first); they come in
    // pairs with a road version, whose paint fits.
    if (paint.size() > 0x460 && u32(&paint[0x60]) == 0x800000ffu && u32(&paint[0x64]) == 0x801f00e0u) {
        std::vector<uint8_t> pair;
        if (!files.load(269 + (model ^ 1) * 10 + 4 + variant, pair) || pair.size() < 0x460) return false;
        std::copy(&pair[0x60], &pair[0x60] + 0x400, &paint[0x60]);
    }
    // Under the decals lies the paint: its own index map and one palette, sent to
    // every palette slot the strips name.
    GsMem gsPaint;
    uploadSection(gsPaint, skin, 0);
    if (paint.size() > 8 && size_t(u32(&paint[4])) + 0x440 < paint.size()) {
        const uint8_t* p = &paint[u32(&paint[4])];
        gsPaint.upload(p + 0x440, size_t(paint.data() + paint.size() - p) - 0x440, p);
    }
    uploadSection(gsWheel, rims, 0);
    TexturePool ab, ap, aw;
    addAll(ab, sBody);
    addAll(ab, sGlass);
    addAll(ap, sBody);
    addAll(ap, sGlass);
    ab.build(gsBody);
    ap.build(gsPaint);
    for (auto& w : sWheel) addAll(aw, w);
    aw.build(gsWheel);
    if (ab.pages.size() != 1 || ap.pages.size() != 1 || aw.pages.size() != 1) return false;

    glassTex = ab.pages[0];
    // Lay the decals and baked shading over the paint, as the console's second pass does.
    // Both pools saw the same strips, so their pages line up texel for texel.
    for (size_t i = 0; i < ab.pages[0].px.size() && i < ap.pages[0].px.size(); ++i) {
        uint32_t& over = ab.pages[0].px[i];
        const uint32_t under = ap.pages[0].px[i];
        if (!(under >> 24)) continue;  // unpainted: windows, lamps, wheel wells
        const uint32_t a = over >> 24;
        uint32_t out = 0xff000000u;
        for (int c = 0; c < 24; c += 8)
            out |= (((over >> c & 255) * a + (under >> c & 255) * (255 - a)) / 255) << c;
        over = out;
    }

    emit(sBody, ab, body);
    emit(sGlass, ab, glass);
    for (int i = 0; i < 4; ++i) { emit(sWheel[i], aw, wheel[i]); emit(sWheel[i], aw, disc[i], true); }
    bodyTex = std::move(ab.pages[0]);
    wheelTex = std::move(aw.pages[0]);
    return !body.indices.empty();
}

}  // namespace rrv
