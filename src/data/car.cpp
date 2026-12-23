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
        default: return {10, -1, 6};  // 10..16: lamps
    }
}
bool mirrors(int type) { return type >= 6 && type <= 9; }
int lampOf(int type) {
    switch (type) {
        case 10: return kFullLamp;
        case 14: return kHeadLamp;
        case 11: return kTailLamp;
        case 12: return kBrakeLamp;
        case 13: return kNightLamp;
        case 15: return kBrakeDisc;
        case 16: return kFlashLamp;
        default: return -1;
    }
}

struct Strip { uint64_t tex0; int type; uint32_t n; const uint8_t* p; float mirror; };
using Strips = std::vector<Strip>;

// Collects the strips of one part; `o` is its offset inside `f`.
bool collect(const std::vector<uint8_t>& f, size_t o, float mirror, Strips& out) {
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
                out.push_back({tex0, type, n, &f[c], mirrors(type) ? mirror : 0});
                c = (c + bytes + 15) & ~size_t(15);
            }
            if (tag & 0x8000) break;
        }
        o = end;
    }
}

bool partStrips(const std::vector<uint8_t>& f, size_t section, uint32_t index, Strips& out) {
    if (section + 8 > f.size() || index >= u32(&f[section])) return false;
    const size_t e = section + 4 + size_t(index) * 8;
    return e + 8 <= f.size() && collect(f, section + u32(&f[e]), float(f[e + 7]) / 128, out);
}

// Divides a part's strips between the painted body and what is drawn over it.
void sortOut(const Strips& in, Strips& painted, Strips& lamps) {
    for (const Strip& s : in) (lampOf(s.type) >= 0 ? lamps : painted).push_back(s);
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

void collectTextures(TexturePool& pool, const Strips& v) {
    for (const Strip& s : v) {
        const Layout l = layoutOf(s.type);
        if (l.uv >= 0) pool.add({s.tex0, kClampBoth}, boundsOf(s, l));
    }
}

void emitStrip(const Strip& s, const TexturePool& pool, Car::Part& part) {
    const Layout l = layoutOf(s.type);
    TexturePool::Place at;
    if (l.uv >= 0) at = pool.place({s.tex0, kClampBoth}, boundsOf(s, l));
    const uint32_t base = uint32_t(part.vertices.size());
    if (base + s.n > 65535) return;
    for (uint32_t i = 0; i < s.n; ++i) {
        const uint8_t* p = s.p + i * l.stride;
        CarVertex v{s16(p) / 256.f, -s16(p + 2) / 256.f, -s16(p + 4) / 256.f, 0, 0, 0x80, 0x80, 0x80, 0x80, 0, 0, 0, CarVertex::kGlows};
        if (at.page >= 0) {
            v.u = s16(p + l.uv) / 8.f * at.sx + at.ox;
            v.v = s16(p + l.uv + 2) / 8.f * at.sy + at.oy;
        } else {
            v.u = TexturePool::kWhiteTexel / pool.pages[0].w;
            v.v = TexturePool::kWhiteTexel / pool.pages[0].h;
        }
        // Untextured colours are 0..255 for 1.0, so halve them into our 0x80 scale.
        if (s.type == 1) { v.r = p[6] / 2; v.g = p[7] / 2; v.b = p[8] / 2; }
        if (l.normal >= 0) {
            const Vec3 n = norm(Vec3{float(s16(p + l.normal)), -float(s16(p + l.normal + 2)), -float(s16(p + l.normal + 4))}) * 32767;
            v.nx = int16_t(n.x); v.ny = int16_t(n.y); v.nz = int16_t(n.z);
            v.mirror = int16_t(clampf(s.mirror, 0, 1) * 32767);
        }
        part.vertices.push_back(v);
    }
    for (uint32_t i = 2; i < s.n; ++i) {
        const uint16_t a = uint16_t(base + i - 2), b = uint16_t(base + i - 1), c = uint16_t(base + i);
        if (i & 1) part.indices.insert(part.indices.end(), {b, a, c});
        else part.indices.insert(part.indices.end(), {a, b, c});
    }
}

void emit(const Strips& strips, const TexturePool& pool, const Strips& lamps, const TexturePool& lampPool, Car::Part& part) {
    for (const Strip& s : strips) emitStrip(s, pool, part);
    part.solid = uint32_t(part.indices.size());
    for (int kind = 0; kind < kLamps; ++kind) {
        part.lamps[kind].first = uint32_t(part.indices.size());
        for (const Strip& s : lamps)
            if (lampOf(s.type) == kind) emitStrip(s, lampPool, part);
        part.lamps[kind].count = uint32_t(part.indices.size()) - part.lamps[kind].first;
    }
}

// Thin: lets more than half through, so that in the original it hides nothing drawn later.
bool thin(const Page& page, const CarVertex* v, uint32_t n) {
    float u0 = 1, v0 = 1, u1 = 0, v1 = 0;
    for (uint32_t i = 0; i < n; ++i) {
        u0 = std::min(u0, v[i].u); u1 = std::max(u1, v[i].u);
        v0 = std::min(v0, v[i].v); v1 = std::max(v1, v[i].v);
    }
    const int x1 = std::min(int(u1 * page.w), page.w - 1), y1 = std::min(int(v1 * page.h), page.h - 1);
    for (int y = std::max(int(v0 * page.h), 0); y <= y1; ++y)
        for (int x = std::max(int(u0 * page.w), 0); x <= x1; ++x) {
            const uint32_t a = page.px[size_t(y) * page.w + x] >> 24;
            if (a >= 26 && a < 128) return true;
        }
    return false;
}
void emitCovers(const Strips& strips, const TexturePool& pool, const Page& page, Car::Part& part) {
    Strips thins;
    uint32_t at = 0;
    for (const Strip& s : strips) {
        if (at + s.n > part.vertices.size()) return;
        if (thin(page, &part.vertices[at], s.n)) thins.push_back(s);
        at += s.n;
    }
    part.covers.first = uint32_t(part.indices.size());
    for (const Strip& s : thins) emitStrip(s, pool, part);
    part.covers.count = uint32_t(part.indices.size()) - part.covers.first;
}

// Puts the triangles whose picture is opaque all over, and a texel around, before the others.
void opaqueFirst(const Page& page, Car::Part& part) {
    std::vector<uint16_t> rest;
    uint32_t kept = 0;
    for (uint32_t i = 0; i + 2 < part.solid; i += 3) {
        const uint16_t t[3] = {part.indices[i], part.indices[i + 1], part.indices[i + 2]};
        float u0 = 1, v0 = 1, u1 = 0, v1 = 0;
        for (uint16_t k : t) {
            const CarVertex& v = part.vertices[k];
            u0 = std::min(u0, v.u); u1 = std::max(u1, v.u);
            v0 = std::min(v0, v.v); v1 = std::max(v1, v.v);
        }
        const int x1 = std::min(int(u1 * page.w + 0.5f), page.w - 1), y1 = std::min(int(v1 * page.h + 0.5f), page.h - 1);
        bool opaque = true;
        for (int y = std::max(int(v0 * page.h - 0.5f), 0); y <= y1 && opaque; ++y)
            for (int x = std::max(int(u0 * page.w - 0.5f), 0); x <= x1 && opaque; ++x) opaque = page.px[size_t(y) * page.w + x] >> 24 == 255;
        if (!opaque) { rest.insert(rest.end(), t, t + 3); continue; }
        std::copy(t, t + 3, part.indices.begin() + kept);
        kept += 3;
    }
    std::copy(rest.begin(), rest.end(), part.indices.begin() + kept);
    part.opaque = kept;
}

const uint8_t* section(const std::vector<uint8_t>& f, uint32_t index) {
    if (f.size() < 8 + size_t(index) * 4) return nullptr;
    const uint32_t o = u32(&f[4 + index * 4]);
    return o && o < f.size() ? &f[o] : nullptr;
}
void uploadSection(GsMem& gs, const std::vector<uint8_t>& f, uint32_t index) {
    if (const uint8_t* p = section(f, index)) gs.upload(p, size_t(f.data() + f.size() - p));
}

// A paint section is a palette and the chain that sends it to every slot the strips name.
constexpr size_t kPalette = 0x40, kChain = 0x440;
void uploadPaint(GsMem& gs, const std::vector<uint8_t>& f, uint32_t index, const uint8_t* const* plate = nullptr) {
    const uint8_t* p = section(f, index);
    if (p && size_t(f.data() + f.size() - p) > kChain) gs.upload(p + kChain, size_t(f.data() + f.size() - p) - kChain, p, plate);
}

// The original fills each paint palette with gradients between the car's four colours,
// at five strengths over what lies below.
void mixPaint(std::vector<uint8_t>& f, const uint8_t* colours) {
    static const uint8_t kStart[5][6] = {
        {0x00, 0x10, 0x08, 0x18, 0x20, 0x30}, {0x28, 0x38, 0x40, 0x50, 0x48, 0x58}, {0x60, 0x70, 0x68, 0x78, 0x80, 0x90},
        {0x88, 0x98, 0xa0, 0xb0, 0xa8, 0xb8}, {0xc0, 0xd0, 0xc8, 0xd8, 0xe0, 0xf0}};
    static const uint8_t kPair[6][2] = {{0, 2}, {2, 1}, {1, 3}, {3, 0}, {0, 1}, {2, 3}};
    for (uint32_t s = 0; s < 6; ++s) {
        uint8_t* p = const_cast<uint8_t*>(section(f, s));
        if (!p || size_t(f.data() + f.size() - p) < kChain) continue;
        for (int level = 0; level < 5; ++level)
            for (int g = 0; g < 6; ++g)
                for (int t = 0; t < 8; ++t) {
                    uint8_t* q = p + kPalette + (size_t(kStart[level][g]) + t) * 4;
                    for (int c = 0; c < 3; ++c) q[c] = uint8_t((colours[kPair[g][0] * 3 + c] * (8 - t) + colours[kPair[g][1] * 3 + c] * t) / 8);
                    q[3] = uint8_t(128 - level * 32);
                }
    }
}

const uint8_t* paintRow(const std::vector<uint8_t>& line, int model, int variant, int colours) {
    if (line.size() < 0x20) return nullptr;
    const size_t table = u32(&line[0x1c]);
    if (table + 252 * 12 > line.size()) return nullptr;
    auto row = [&](int set) { return &line[table + size_t(model < 12 ? model * 18 + variant * 3 + set : (model - 12) * 6 + 216 + set) * 12]; };
    const uint8_t* p = row(colours);
    return std::any_of(p, p + 12, [](uint8_t c) { return c != 0; }) ? p : row(0);
}

uint32_t premultiplied(uint32_t c) {
    const uint32_t a = c >> 24;
    uint32_t out = a << 24;
    for (int s = 0; s < 24; s += 8) out |= ((c >> s & 255) * a / 255) << s;
    return out;
}
void premultiply(Page& p) {
    for (uint32_t& c : p.px) c = premultiplied(c);
}
// Both pools saw the same strips, so their pages line up texel for texel.
void layOver(Page& under, const Page& over) {
    for (size_t i = 0; i < under.px.size() && i < over.px.size(); ++i) {
        const uint32_t u = premultiplied(under.px[i]), o = premultiplied(over.px[i]), rest = 255 - (o >> 24);
        uint32_t out = 0;
        for (int s = 0; s < 32; s += 8) out |= std::min(255u, (o >> s & 255) + (u >> s & 255) * rest / 255) << s;
        under.px[i] = out;
    }
}

// The outline on the ground is made of convex pieces, whose corners run either way round.
void readShadow(const std::vector<uint8_t>& f, size_t o, std::vector<Vec3>& out) {
    for (uint32_t n; o + 4 <= f.size() && (n = f[o + 2]) != 0; o = (o + 4 + n * 6 + 15) & ~size_t(15)) {
        if (o + 4 + n * 6 > f.size()) return;
        std::vector<Vec3> c(n);
        for (uint32_t i = 0; i < n; ++i) c[i] = {s16(&f[o + 4 + i * 6]) / 256.f, 0, -s16(&f[o + 8 + i * 6]) / 256.f};
        float area = 0;
        for (uint32_t i = 0; i < n; ++i) area += c[i].x * c[(i + 1) % n].z - c[(i + 1) % n].x * c[i].z;
        if (area > 0) std::reverse(c.begin(), c.end());
        for (uint32_t i = 2; i < n; ++i) out.insert(out.end(), {c[0], c[i - 1], c[i]});
        for (uint32_t i = 0; i < n; ++i) {
            const Vec3 a = c[i], b = c[(i + 1) % n], low{0, 1, 0};
            out.insert(out.end(), {a, a + low, b, b, a + low, b + low});
        }
    }
}

struct MovingPart { int model, slot; Car::Moving::Kind kind; int part, glass; Vec3 pivot; float turn, yaw; };  // 1/16 m, disc axes
const MovingPart kMoving[] = {
    {4, 0, Car::Moving::Popup, 15, -1, {-9.68f, -5.0336f, 46.888f}, 0.6109f, -0.192f},
    {4, 1, Car::Moving::Popup, 16, -1, {9.68f, -5.0336f, 46.888f}, 0.6109f, 0.192f},
    {5, 0, Car::Moving::Popup, 15, -1, {-9.68f, -4.5536f, 46.888f}, 0.6109f, -0.192f},
    {5, 1, Car::Moving::Popup, 16, -1, {9.68f, -4.5536f, 46.888f}, 0.6109f, 0.192f},
    {8, 0, Car::Moving::Popup, 15, -1, {0, -4.3104f, 51.4272f}, 0.5585f, 0},
    {16, 0, Car::Moving::Steering, 14, -1, {0, -6.7504f, 11.7776f}, 1.2217f, 0},
    {17, 0, Car::Moving::Steering, 14, 15, {0, -9.1392f, 18.0656f}, 0.2443f, 0},
};
constexpr uint32_t kInside = 14;  // of the models that have one

}  // namespace

bool Car::load(Disc& files, int model, int variant, int rims, int colours, const std::vector<uint8_t>& line, const uint8_t* own, int number) {
    if (model < 0 || model >= kModels || variant < 0 || variant >= kVariants || rims < 0 || rims >= kVariants || colours < 0 || colours >= 6) return false;
    const int base = 269 + model * 10;
    std::vector<uint8_t> geo, skin, paint, rimTex;
    if (!files.load(base, geo) || !files.load(base + 1 + variant, skin) || !files.load(base + 4 + variant, paint) || !files.load(base + 7 + rims, rimTex) || geo.size() < 32) return false;
    const size_t measures = u32(&geo[4]), bodySec = u32(&geo[8]), wheelSec = u32(&geo[20]);
    if (measures + 0x70 > geo.size()) return false;
    readShadow(geo, u32(&geo[12]), shadow);
    info.assign(&geo[measures], &geo[measures] + 0x70);
    for (int i = 0; i < 4; ++i) {
        const uint8_t* p = &geo[measures + 0x20 + i * 16];
        wheelPos[i] = {f32(p), -f32(p + 4), -f32(p + 8)};
    }

    Strips all, sBody, sBodyLamps, sGlass, sInside, sHub[4], sWheel[4], sDisc[4], sMoving[2], sMovingLamps[2], sMovingGlass[2];
    if (!partStrips(geo, bodySec, 0, all)) return false;
    sortOut(all, sBody, sBodyLamps);
    partStrips(geo, bodySec, 1, sGlass);
    if (model < 16) partStrips(geo, bodySec, kInside, sInside);
    for (uint32_t i = 0; i < 4; ++i) {
        partStrips(geo, bodySec, 6 + i, sHub[i]);
        all.clear();
        partStrips(geo, wheelSec, i, all);
        sortOut(all, sWheel[i], sDisc[i]);
    }
    for (const MovingPart& m : kMoving) {
        if (m.model != model) continue;
        Moving& out = moving[m.slot];
        out.kind = m.kind;
        out.pivot = Vec3{m.pivot.x, -m.pivot.y, -m.pivot.z} * (1 / 16.f);
        out.turn = m.turn;
        out.yaw = m.yaw;
        all.clear();
        partStrips(geo, bodySec, uint32_t(m.part), all);
        sortOut(all, sMoving[m.slot], sMovingLamps[m.slot]);
        if (m.glass >= 0) partStrips(geo, bodySec, uint32_t(m.glass), sMovingGlass[m.slot]);
    }

    if (const uint8_t* row = own ? own : paintRow(line, model, variant, colours)) mixPaint(paint, row);
    // The body is painted first and then covered with decals and baked shading; windows
    // are left out of both. The glass has a frame, drawn with the body, and its panes.
    TexturePool painted, decals, frame, panes, detail, wheels;
    auto build = [](TexturePool& pool, std::initializer_list<const Strips*> users, const GsMem& gs) {
        for (const Strips* s : users) collectTextures(pool, *s);
        pool.build(gs);
        return pool.pages.size() == 1;
    };
    const std::initializer_list<const Strips*> bodyUsers{&sBody, &sMoving[0], &sMoving[1]}, glassUsers{&sGlass, &sMovingGlass[0], &sMovingGlass[1]};
    bool ok = true;
    const uint8_t* const plate[2] = {files.digit(number % 10), files.digit(number / 10 % 10)};
    { GsMem gs; uploadSection(gs, skin, 0); uploadPaint(gs, paint, 0, plate); ok &= build(painted, bodyUsers, gs); }
    {
        GsMem gs;
        uploadSection(gs, skin, 4);
        ok &= build(decals, bodyUsers, gs);
        ok &= build(detail, {&sBodyLamps, &sMovingLamps[0], &sMovingLamps[1], &sHub[0], &sHub[1], &sHub[2], &sHub[3], &sInside}, gs);
    }
    { GsMem gs; uploadSection(gs, skin, 8); uploadPaint(gs, paint, 4); ok &= build(frame, glassUsers, gs); }
    { GsMem gs; uploadSection(gs, skin, 10); ok &= build(panes, glassUsers, gs); }
    {
        GsMem gs;
        uploadSection(gs, rimTex, 0);
        ok &= build(wheels, {&sWheel[0], &sWheel[1], &sWheel[2], &sWheel[3], &sDisc[0], &sDisc[1], &sDisc[2], &sDisc[3]}, gs);
    }
    if (!ok) return false;

    const Strips none;
    emit(sBody, painted, none, detail, body);
    emit(sGlass, frame, none, detail, glass);
    emit(sInside, detail, sBodyLamps, detail, inside);
    for (int i = 0; i < 4; ++i) {
        emit(sHub[i], detail, none, detail, hub[i]);
        emit(sWheel[i], wheels, sDisc[i], wheels, wheel[i]);
    }
    for (int i = 0; i < 2; ++i) {
        emit(sMoving[i], painted, sMovingLamps[i], detail, moving[i].part);
        emit(sMovingGlass[i], frame, none, detail, moving[i].glass);
    }
    layOver(painted.pages[0], decals.pages[0]);
    emitCovers(sBody, painted, painted.pages[0], body);
    for (int i = 0; i < 2; ++i) emitCovers(sMoving[i], painted, painted.pages[0], moving[i].part);
    opaqueFirst(painted.pages[0], body);
    for (Page* p : {&frame.pages[0], &panes.pages[0], &detail.pages[0], &wheels.pages[0]}) premultiply(*p);
    bodyTex = std::move(painted.pages[0]);
    detailTex = std::move(detail.pages[0]);
    wheelTex = std::move(wheels.pages[0]);
    frameTex = std::move(frame.pages[0]);
    paneTex = std::move(panes.pages[0]);
    return !body.indices.empty();
}

bool Car::loadRepaints(Disc& files, int model, int livery, int rims, int number, Repaint& outBody, Repaint& outFrame) {
    // The gradients are sums of the four colours, so painting the car in black, then in three
    // of them as pure red, green and blue, then in the fourth, tells each texel's shares.
    static const uint8_t kRows[3][12] = {{}, {255, 0, 0, 0, 255, 0, 0, 0, 255, 0, 0, 0}, {0, 0, 0, 0, 0, 0, 0, 0, 0, 255, 0, 0}};
    static const std::vector<uint8_t> none;
    Car worn[3];
    for (int i = 0; i < 3; ++i)
        if (!worn[i].load(files, model, livery, i ? 0 : rims, 0, none, kRows[i], number)) return false;
    for (int part = 0; part < 2; ++part) {
        Page* pages[3];
        for (int i = 0; i < 3; ++i) pages[i] = part ? &worn[i].frameTex : &worn[i].bodyTex;
        Repaint& out = part ? outFrame : outBody;
        out.at.clear();
        out.share.clear();
        for (size_t t = 0; t < pages[0]->px.size(); ++t) {
            const uint32_t base = pages[0]->px[t], three = pages[1]->px[t], last = pages[2]->px[t];
            uint32_t share = 0;
            for (int k = 0; k < 3; ++k) share |= ((three >> 8 * k & 255) - (base >> 8 * k & 255)) << 8 * k;
            share |= ((last & 255) - (base & 255)) << 24;
            if (!share) continue;
            out.at.push_back(uint32_t(t));
            out.share.push_back(share);
        }
        out.base = std::move(*pages[0]);
    }
    *this = std::move(worn[0]);
    return true;
}

void Car::Repaint::paint(const uint8_t* c, Page& out) const {
    if (out.px.size() != base.px.size()) out = base;
    for (size_t i = 0; i < at.size(); ++i) {
        const uint32_t s = share[i], b = base.px[at[i]], w[4] = {s & 255, s >> 8 & 255, s >> 16 & 255, s >> 24};
        uint32_t p = b & 0xff000000;
        for (int k = 0; k < 3; ++k)
            p |= std::min(255u, (b >> 8 * k & 255) + ((w[0] * c[k] + w[1] * c[3 + k] + w[2] * c[6 + k] + w[3] * c[9 + k]) * 257 + 32768 >> 16)) << 8 * k;
        out.px[at[i]] = p;
    }
}

// A model of its own, as the showroom's engines are: `parts`, where its table of parts begins
// in `f`; `gs`, with what it wears already sent there.
static bool loadModel(const std::vector<uint8_t>& f, size_t parts, const GsMem& gs, Car::Part& part, Page& tex) {
    if (parts + 4 > f.size()) return false;
    const uint32_t nparts = u32(&f[parts]);
    if (parts + 4 + size_t(nparts) * 8 > f.size()) return false;
    Strips all, none;
    for (uint32_t i = 0; i < nparts; ++i) {
        if (u32(&f[parts + 4 + size_t(i) * 8]) < 4 + nparts * 8) continue;
        partStrips(f, parts, i, all);
    }
    if (all.empty()) return false;

    TexturePool pool;
    collectTextures(pool, all);
    pool.build(gs);
    if (pool.pages.size() != 1) return false;

    emit(all, pool, none, pool, part);
    premultiply(pool.pages[0]);
    tex = std::move(pool.pages[0]);
    return !part.indices.empty();
}

bool Car::loadEngine(Disc& files, int engine, Part& part, Page& tex) {
    part = {};
    tex = {};
    if (engine < 0 || engine >= kEngines) return false;
    std::vector<uint8_t> f;
    if (!files.load(542 + engine, f) || f.size() < 12) return false;
    if (u32(f.data()) < 2 || u32(&f[8]) >= f.size()) return false;
    GsMem gs;
    uploadSection(gs, f, 1);
    return loadModel(f, u32(&f[4]), gs, part, tex);
}

bool Car::loadAward(Disc& files, int file, Part& part, Page& tex) {
    part = {};
    tex = {};
    std::vector<uint8_t> f, pictures;
    if (!files.load(file, f) || !files.load(file + 1, pictures) || pictures.empty()) return false;
    GsMem gs;
    gs.upload(pictures.data(), pictures.size());
    return loadModel(f, 0, gs, part, tex);
}

}  // namespace rrv
