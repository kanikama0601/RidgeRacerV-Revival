// Course files: archive of {geometry, sky, texture uploads}. The geometry is the
// VIF1 packets the PS2 fed to VU1, kept in blocks of four passes each.
#include "data/course.h"

#include <algorithm>
#include <memory>
#include <functional>

#include "data/bytes.h"

namespace rrv {
namespace {

// What VU1 memory holds for the draw in progress, by unpack address.
struct Unpacked { const uint8_t* p = nullptr; uint32_t num = 0; int fmt = 0; };

struct Packet {
    Unpacked at0, pos, uv, col;        // strips
    Unpacked inst, colTop, colBottom;  // billboards
    Unpacked phases;                   // of blinking strips
    const uint8_t *glare = nullptr, *star = nullptr;  // a glare's colour, and how strong its star is
    uint64_t tex0 = 0, clamp = 0, alpha = 0, sharp = 0;
    TexturePool::Key texture() const { return {tex0, clamp | sharp}; }
    Vec3 origin, from;                 // from: see Course::Mirror
    int side = 0;                      // the half of VU1's memory in use
    const uint8_t* low[2][8] = {};     // what was last put in each half's first places
};

size_t unpackSize(int fmt, uint32_t num) {
    const int comps = ((fmt >> 2) & 3) + 1, vl = fmt & 3;
    const size_t bits = vl == 3 ? 16 : size_t(32 >> vl) * comps;
    return (bits * num / 8 + 3) & ~size_t(3);
}

Vec3 toWorld(const Vec3& origin, const uint8_t* p) {  // 1/16 world units; 16 units = 1 m
    return {(s16(p) / 16.f + origin.x) / 16, -(s16(p + 2) / 16.f + origin.y) / 16, -(s16(p + 4) / 16.f + origin.z) / 16};
}

// Calls `fn(program, packet)` at every microprogram start of one VIF chain.
void walkVif(const uint8_t* p, size_t size, const std::function<void(int, const Packet&)>& fn) {
    Packet k;
    for (size_t o = 0; o + 4 <= size;) {
        const uint32_t c = u32(p + o);
        const int cmd = (c >> 24) & 0x7f;
        const uint32_t num = ((c >> 16) & 255) ? (c >> 16) & 255 : 256, imm = c & 0xffff;
        o += 4;
        if ((cmd & 0x60) == 0x60) {
            const int fmt = cmd & 15;
            const size_t n = unpackSize(fmt, num);
            if (o + n > size) return;
            const Unpacked u{p + o, num, fmt};
            const int addr = imm & 0x3ff;
            if (addr == 0x39b && fmt == 8) k.origin = {f32(p + o), f32(p + o + 4), f32(p + o + 8)};
            else if (addr == 0x398) k.tex0 = u64(p + o);
            else if (addr == 0x0c && fmt == 8) k.from = {f32(p + o), f32(p + o + 4), f32(p + o + 8)};
            else if (addr == 0x3b3) k.glare = p + o;
            else if (addr == 0x3b8) k.star = p + o;
            else if (addr == 0) k.at0 = u;
            else if (fmt == 9 && (addr == 0x0c || addr == 0x08 || addr == 0x12 || addr == 0x13 || addr == 0x01)) k.pos = u;
            else if (fmt == 5 && (addr == 0x52 || addr == 0x25 || addr == 0x5b || addr == 0x05)) k.uv = u;
            else if (fmt == 9 && addr == 0x09) k.inst = u;
            else if (fmt == 1 && addr == 0xa3) k.phases = u;
            else if (fmt == 10 && addr == 0x24) k.colTop = u;
            else if (fmt == 10 && addr == 0x3f) k.colBottom = u;
            else if (fmt == 10) k.col = u;
            if (addr < 8) k.low[k.side][addr] = p + o;
            o += n;
        } else if (cmd == 0x50 || cmd == 0x51) {
            const size_t n = size_t(imm ? imm : 65536) * 16;
            if (o + n > size) return;
            for (size_t q = 16; q + 16 <= n; q += 16) {  // one A+D tag, then registers
                if (p[o + q + 8] == 8) k.clamp = u64(p + o + q);
                if (p[o + q + 8] == 0x14) k.sharp = p[o + q] & 0x20 ? 0 : TexturePool::kSharp;
                if (p[o + q + 8] == 0x42) k.alpha = u64(p + o + q);
            }
            o += n;
        } else if (cmd == 0x4a) {
            o += size_t(num) * 8;
        } else if (cmd == 0x20) {
            o += 4;
        } else if (cmd == 0x30 || cmd == 0x31) {
            o += 16;
        } else if (cmd == 0x14 || cmd == 0x15) {
            fn(int(imm), k);
            k.col = k.inst = k.colTop = k.colBottom = k.pos = k.uv = Unpacked{};
            k.side ^= 1;
        }
    }
}

TexturePool::Bounds uvBounds(const uint8_t* uv, uint32_t n, float w, float h) {
    TexturePool::Bounds b{1e9f, 1e9f, -1e9f, -1e9f};
    for (uint32_t i = 0; i < n; ++i) {
        const float x = s16(uv + i * 4) * w / 4096, y = s16(uv + i * 4 + 2) * h / 4096;
        b = {std::min(b.x0, x), std::min(b.y0, y), std::max(b.x1, x), std::max(b.y1, y)};
    }
    return b;
}

// Faces a centimetre from one another (windows on their walls, the two sides of a sign or a
// guard rail) come out of a 24-bit depth buffer in either order from some 100 m on. One of
// each such two is marked with the way out, for the shader to hold them apart by the distance.
class Apart {
public:
    void add(uint32_t first, uint32_t count) { strips_.push_back({first, count}); }
    void mark(std::vector<Vertex>& vertices);

private:
    static constexpr float kClose = 0.05f, kLeast = 0.0004f;  // metres; places come in 1/256 m
    struct Strip { uint32_t first, count; float area = 0; bool above = false, below = false; };  // others lie there
    struct Face { Vec3 at[3], n, lo, hi; uint32_t strip; float sign; };  // sign: n to the strip's own way round
    struct Pair { uint32_t a, b; bool above; };  // b lies above a, as a's first face with it is turned
    static bool overlap(const Face& a, const Face& b, float& height);
    std::vector<Strip> strips_;
    struct Span { float from, to, left, right, bottom, top; Vec3 n; uint32_t face; };
    std::vector<Face> faces_;
    std::vector<Span> order_;
};

float along(const Vec3& v, int k) { return k == 0 ? v.x : k == 1 ? v.y : v.z; }

// Whether they cover one another seen along a's normal; `height`: how far b is above a there.
bool Apart::overlap(const Face& a, const Face& b, float& height) {
    const int drop = std::fabs(a.n.x) > std::fabs(a.n.y) ? (std::fabs(a.n.x) > std::fabs(a.n.z) ? 0 : 2) : std::fabs(a.n.y) > std::fabs(a.n.z) ? 1 : 2;
    const int u = (drop + 1) % 3, v = (drop + 2) % 3;
    Vec3 poly[8], next[8];
    int n = 3;
    std::copy(b.at, b.at + 3, poly);
    const float turn = along(a.n, drop) > 0 ? 1.f : -1.f;
    for (int e = 0; e < 3 && n; ++e) {
        const Vec3 p = a.at[e], d = a.at[(e + 1) % 3] - p;
        const float per = turn / std::sqrt(along(d, u) * along(d, u) + along(d, v) * along(d, v) + 1e-12f);
        auto inside = [&](const Vec3& q) { return (along(d, u) * (along(q, v) - along(p, v)) - along(d, v) * (along(q, u) - along(p, u))) * per - 0.01f; };
        int m = 0;
        for (int i = 0; i < n; ++i) {
            const Vec3 &q = poly[i], &r = poly[(i + 1) % n];
            const float s = inside(q), t = inside(r);
            if (s >= 0) next[m++] = q;
            if ((s >= 0) != (t >= 0)) next[m++] = q + (r - q) * (s / (s - t));
        }
        std::copy(next, next + m, poly);
        n = m;
    }
    if (n < 3) return false;
    Vec3 mid{};
    for (int i = 0; i < n; ++i) mid = mid + poly[i];
    height = dot(mid * (1.f / float(n)) - a.at[0], a.n);
    return true;
}

void Apart::mark(std::vector<Vertex>& vertices) {
    faces_.clear();
    auto place = [&](uint32_t i) { const Vertex& v = vertices[i]; return Vec3{v.x, v.y, v.z}; };
    for (uint32_t s = 0; s < strips_.size(); ++s)
        for (uint32_t i = 2; i < strips_[s].count; ++i) {
            Face f;
            const uint32_t at = strips_[s].first + i;
            f.at[0] = place(at - 2); f.at[1] = place(at - 1); f.at[2] = place(at);
            const Vec3 n = cross(f.at[1] - f.at[0], f.at[2] - f.at[0]);
            const float twice = std::sqrt(dot(n, n));
            if (twice < 1e-4f) continue;
            strips_[s].area += twice;
            f.n = n * (1 / twice);
            f.sign = i & 1 ? -1.f : 1.f;
            f.strip = s;
            f.lo = {std::min({f.at[0].x, f.at[1].x, f.at[2].x}), std::min({f.at[0].y, f.at[1].y, f.at[2].y}), std::min({f.at[0].z, f.at[1].z, f.at[2].z})};
            f.hi = {std::max({f.at[0].x, f.at[1].x, f.at[2].x}), std::max({f.at[0].y, f.at[1].y, f.at[2].y}), std::max({f.at[0].z, f.at[1].z, f.at[2].z})};
            faces_.push_back(f);
        }
    // Only faces near one another along the block's longer side are compared, by little at first.
    Vec3 lo{1e9f, 0, 1e9f}, hi{-1e9f, 0, -1e9f};
    for (const Face& f : faces_) {
        lo = {std::min(lo.x, f.lo.x), 0, std::min(lo.z, f.lo.z)};
        hi = {std::max(hi.x, f.hi.x), 0, std::max(hi.z, f.hi.z)};
    }
    const int longer = hi.x - lo.x > hi.z - lo.z ? 0 : 2, other = 2 - longer;
    order_.clear();
    for (uint32_t i = 0; i < faces_.size(); ++i) {
        const Face& f = faces_[i];
        order_.push_back({along(f.lo, longer), along(f.hi, longer) + kClose, along(f.lo, other), along(f.hi, other) + kClose, f.lo.y, f.hi.y + kClose, f.n, i});
    }
    std::sort(order_.begin(), order_.end(), [](const Span& a, const Span& b) { return a.from < b.from; });
    std::vector<Pair> pairs;
    for (size_t i = 0; i < order_.size(); ++i) {
        const Span& s = order_[i];
        for (size_t j = i + 1; j < order_.size() && order_[j].from <= s.to; ++j) {
            const Span& t = order_[j];
            if (int(t.left > s.right) | int(s.left > t.right) | int(t.bottom > s.top) | int(s.bottom > t.top)) continue;
            const float facing = dot(s.n, t.n);
            if (std::fabs(facing) < 0.995f) continue;
            // Side by side they only touch: to cover one another they share two directions.
            constexpr float kShared = kClose + 0.01f;
            if (int(std::min(s.to, t.to) - t.from < kShared) + int(std::min(s.right, t.right) - std::max(s.left, t.left) < kShared) +
                    int(std::min(s.top, t.top) - std::max(s.bottom, t.bottom) < kShared) > 1) continue;
            const Face &a = faces_[s.face], &b = faces_[t.face];
            if (a.strip == b.strip) continue;
            float height;
            if (!overlap(a, b, height) || std::fabs(height) > kClose || std::fabs(height) < kLeast) continue;
            const bool above = height * a.sign > 0;            // b, over a
            const bool under = height * a.sign > 0 == facing * a.sign * b.sign > 0;  // a, under b as b is turned
            (above ? strips_[a.strip].above : strips_[a.strip].below) = true;
            (under ? strips_[b.strip].below : strips_[b.strip].above) = true;
            pairs.push_back({a.strip, b.strip, above});
        }
    }
    // Between two others a strip stays. Of two outer ones the smaller goes: what shows past the
    // edge of the one that went is then the other, never a gap.
    std::vector<uint8_t> goes(strips_.size(), 0);
    auto outer = [&](const Strip& s) { return s.above != s.below; };
    for (const Pair& p : pairs) {
        const Strip &a = strips_[p.a], &b = strips_[p.b];
        const bool first = a.area < b.area || (a.area == b.area && p.a > p.b);
        if (outer(a) && (!outer(b) || first)) goes[p.a] = 1;
        if (outer(b) && (!outer(a) || !first)) goes[p.b] = 1;
    }
    std::vector<Vec3> out;
    for (size_t s = 0; s < strips_.size(); ++s) {
        if (!goes[s]) continue;
        const Strip& t = strips_[s];
        out.assign(t.count, Vec3{});
        for (uint32_t i = 2; i < t.count; ++i) {
            const Vec3 a = place(t.first + i - 2);
            const Vec3 n = norm(cross(place(t.first + i - 1) - a, place(t.first + i) - a) + Vec3{0, 1e-9f, 0}) * ((i & 1 ? -1.f : 1.f) * (t.above ? -1.f : 1.f));
            for (uint32_t k = i - 2; k <= i; ++k) out[k] = out[k] + n;
        }
        for (uint32_t i = 0; i < t.count; ++i) {
            const Vec3 o = out[i];
            const float most = std::max({std::fabs(o.x), std::fabs(o.y), std::fabs(o.z)});
            if (most <= 0) continue;
            auto digit = [&](float k) { return int(std::lround(k / most * 2)) + 2; };
            vertices[t.first + i].a = uint8_t(Course::kOutwards + digit(o.x) + 5 * digit(o.y) + 25 * digit(o.z));
        }
    }
    strips_.clear();
}

}  // namespace

bool Course::load(const std::vector<uint8_t>& file, const Boards::Source* signs) {
    const uint8_t* d = file.data();
    if (file.size() < 64 || u32(d) != 3) return false;
    const size_t geo = u32(d + 4), skyOff = u32(d + 8), tex = u32(d + 12);
    if (geo >= skyOff || skyOff >= tex || tex >= file.size()) return false;
    auto gs = std::make_unique<GsMem>();
    gs->upload(d + tex, file.size() - tex);
    // Without its boards the course can still be driven.
    if (!signs || !boards.load(*signs, *gs)) boards = Boards{};
    return loadParts(d + geo, skyOff - geo, d + skyOff, tex - skyOff, *gs);
}

bool Course::loadParts(const uint8_t* g, size_t gsize, const uint8_t* s, size_t ssize, const GsMem& gs) {
    if (!g || gsize < 12) return false;
    vertices.clear();
    mirrors.clear();
    mirrorTex = Page{};
    indices.clear();
    blocks.clear();
    textures = TexturePool{};
    sky.clear();
    skyClouds = skySun = 0;
    cloudPage = -1;
    visible.clear();
    solid_.clear();
    boxes_.clear();
    stats = Stats{};
    watchedFrom_ = Vec3{};
    sinceCut_ = 0;
    turn_ = 0;

    sections = u16(g);
    firstPoint = -s16(g + 2);
    const uint32_t count = u32(g + 4), table = u32(g + 8);
    if (size_t(table) + size_t(count) * 64 > gsize || 12 + size_t(sections) * 32 > gsize) return false;

    visible.assign(size_t(sections) * 8, {});
    for (size_t i = 0; i < visible.size(); ++i) {
        const uint32_t o = u32(g + 12 + i * 4);
        if (size_t(o) + 8 > gsize) return false;
        const uint32_t n = u32(g + o);
        if (size_t(o) + 8 + size_t(n) * 2 > gsize) return false;
        for (uint32_t k = 0; k < n; ++k) {
            const uint16_t b = u16(g + o + 8 + k * 2);
            if (b < count) visible[i].push_back(b);
        }
    }

    // Two walks over the same packets: first collect texture use, then emit.
    auto forEach = [&](const std::function<void(uint32_t, int, int, const Packet&)>& fn) {
        for (uint32_t b = 0; b < count; ++b)
            for (int pass = 0; pass < 4; ++pass) {
                const uint8_t* t = g + table + b * 64 + pass * 16;
                const size_t n = size_t(u32(t) & 0xffff) * 16, o = u32(t + 4);
                if (!n || o + n > gsize) continue;
                walkVif(g + o, n, [&](int prog, const Packet& k) { fn(b, pass, prog, k); });
            }
    };
    auto isStrip = [](int prog, const Packet& k) {
        return (prog == 0x12 || prog == 0x0e || prog == 0x0c) && k.at0.fmt == 12 && k.pos.p && k.uv.p && k.pos.num == k.uv.num;
    };
    // Windows that mirror are drawn as they are, and then once more with the reflection.
    constexpr uint64_t kPlain = 0x2a, kReflection = 0x2004700621412300u;
    constexpr int kReflect = 0x14;
    // Lights that face the camera: two corners, their uv, when they blink, the place.
    auto isLight = [](int pass, int prog, const Packet& k) {
        const uint8_t* const* p = k.low[k.side];
        return pass == 3 && prog == 0x0e && p[1] && p[3] && p[5] && p[6];
    };
    auto isBoard = [](int prog, const Packet& k) {
        return prog == 0x18 && k.pos.p && k.pos.num == 4 && k.uv.p && k.uv.num == 4 && k.inst.p;
    };
    auto dims = [](uint64_t t, int& w, int& h) { w = 1 << ((t >> 26) & 15); h = 1 << ((t >> 30) & 15); };
    // Splits a packet into strips using the GIF tags at address 0.
    auto strips = [](const Packet& k, const std::function<void(uint32_t, uint32_t)>& fn) {
        uint32_t first = 0;
        for (uint32_t i = 0; i < k.at0.num; ++i) {
            const uint32_t tag = u32(k.at0.p + i * 16), n = tag & 0x7fff;
            if (!n || first + n > k.pos.num) break;
            fn(first, n);
            first += n;
            if (tag & 0x8000) break;
        }
    };

    size_t vertexCount = 0, indexCount = 0;
    forEach([&](uint32_t, int pass, int prog, const Packet& k) {
        int w, h;
        dims(k.tex0, w, h);
        if (isLight(pass, prog, k)) {
            textures.add(k.texture(), uvBounds(k.low[k.side][3], 2, w, h));
            vertexCount += 4;
            indexCount += 6;
        } else if (isStrip(prog, k)) {
            if (boards.panel(k.tex0) >= 0) return;
            strips(k, [&](uint32_t f, uint32_t n) {
                textures.add(k.texture(), uvBounds(k.uv.p + f * 4, n, w, h));
                vertexCount += n;
                indexCount += n > 2 ? (n - 2) * 3 : 0;
            });
        } else if (isBoard(prog, k)) {
            textures.add(k.texture(), uvBounds(k.uv.p, 4, w, h));
            vertexCount += k.inst.num * 4;
            indexCount += k.inst.num * 6;
        }
    });
    // Sky: model 0 is the clouds, 1 the gradient dome, 2 the sun's glow.
    auto skyModel = [&](uint32_t i, const std::function<void(int, const Packet&)>& fn) {
        if (!s || ssize < 16 + size_t(i + 1) * 16 || i >= u32(s)) return;
        const size_t n = size_t(u32(s + 16 + i * 16) & 0xffff) * 16, o = u32(s + 20 + i * 16);
        if (o + n <= ssize) walkVif(s + o, n, fn);
    };
    skyModel(0, [&](int prog, const Packet& k) {
        if (prog != 6 || !k.pos.p || !k.uv.p) return;
        int w, h;
        dims(k.tex0, w, h);
        textures.add({k.tex0, 5}, uvBounds(k.uv.p, k.uv.num, float(w), float(h)));
    });
    textures.build(gs);
    {
        const Sampler tex(gs, kReflection);
        mirrorTex = {tex.w, tex.h, true, {}};
        mirrorTex.px.resize(size_t(tex.w) * tex.h);
        for (int y = 0; y < tex.h; ++y)
            for (int x = 0; x < tex.w; ++x) mirrorTex.px[size_t(y) * tex.w + x] = tex(uint32_t(x), uint32_t(y));
    }
    // Exact sizes up front: growing these by doubling nearly exhausts the Vita's heap.
    vertices.reserve(vertexCount);
    indices.reserve(indexCount);

    auto skyStrips = [&](const Packet& k, const std::function<Vertex(uint32_t)>& make) {
        strips(k, [&](uint32_t f, uint32_t n) {
            for (uint32_t i = f + 2; i < f + n; ++i)
                for (uint32_t j = i - 2; j <= i; ++j) {
                    Vertex v = make(j);
                    const uint8_t* q = k.pos.p + j * 6;
                    v.x = float(s16(q)); v.y = -float(s16(q + 2)); v.z = -float(s16(q + 4));
                    this->sky.push_back(v);
                }
        });
    };
    auto plainSky = [&](int prog, const Packet& k) {
        if (prog != 4 || !k.pos.p || !k.col.p || k.at0.fmt != 12) return;
        skyStrips(k, [&](uint32_t i) {
            // Untextured colours are 0..255 for 1.0, so halve them into our 0x80 scale.
            const uint8_t* c = k.col.p + i * 3;
            const Page& pg = textures.pages[0];
            return Vertex{0, 0, 0, TexturePool::kWhiteTexel / pg.w, TexturePool::kWhiteTexel / pg.h,
                          uint8_t(c[0] / 2), uint8_t(c[1] / 2), uint8_t(c[2] / 2), 0x80, 0};
        });
    };
    skyModel(1, plainSky);
    skyClouds = uint32_t(this->sky.size());
    skyModel(0, [&](int prog, const Packet& k) {
        if (prog != 6 || !k.pos.p || !k.uv.p || k.at0.fmt != 12) return;
        int w, h;
        dims(k.tex0, w, h);
        const TexturePool::Place at = textures.place({k.tex0, 5}, uvBounds(k.uv.p, k.uv.num, float(w), float(h)));
        if (at.page < 0) return;
        cloudPage = at.page;
        skyStrips(k, [&](uint32_t i) {
            Vertex v{0, 0, 0, s16(k.uv.p + i * 4) * w / 4096.f * at.sx + at.ox, s16(k.uv.p + i * 4 + 2) * h / 4096.f * at.sy + at.oy, 0x80, 0x80, 0x80, 0x80, 0};
            if (k.col.p && i < k.col.num) { v.r = k.col.p[i * 3]; v.g = k.col.p[i * 3 + 1]; v.b = k.col.p[i * 3 + 2]; }
            return v;
        });
    });

    skySun = uint32_t(this->sky.size());
    skyModel(2, plainSky);

    blocks.assign(count, {});
    std::vector<std::vector<uint32_t>> bucket(size_t(pages()) * kLayers);
    uint32_t current = 0;
    uint32_t blockFirstVertex = 0;
    Apart apart;
    auto closeBlock = [&](uint32_t b) {
        apart.mark(vertices);
        Block& bl = blocks[b];
        bl.ranges.resize(bucket.size());
        for (size_t i = 0; i < bucket.size(); ++i) {
            bl.ranges[i] = {uint32_t(indices.size()), uint32_t(bucket[i].size()), 0, 0};
            indices.insert(indices.end(), bucket[i].begin(), bucket[i].end());
            bucket[i].clear();
        }
        Vec3 lo{1e9f, 1e9f, 1e9f}, hi{-1e9f, -1e9f, -1e9f};
        for (size_t i = blockFirstVertex; i < vertices.size(); ++i) {
            const Vertex& v = vertices[i];
            lo = {std::min(lo.x, v.x), std::min(lo.y, v.y), std::min(lo.z, v.z)};
            hi = {std::max(hi.x, v.x), std::max(hi.y, v.y), std::max(hi.z, v.z)};
        }
        if (blockFirstVertex < vertices.size()) {
            bl.centre = (lo + hi) * 0.5f;
            bl.radius = std::sqrt(dot(hi - lo, hi - lo)) * 0.5f + 4;
        }
        blockFirstVertex = uint32_t(vertices.size());
    };
    auto addStrip = [&](int page, Layer layer, uint32_t base, uint32_t n) {
        auto& out = bucket[size_t(page) * kLayers + layer];
        for (uint32_t i = 2; i < n; ++i) {
            const uint32_t a = base + i - 2, b = base + i - 1, c = base + i;
            if (i & 1) out.insert(out.end(), {b, a, c});
            else out.insert(out.end(), {a, b, c});
        }
    };

    // A light's brightness over time, in the glow shader's terms: it rises for 15 frames,
    // and is gone again at frame `end` of every `cycle`.
    auto blinking = [](Vertex v, int phase, int cycle, int end) {
        v.r = uint8_t(phase); v.g = uint8_t(cycle); v.b = uint8_t(end); v.a = cycle ? 0 : 255;
        return v;
    };
    uint32_t glareColour = 0;  // each glare keeps the last one's unless it brings its own
    uint8_t glareStar = 0;
    struct Drawn { uint32_t first, count, vertex; };
    std::vector<Drawn> walls[2];  // the last packet of mirroring walls in each half
    std::vector<std::pair<uint32_t, Mirror>> seen;  // by vertex

    forEach([&](uint32_t b, int pass, int prog, const Packet& k) {
        while (current < b) closeBlock(current++);
        int w, h;
        dims(k.tex0, w, h);
        if (pass == 2 && k.glare) glareColour = u32(k.glare);
        if (pass == 2 && k.star) glareStar = *k.star;
        if (pass == 2 && prog == 0x0c && k.at0.fmt == 9) {
            for (uint32_t i = 0; i < k.at0.num; ++i)
                blocks[b].glares.push_back({toWorld(k.origin, k.at0.p + i * 6), uint8_t(glareColour), uint8_t(glareColour >> 8), uint8_t(glareColour >> 16), uint8_t(glareColour >> 24), glareStar, 0});
        } else if (prog == kReflect) {
            if (!k.uv.p) return;
            for (const Drawn& s : walls[k.side])
                for (uint32_t i = 0; i < s.count && s.first + i < k.uv.num; ++i) {
                    const uint8_t* q = k.uv.p + (s.first + i) * 4;
                    seen.push_back({s.vertex + i, {s16(q) / 4096.f, s16(q + 2) / 4096.f, {k.from.x / 16, -k.from.y / 16, -k.from.z / 16}}});
                }
            walls[k.side].clear();
        } else if (isLight(pass, prog, k)) {
            const uint8_t* const* q = k.low[k.side];
            const TexturePool::Bounds uv = uvBounds(q[3], 2, w, h);
            const TexturePool::Place tp = textures.place(k.texture(), uv);
            if (tp.page < 0) { ++stats.badUv; return; }
            const Vec3 at = toWorld(k.origin, q[6]);
            const int phase = s16(q[5]), mode = s16(q[5] + 2);
            const uint32_t base = uint32_t(vertices.size());
            for (int c = 0; c < 4; ++c) {
                const uint8_t* corner = q[1] + (c & 1) * 6;
                const float x = s16(corner) / 256.f, y = -s16(q[1] + (c >> 1) * 6 + 2) / 256.f;
                const Vertex v{at.x, at.y + y, at.z, (c & 1 ? uv.x1 : uv.x0) * tp.sx + tp.ox, (c >> 1 ? uv.y1 : uv.y0) * tp.sy + tp.oy, 0, 0, 0, 0, x};
                vertices.push_back(blinking(v, phase, mode < 0 ? 0 : mode ? 120 : 90, 90));
            }
            addStrip(tp.page, kGlow, base, 4);
        } else if (isStrip(prog, k) && boards.panel(k.tex0) >= 0) {
            strips(k, [&](uint32_t f, uint32_t n) {
                std::vector<Vertex> strip;
                for (uint32_t i = f; i < f + n; ++i) {
                    const Vec3 p = toWorld(k.origin, k.pos.p + i * 6);
                    Vertex v{p.x, p.y, p.z, s16(k.uv.p + i * 4) * w / 4096.f, s16(k.uv.p + i * 4 + 2) * h / 4096.f, 0x80, 0x80, 0x80, 0x80, 0};
                    if (k.col.p && i < k.col.num) { v.r = k.col.p[i * 3]; v.g = k.col.p[i * 3 + 1]; v.b = k.col.p[i * 3 + 2]; }
                    strip.push_back(v);
                }
                boards.addPanel(boards.panel(k.tex0), strip);
            });
        } else if (isStrip(prog, k)) {
            const bool wall = k.alpha == kPlain && prog == 0x12;
            const uint8_t* phases = pass == 3 && prog == 0x0c ? k.phases.p : nullptr;
            uint32_t strip = 0;
            if (wall) walls[k.side].clear();
            strips(k, [&](uint32_t f, uint32_t n) {
                const TexturePool::Place at = textures.place(k.texture(), uvBounds(k.uv.p + f * 4, n, w, h));
                if (at.page < 0) { ++stats.badUv; return; }
                const uint32_t base = uint32_t(vertices.size());
                for (uint32_t i = f; i < f + n; ++i) {
                    const Vec3 p = toWorld(k.origin, k.pos.p + i * 6);
                    const float u = s16(k.uv.p + i * 4) * w / 4096.f * at.sx + at.ox, t = s16(k.uv.p + i * 4 + 2) * h / 4096.f * at.sy + at.oy;
                    Vertex v{p.x, p.y, p.z, u, t, 0x80, 0x80, 0x80, 0x80, 0};
                    if (k.col.p && i < k.col.num) { v.r = k.col.p[i * 3]; v.g = k.col.p[i * 3 + 1]; v.b = k.col.p[i * 3 + 2]; }
                    if (pass == 3) v = blinking(v, phases && strip < k.phases.num ? s16(phases + strip * 2) : 0, phases ? 60 : 0, 45);
                    vertices.push_back(v);
                }
                if (wall) walls[k.side].push_back({f, n, base});
                addStrip(at.page, pass == 3 ? kGlow : wall ? kMirror : at.layer, base, n);
                if (pass != 3) apart.add(base, n);
                ++strip;
                ++stats.strips;
            });
        } else if (isBoard(prog, k)) {
            const TexturePool::Place tp = textures.place(k.texture(), uvBounds(k.uv.p, 4, w, h));
            if (tp.page < 0) { ++stats.badUv; return; }
            for (uint32_t i = 0; i < k.inst.num; ++i) {
                const Vec3 at = toWorld(k.origin, k.inst.p + i * 6);
                const uint32_t base = uint32_t(vertices.size());
                for (int c = 0; c < 4; ++c) {
                    const uint8_t* q = k.pos.p + c * 6;
                    const float u = s16(k.uv.p + c * 4) * w / 4096.f * tp.sx + tp.ox, t = s16(k.uv.p + c * 4 + 2) * h / 4096.f * tp.sy + tp.oy;
                    Vertex v{at.x, at.y - s16(q + 2) / 256.f, at.z, u, t, 0x80, 0x80, 0x80, 0x80, s16(q) / 256.f};
                    const Unpacked& col = s16(q + 2) < -1 ? k.colBottom : k.colTop;
                    if (col.p && i < col.num) { v.r = col.p[i * 3]; v.g = col.p[i * 3 + 1]; v.b = col.p[i * 3 + 2]; }
                    vertices.push_back(v);
                }
                addStrip(tp.page, tp.layer == kOpaque ? kCutout : tp.layer, base, 4);
                ++stats.instances;
            }
        } else {
            ++stats.skipped;
        }
    });
    while (current < count) closeBlock(current++);

    // Order the vertices by page and layer, then block, so that each draw call
    // touches a small part of the buffer. Those that mirror go first: they have more data.
    // Each vertex's new place is worked out first and the vertices are then moved in place:
    // a sorted copy beside them (some 16 MB) is what runs the Vita's heap out.
    std::vector<uint32_t> moved(vertices.size(), ~0u);
    std::vector<size_t> order;
    for (int l = 0; l < kLayers; ++l)
        for (int p = 0; p < pages(); ++p) order.push_back(size_t(p) * kLayers + size_t(l));
    uint32_t mirroring = 0, kept = 0;
    for (size_t r : order) {
        for (Block& bl : blocks) {
            if (r >= bl.ranges.size()) continue;
            Range& range = bl.ranges[r];
            range.vertex = kept;
            for (uint32_t i = range.first; i < range.first + range.count; ++i) {
                uint32_t& to = moved[indices[i]];  // a vertex belongs to one strip, so to one range
                if (to == ~0u) to = kept++;
                indices[i] = to;
            }
            range.vertexEnd = kept;
        }
        if (r % kLayers == kMirror) mirroring = kept;
    }
    mirrors.assign(mirroring, {});
    for (const auto& m : seen)
        if (moved[m.first] < mirroring) mirrors[moved[m.first]] = m.second;
    // Vertices no strip uses go after the rest, and are dropped.
    const uint32_t used = kept;
    for (uint32_t& to : moved)
        if (to == ~0u) to = kept++;
    for (uint32_t i = 0; i < uint32_t(moved.size()); ++i)
        while (moved[i] != i) {
            const uint32_t to = moved[i];
            std::swap(vertices[i], vertices[to]);
            std::swap(moved[i], moved[to]);
        }
    std::vector<uint32_t>().swap(moved);
    vertices.resize(used);
    if (std::any_of(blocks.begin(), blocks.end(), [](const Block& b) { return !b.glares.empty(); })) {
        solid_.reserve(vertices.size());
        for (const Vertex& v : vertices) solid_.push_back({v.x, v.y, v.z});
        boxes_.assign(blocks.size(), {});
        constexpr uint32_t kPiece = 16 * 3;
        for (size_t b = 0; b < blocks.size(); ++b)
            for (size_t r = 0; r < blocks[b].ranges.size(); ++r) {
                const size_t layer = r % kLayers;
                if (layer == kSoft || layer == kGlow) continue;
                const Range& range = blocks[b].ranges[r];
                for (uint32_t at = 0; at < range.count; at += kPiece) {
                    Box box{range.first + at, std::min(kPiece, range.count - at), layer == kCutout, {1e9f, 1e9f, 1e9f}, {-1e9f, -1e9f, -1e9f}};
                    for (uint32_t i = box.first; i < box.first + box.count; ++i) {
                        const Vec3 v = solid_[indices[i]];
                        box.lo = {std::min(box.lo.x, v.x), std::min(box.lo.y, v.y), std::min(box.lo.z, v.z)};
                        box.hi = {std::max(box.hi.x, v.x), std::max(box.hi.y, v.y), std::max(box.hi.z, v.z)};
                    }
                    boxes_[b].push_back(box);
                }
            }
    }
    return !vertices.empty();
}

// Whether the way from `from` along `d`, all of it, meets the triangle of the indices from `i` on.
inline bool Course::crosses(Vec3 from, Vec3 d, uint32_t i) const {
    const Vec3 a = solid_[indices[i]], e = solid_[indices[i + 1]] - a, f = solid_[indices[i + 2]] - a;
    const Vec3 p = cross(d, f);
    const float det = dot(e, p);
    if (std::fabs(det) < 1e-6f) return false;
    const Vec3 t = from - a;
    const float u = dot(t, p) / det;
    if (u < 0 || u > 1) return false;
    const Vec3 q = cross(t, e);
    const float v = dot(d, q) / det, s = dot(f, q) / det;
    return v >= 0 && u + v <= 1 && s > 0 && s < 1;
}

float Course::clearView(Vec3 from, Vec3 to, const std::vector<uint16_t>& in, Glare& g) const {
    const Vec3 d = to - from;
    // What hid it the last time mostly still does, and one such triangle is enough.
    if (g.hidBlock >= 0) {
        if (crosses(from, d, g.hidAt) && std::find(in.begin(), in.end(), uint16_t(g.hidBlock)) != in.end()) return 0;
        g.hidBlock = -1;
    }
    const float perLength2 = 1 / dot(d, d);
    auto inverse = [](float k) { return 1 / (std::fabs(k) < 1e-6f ? 1e-6f : k); };
    const Vec3 r{inverse(d.x), inverse(d.y), inverse(d.z)};
    float clear = 1;
    for (uint16_t b : in) {
        const Block& bl = blocks[b];
        if (bl.radius <= 0) continue;
        const Vec3 c = bl.centre - from, off = c - d * clampf(dot(c, d) * perLength2, 0, 1);
        if (dot(off, off) > bl.radius * bl.radius) continue;
        for (const Box& box : boxes_[b]) {
            float in0 = 0, in1 = 1;
            auto misses = [&](float o, float k, float lo, float hi) {
                const float x = (lo - o) * k, y = (hi - o) * k;
                in0 = std::max(in0, std::min(x, y));
                in1 = std::min(in1, std::max(x, y));
                return in0 > in1;
            };
            if (misses(from.x, r.x, box.lo.x, box.hi.x) || misses(from.z, r.z, box.lo.z, box.hi.z) || misses(from.y, r.y, box.lo.y, box.hi.y)) continue;
            for (uint32_t i = box.first, end = i + box.count; i < end; i += 3) {
                if (!crosses(from, d, i)) continue;
                if (!box.holes) {
                    g.hidBlock = b;
                    g.hidAt = i;
                    return 0;
                }
                clear *= 0.5f;  // through leaves or a fence
            }
        }
        if (clear < 0.1f) return 0;
    }
    return clear;
}

void Course::watchGlares(Vec3 eye, Vec3 ahead, float reach, const std::vector<uint16_t>& seenBlocks) {
    if (solid_.empty()) return;
    const Vec3 moved = eye - watchedFrom_;
    watchedFrom_ = eye;
    if (dot(moved, moved) > 100) {  // to another camera
        sinceCut_ = 0;
        for (Block& b : blocks) for (Glare& g : b.glares) g.seen = 0;
    }
    // A few in turn, and more where there is a new view to fill.
    constexpr int kFew = 3, kMany = 12, kNew = 5;
    size_t near = 0;
    for (int pass = 0, left = sinceCut_ < kNew ? kMany : kFew; pass < 2 && left > 0; ++pass) {
        near = 0;
        for (uint16_t b : seenBlocks)
            for (Glare& g : blocks[b].glares) {
                const Vec3 d = g.at - eye;
                const float depth = dot(d, ahead), far = std::sqrt(dot(d, d));
                if (depth < 0.6f * far || depth > reach || far < kGlareNearer + 1) { g.seen = 0; continue; }
                const size_t i = near++;
                if (left <= 0 || (pass ? i >= turn_ : i < turn_)) continue;
                --left;
                const float now = clearView(eye, g.at - d * (kGlareNearer / far), seenBlocks, g);
                g.seen = sinceCut_ < kNew ? now : lerp(g.seen, now, 0.7f);
            }
    }
    turn_ = near ? (turn_ + size_t(sinceCut_ < kNew ? kMany : kFew)) % near : 0;
    ++sinceCut_;
}

}  // namespace rrv
