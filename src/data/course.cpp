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
    uint64_t tex0 = 0, clamp = 0;
    Vec3 origin;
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
            else if (addr == 0) k.at0 = u;
            else if (fmt == 9 && (addr == 0x0c || addr == 0x08 || addr == 0x12 || addr == 0x13 || addr == 0x01)) k.pos = u;
            else if (fmt == 5 && (addr == 0x52 || addr == 0x25 || addr == 0x5b || addr == 0x05)) k.uv = u;
            else if (fmt == 9 && addr == 0x09) k.inst = u;
            else if (fmt == 10 && addr == 0x24) k.colTop = u;
            else if (fmt == 10 && addr == 0x3f) k.colBottom = u;
            else if (fmt == 10) k.col = u;
            o += n;
        } else if (cmd == 0x50 || cmd == 0x51) {
            const size_t n = size_t(imm ? imm : 65536) * 16;
            if (o + n > size) return;
            for (size_t q = 16; q + 16 <= n; q += 16)  // one A+D tag, then registers
                if (p[o + q + 8] == 8) k.clamp = u64(p + o + q);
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

}  // namespace

bool Course::load(const std::vector<uint8_t>& file) {
    const uint8_t* d = file.data();
    if (file.size() < 64 || u32(d) != 3) return false;
    const size_t geo = u32(d + 4), sky = u32(d + 8), tex = u32(d + 12);
    if (geo >= sky || sky >= tex || tex >= file.size()) return false;

    const uint8_t* g = d + geo;
    const size_t gsize = sky - geo;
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

    auto gs = std::make_unique<GsMem>();
    gs->upload(d + tex, file.size() - tex);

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
    forEach([&](uint32_t, int, int prog, const Packet& k) {
        int w, h;
        dims(k.tex0, w, h);
        if (isStrip(prog, k)) {
            strips(k, [&](uint32_t f, uint32_t n) {
                textures.add({k.tex0, k.clamp}, uvBounds(k.uv.p + f * 4, n, w, h));
                vertexCount += n;
                indexCount += n > 2 ? (n - 2) * 3 : 0;
            });
        } else if (isBoard(prog, k)) {
            textures.add({k.tex0, k.clamp}, uvBounds(k.uv.p, 4, w, h));
            vertexCount += k.inst.num * 4;
            indexCount += k.inst.num * 6;
        }
    });
    // Sky: model 0 is the clouds, 1 the gradient dome, 2 the sun's glow (not drawn).
    auto skyModel = [&](uint32_t i, const std::function<void(int, const Packet&)>& fn) {
        const uint8_t* s = d + sky;
        const size_t ssize = tex - sky;
        if (ssize < 16 + size_t(i + 1) * 16 || i >= u32(s)) return;
        const size_t n = size_t(u32(s + 16 + i * 16) & 0xffff) * 16, o = u32(s + 20 + i * 16);
        if (o + n <= ssize) walkVif(s + o, n, fn);
    };
    skyModel(0, [&](int prog, const Packet& k) {
        if (prog != 6 || !k.pos.p || !k.uv.p) return;
        int w, h;
        dims(k.tex0, w, h);
        textures.add({k.tex0, 5}, uvBounds(k.uv.p, k.uv.num, float(w), float(h)));
    });
    textures.build(*gs);
    gs.reset();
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
    Vec3 sum;
    int near = 0;
    skyModel(1, [&](int prog, const Packet& k) {
        if (prog != 4 || !k.pos.p || !k.col.p || k.at0.fmt != 12) return;
        skyStrips(k, [&](uint32_t i) {
            // Untextured colours are 0..255 for 1.0, so halve them into our 0x80 scale.
            const uint8_t* c = k.col.p + i * 3;
            const int y = -s16(k.pos.p + i * 6 + 2);
            if (y > -20 && y < 30) { sum = sum + Vec3{c[0] / 255.f, c[1] / 255.f, c[2] / 255.f}; ++near; }
            const Page& pg = textures.pages[0];
            return Vertex{0, 0, 0, TexturePool::kWhiteTexel / pg.w, TexturePool::kWhiteTexel / pg.h,
                          uint8_t(c[0] / 2), uint8_t(c[1] / 2), uint8_t(c[2] / 2), 0x80, 0};
        });
    });
    if (near) horizon = sum * (1.f / near);
    skyGradient = uint32_t(this->sky.size());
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

    blocks.assign(count, {});
    std::vector<std::vector<uint32_t>> bucket(size_t(pages()) * kLayers);
    uint32_t current = 0;
    uint32_t blockFirstVertex = 0;
    auto closeBlock = [&](uint32_t b) {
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
    auto addStrip = [&](int page, bool alpha, uint32_t base, uint32_t n) {
        auto& out = bucket[size_t(page) * kLayers + (alpha ? kCutout : kOpaque)];
        for (uint32_t i = 2; i < n; ++i) {
            const uint32_t a = base + i - 2, b = base + i - 1, c = base + i;
            if (i & 1) out.insert(out.end(), {b, a, c});
            else out.insert(out.end(), {a, b, c});
        }
    };

    forEach([&](uint32_t b, int, int prog, const Packet& k) {
        while (current < b) closeBlock(current++);
        int w, h;
        dims(k.tex0, w, h);
        if (isStrip(prog, k)) {
            strips(k, [&](uint32_t f, uint32_t n) {
                const TexturePool::Place at = textures.place({k.tex0, k.clamp}, uvBounds(k.uv.p + f * 4, n, w, h));
                if (at.page < 0) { ++stats.badUv; return; }
                const uint32_t base = uint32_t(vertices.size());
                for (uint32_t i = f; i < f + n; ++i) {
                    const Vec3 p = toWorld(k.origin, k.pos.p + i * 6);
                    const float u = s16(k.uv.p + i * 4) * w / 4096.f * at.sx + at.ox, t = s16(k.uv.p + i * 4 + 2) * h / 4096.f * at.sy + at.oy;
                    Vertex v{p.x, p.y, p.z, u, t, 0x80, 0x80, 0x80, 0x80, 0};
                    if (k.col.p && i < k.col.num) { v.r = k.col.p[i * 3]; v.g = k.col.p[i * 3 + 1]; v.b = k.col.p[i * 3 + 2]; }
                    vertices.push_back(v);
                }
                addStrip(at.page, at.alpha, base, n);
                ++stats.strips;
            });
        } else if (isBoard(prog, k)) {
            const TexturePool::Place tp = textures.place({k.tex0, k.clamp}, uvBounds(k.uv.p, 4, w, h));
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
                addStrip(tp.page, true, base, 4);
                ++stats.instances;
            }
        } else {
            ++stats.skipped;
        }
    });
    while (current < count) closeBlock(current++);

    // Order the vertices by page and layer, then block, so that each draw call
    // touches a small part of the buffer.
    std::vector<Vertex> sorted;
    sorted.reserve(vertices.size());
    std::vector<uint32_t> moved(vertices.size(), ~0u);
    for (size_t r = 0; r < size_t(pages()) * kLayers; ++r)
        for (Block& bl : blocks) {
            if (r >= bl.ranges.size()) continue;
            Range& range = bl.ranges[r];
            range.vertex = uint32_t(sorted.size());
            for (uint32_t i = range.first; i < range.first + range.count; ++i) {
                uint32_t& to = moved[indices[i]];  // a vertex belongs to one strip, so to one range
                if (to == ~0u) { to = uint32_t(sorted.size()); sorted.push_back(vertices[indices[i]]); }
                indices[i] = to;
            }
            range.vertexEnd = uint32_t(sorted.size());
        }
    vertices.swap(sorted);
    return !vertices.empty();
}

}  // namespace rrv
