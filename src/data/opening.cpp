#include "data/opening.h"

#include <algorithm>
#include <cmath>
#include <cstring>

#include "data/bytes.h"
#include "data/course.h"
#include "data/disc.h"
#include "data/lzss.h"

namespace rrv {
namespace {

constexpr int kFileCity = 896;
constexpr int kFileActors = 897;
constexpr uint32_t kVaScript = 0x301b60u;
constexpr uint32_t kVaMorphTables = 0x2f7160u;
constexpr uint32_t kVaSubBones = 0x31da50u;
constexpr uint32_t kVaInterDurations = 0x31dc78u;
constexpr uint32_t kVaFlareTex0 = 0x31deb0u;
constexpr uint32_t kVaFlareRatio = 0x31df18u;
constexpr uint32_t kVaFlareSize = 0x31df50u;

constexpr struct { uint32_t va; int count; } kInterTableRange[5] = {
    {0x3020b8u, 17},  // 13 letters + dot + 3 word layers
    {0x3022d8u, 20},  // 15 letters + dot + 4 word layers
    {0x302558u, 21},  // 17 letters + dot + 3 word layers
    {0x3027f8u, 21},  // 16 letters + dot + 4 word layers
    {0x302a98u, 18},  // 13 letters + dot + 4 word layers
};

bool parseTableNoEnd(const std::vector<uint8_t>& raw, std::vector<uint32_t>& offs) {
    if (raw.size() < 8) return false;
    const uint32_t cnt = u32(raw.data());
    if (cnt == 0 || size_t(4) + size_t(cnt) * 4 > raw.size()) return false;
    offs.resize(cnt + 1);
    for (uint32_t i = 0; i < cnt; ++i) offs[i] = u32(raw.data() + 4 + i * 4);
    offs[cnt] = uint32_t(raw.size());
    return true;
}

const uint8_t* partPtr(const std::vector<uint8_t>& raw, const std::vector<uint32_t>& offs,
                       size_t idx, size_t& outSize) {
    if (idx + 1 >= offs.size() || offs[idx] > offs[idx + 1] || offs[idx + 1] > raw.size()) {
        outSize = 0;
        return nullptr;
    }
    outSize = offs[idx + 1] - offs[idx];
    return raw.data() + offs[idx];
}

Page decodeRegion(const GsMem& gs, uint64_t tex0, int w, int h, bool premul, int u = 0, int v = 0) {
    Page p;
    Sampler s(gs, tex0, false);
    if (w <= 0 || h <= 0 || w > 1024 || h > 1024 || u < 0 || v < 0 || u + w > s.w || v + h > s.h) return p;
    p.w = w;
    p.h = h;
    p.px.resize(size_t(w) * size_t(h));
    for (int y = 0; y < h; ++y) {
        for (int x = 0; x < w; ++x) {
            const uint32_t c = s(uint32_t(u + x), uint32_t(v + y));
            if (!premul) {
                p.px[size_t(y) * size_t(w) + size_t(x)] = c;
            } else {
                const uint32_t a = (c >> 24) & 0xffu;
                const uint32_t r = ((c & 0xffu) * a + 127u) / 255u;
                const uint32_t g = (((c >> 8) & 0xffu) * a + 127u) / 255u;
                const uint32_t b = (((c >> 16) & 0xffu) * a + 127u) / 255u;
                p.px[size_t(y) * size_t(w) + size_t(x)] = r | (g << 8) | (b << 16) | (a << 24);
            }
        }
    }
    return p;
}

uint64_t makeTex0(uint32_t tbp, int bw, int psm, int twLog, int thLog, uint32_t cbp) {
    return uint64_t(tbp & 0x3fffu) | (uint64_t(bw & 0x3fu) << 14) | (uint64_t(psm & 0x3fu) << 20) |
           (uint64_t(twLog & 0xfu) << 26) | (uint64_t(thLog & 0xfu) << 30) | (1ULL << 34) |
           (uint64_t(cbp & 0x3fffu) << 37);
}

OpeningData::SpriteSpec parseSprite32(const uint8_t* p, uint64_t* outTex0 = nullptr) {
    OpeningData::SpriteSpec s;
    const uint64_t tex0 = u64(p + 0);
    if (outTex0) *outTex0 = tex0;
    s.u = float(u16(p + 8)) / 16.f;
    s.v = float(u16(p + 10)) / 16.f;
    s.w = float(u16(p + 12)) / 16.f;
    s.h = float(u16(p + 14)) / 16.f;
    s.cx = float(s16(p + 16)) / 16.f;
    s.cy = float(s16(p + 18)) / 16.f;
    // Flying letters store unsigned GS XY in 12.4 fixed point, with Y in field lines.
    const uint32_t packed = u32(p + 20);
    const float x = float(packed & 0xffffu) / 16.f, y = float(packed >> 16) / 16.f;
    // Composite words use coordinates within the 640x360 letterboxed picture.
    s.scrX = x >= 1728.f ? x - 1728.f : x;
    s.scrY = y >= 1936.f ? (y - 1936.f) * 2.f : y + 44.f;
    s.delay = int(u32(p + 24));
    return s;
}

Mat4 mulEuler(const Vec3& r, const Vec3& t) {
    // 2c93d0 applies Rz -> Ry -> Rx in column-vector layout: Rx(r.x) * Ry(r.y) * Rz(r.z)
    const float cx = std::cos(r.x), sx = std::sin(r.x);
    const float cy = std::cos(r.y), sy = std::sin(r.y);
    const float cz = std::cos(r.z), sz = std::sin(r.z);
    Mat4 m{};
    // Column 0
    m.m[0] = cy * cz;
    m.m[1] = cx * sz + sx * sy * cz;
    m.m[2] = sx * sz - cx * sy * cz;
    // Column 1
    m.m[4] = -cy * sz;
    m.m[5] = cx * cz - sx * sy * sz;
    m.m[6] = sx * cz + cx * sy * sz;
    // Column 2
    m.m[8] = sy;
    m.m[9] = -sx * cy;
    m.m[10] = cx * cy;
    // Column 3 (translation)
    m.m[12] = t.x;
    m.m[13] = t.y;
    m.m[14] = t.z;
    return m;
}

bool loadSkeleton(const uint8_t* skelP, size_t skelS, const uint8_t* restP, size_t restS,
                  const uint8_t* bindP, size_t bindS, OpeningData::Skeleton& out) {
    if (!skelP || !restP || !bindP || skelS < 16 || restS < 16 || bindS < 16) return false;
    const int n = int(u32(skelP));
    if (n <= 0 || size_t(8) + size_t(n) * 4 > skelS || size_t(16) + size_t(n) * 16 > restS ||
        size_t(16) + size_t(n) * 16 > bindS) {
        return false;
    }
    out.nBones = n;
    out.parents.resize(size_t(n));
    out.transFlags.resize(size_t(n));
    out.restTrans.resize(size_t(n));
    out.bindPos.resize(size_t(n));
    for (int i = 0; i < n; ++i) {
        out.parents[size_t(i)] = s16(skelP + 8 + size_t(i) * 2);
        out.transFlags[size_t(i)] = s16(skelP + 8 + size_t(n) * 2 + size_t(i) * 2);
        out.restTrans[size_t(i)] = {f32(restP + 16 + size_t(i) * 16), f32(restP + 20 + size_t(i) * 16),
                                    f32(restP + 24 + size_t(i) * 16)};
        out.bindPos[size_t(i)] = {f32(bindP + 16 + size_t(i) * 16), f32(bindP + 20 + size_t(i) * 16),
                                  f32(bindP + 24 + size_t(i) * 16)};
    }
    return true;
}

bool loadAnim(const uint8_t* rotP, size_t rotS, const uint8_t* trP, size_t trS,
              OpeningData::Anim& out) {
    if (!rotP || !trP || rotS < 8 || trS < 16) return false;
    out.nBones = int(u16(rotP + 0));
    out.nFrames = int(u16(rotP + 2));
    out.nTrans = int(u16(trP + 0));
    if (out.nBones <= 0 || out.nFrames <= 0) return false;
    const size_t totalRot = size_t(out.nFrames) * size_t(out.nBones);
    if (size_t(8) + totalRot * 6 > rotS) return false;
    out.rots.resize(totalRot);
    constexpr float kToRad = (2.f * kPi) / 65536.f;
    for (size_t i = 0; i < totalRot; ++i) {
        const size_t off = 8 + i * 6;
        out.rots[i] = {wrapPi(float(u16(rotP + off + 0)) * kToRad),
                       wrapPi(float(u16(rotP + off + 2)) * kToRad),
                       wrapPi(float(u16(rotP + off + 4)) * kToRad)};
    }
    const size_t totalTr = size_t(out.nFrames) * size_t(out.nTrans);
    out.trans.resize(totalTr);
    for (size_t i = 0; i < totalTr && 16 + (i + 1) * 16 <= trS; ++i) {
        const size_t off = 16 + i * 16;
        out.trans[i] = {f32(trP + off + 0), f32(trP + off + 4), f32(trP + off + 8)};
    }
    return true;
}

void unrollStrips(const uint8_t* p, size_t off, size_t maxSize, size_t stride,
                  std::vector<OpeningData::Submesh::TriVert>& outTris) {
    // Each strip begins with a length in the first 2 bytes of its first element; every element
    // then carries the vertex's (pos, norm, uv) indices at +2/+4/+6. Rigid submeshes pack one
    // vertex per 8 bytes; skinned submeshes use 16-byte elements (the extra 8 bytes hold the
    // per-vertex skin data), so the stride must match or the strip reads garbled connectivity.
    size_t pos = off;
    while (pos + stride <= maxSize) {
        const int16_t w0 = s16(p + pos);
        if (w0 < 0) break;
        const int len = w0;
        if (len < 3 || pos + size_t(len) * stride > maxSize) break;
        OpeningData::Submesh::TriVert v0{}, v1{};
        for (int i = 0; i < len; ++i) {
            const uint8_t* e = p + pos + size_t(i) * stride;
            const OpeningData::Submesh::TriVert v{u16(e + 2), u16(e + 4), u16(e + 6)};
            if (i >= 2) {
                if ((i & 1) == 0) {
                    outTris.push_back(v0);
                    outTris.push_back(v1);
                    outTris.push_back(v);
                } else {
                    outTris.push_back(v1);
                    outTris.push_back(v0);
                    outTris.push_back(v);
                }
            }
            v0 = v1;
            v1 = v;
        }
        pos += size_t(len) * stride;
    }
}

bool loadFyModel(const uint8_t* p, size_t size, const GsMem& gsPart2, const GsMem& gsPart3,
                 const uint16_t rigidBones[44], OpeningData::Model& out,
                 std::vector<Page>& dynPages) {
    if (!p || size < 16) return false;
    const uint16_t nSub = u16(p + 2);
    const float scale = f32(p + 8);
    if (size_t(16) + size_t(nSub) * 48 > size) return false;

    std::vector<std::pair<uint64_t, int>> pageKeys;
    auto internPage = [&](bool usePart2, uint64_t tex0) -> int {
        const uint64_t key = tex0 ^ (usePart2 ? (1ULL << 63) : 0ULL);
        for (const auto& kv : pageKeys) {
            if (kv.first == key) return kv.second;
        }
        Page page = decodeRegion(usePart2 ? gsPart2 : gsPart3, tex0,
                                 1 << ((tex0 >> 26) & 15), 1 << ((tex0 >> 30) & 15), false);
        const int id = int(dynPages.size());
        dynPages.push_back(std::move(page));
        pageKeys.push_back({key, id});
        return id;
    };

    out.submeshes.resize(nSub);
    for (uint16_t s = 0; s < nSub; ++s) {
        const uint8_t* d = p + 16 + size_t(s) * 48;
        auto& sub = out.submeshes[s];
        sub.type = u16(d + 0);
        sub.bone = (s < 44) ? rigidBones[s] : u16(d + 2);
        const uint16_t nUV = u16(d + 8);
        const uint16_t nChunks = u16(d + 10);
        const uint16_t nV = u16(d + 12);
        const uint16_t nN = u16(d + 14);
        const uint32_t oStrips = u32(d + 16);
        const uint32_t oUV = u32(d + 20);
        const uint32_t oPos = u32(d + 24);
        const uint32_t oNorm = u32(d + 28);
        const uint32_t oChunks = u32(d + 32);
        const uint64_t tex0 = u64(d + 40);

        const float tw = float(1 << ((tex0 >> 26) & 0xfu));
        const float th = float(1 << ((tex0 >> 30) & 0xfu));
        const bool usePart2 = (s >= 34);  // submeshes 34..43 use cbp=0x2300 from part 2
        sub.texPage = internPage(usePart2, tex0);
        // Submesh 11 is a gloss mask. Its palette contains only alpha, so
        // multiplying its black RGB into the painted lips would erase them.
        if (s == 11) {
            for (auto& c : dynPages[size_t(sub.texPage)].px) c |= 0x00ffffffu;
        }

        // Parse skinning chunks first. Each chunk records its own byte offset for positions and
        // normals (padded for DMA), so a skinned submesh's vertices are NOT a single contiguous
        // run from oPos: they must be read per chunk, or later chunks read misaligned data and
        // the mesh connects spatially distant vertices into a garbled soup of triangles.
        if (nChunks > 0 && size_t(oChunks) + size_t(nChunks) * 32 <= size) {
            sub.chunks.resize(nChunks);
            uint32_t vCursor = 0;
            for (uint16_t c = 0; c < nChunks; ++c) {
                const uint8_t* cp = p + oChunks + size_t(c) * 32;
                auto& ch = sub.chunks[c];
                for (int b = 0; b < 4; ++b) ch.bones[b] = s16(cp + b * 2);
                ch.nV = u16(cp + 8);
                ch.posOff = u32(cp + 16);
                const uint32_t offW = u32(cp + 20);
                ch.normOff = u32(cp + 24);
                ch.vStart = vCursor;
                vCursor += ch.nV;
                ch.weights.resize(size_t(ch.nV) * 4);
                if (offW != 0 && size_t(offW) + size_t(ch.nV) * 4 <= size) {
                    std::memcpy(ch.weights.data(), p + offW, size_t(ch.nV) * 4);
                }
            }
        }

        sub.pos.resize(nV);
        sub.norm.resize(nN);
        if (!sub.chunks.empty()) {
            for (const auto& ch : sub.chunks) {
                for (uint16_t k = 0; k < ch.nV; ++k) {
                    const size_t vi = size_t(ch.vStart) + size_t(k);
                    if (vi >= nV) break;
                    const size_t po = size_t(oPos) + size_t(ch.posOff) + size_t(k) * 6;
                    if (po + 6 <= size) {
                        sub.pos[vi] = {float(s16(p + po)) * scale, float(s16(p + po + 2)) * scale,
                                       float(s16(p + po + 4)) * scale};
                    }
                    if (vi < size_t(nN)) {
                        const size_t no = size_t(oNorm) + size_t(ch.normOff) + size_t(k) * 6;
                        if (no + 6 <= size) {
                            sub.norm[vi] = {float(s16(p + no)) / 4096.f, float(s16(p + no + 2)) / 4096.f,
                                            float(s16(p + no + 4)) / 4096.f};
                        }
                    }
                }
            }
        } else {
            for (uint16_t i = 0; i < nV && size_t(oPos) + size_t(i + 1) * 6 <= size; ++i) {
                const uint8_t* vp = p + oPos + size_t(i) * 6;
                sub.pos[i] = {float(s16(vp + 0)) * scale, float(s16(vp + 2)) * scale,
                              float(s16(vp + 4)) * scale};
            }
            for (uint16_t i = 0; i < nN && size_t(oNorm) + size_t(i + 1) * 6 <= size; ++i) {
                const uint8_t* np = p + oNorm + size_t(i) * 6;
                sub.norm[i] = {float(s16(np + 0)) / 4096.f, float(s16(np + 2)) / 4096.f,
                               float(s16(np + 4)) / 4096.f};
            }
        }
        sub.uv.resize(nUV);
        for (uint16_t i = 0; i < nUV && size_t(oUV) + size_t(i + 1) * 8 <= size; ++i) {
            const uint8_t* tp = p + oUV + size_t(i) * 8;
            sub.uv[i] = {float(s16(tp + 0)) / (16.f * tw), float(s16(tp + 4)) / (16.f * th)};
        }

        // Strip data is stored last in each submesh and runs contiguously in submesh order,
        // so this submesh's strips end where the next submesh's strips begin (F_2334a0).
        // Bounding here is essential: without it the parser reads on into the following
        // submeshes' strips and generates a garbled explosion of spurious triangles.
        size_t stripEnd = size;
        if (s + 1u < nSub) {
            const uint32_t nextStrips = u32(p + 16 + size_t(s + 1) * 48 + 16);
            if (nextStrips > oStrips && nextStrips <= size) stripEnd = nextStrips;
        }
        unrollStrips(p, oStrips, stripEnd, 8, sub.tris);
    }
    return true;
}

bool loadFzPart(const uint8_t* p, size_t size, OpeningData::FzPart& out) {
    if (!p || size < 16) return false;
    const uint16_t nTgt = u16(p + 2);
    const float scale = f32(p + 8);
    if (nTgt == 0 || size_t(16) + size_t(nTgt) * 32 > size) return false;

    for (uint16_t i = 0; i < nTgt; ++i) {
        const uint8_t* d = p + 16 + size_t(i) * 32;
        const uint16_t sub = u16(d + 0);
        const uint16_t frameStride = u16(d + 2);
        const uint16_t nV = u16(d + 4);
        const uint16_t nN = u16(d + 6);
        const uint32_t posOff = u32(d + 8);
        const uint32_t normOff = u32(d + 12);
        const uint32_t nFrames = u32(d + 20);

        if (nFrames > 0) {
            const size_t timeOff = u32(d + 16);
            if (!frameStride || nFrames > size / frameStride || timeOff > size ||
                nFrames > (size - timeOff) / 2) return false;
            OpeningData::ClothTarget ct;
            const int start = u16(p + 12);
            for (uint32_t f = 0; f < nFrames; ++f) {
                const int t = u16(p + timeOff + f * 2) - start;
                if (t < 0 || (!ct.times.empty() && t <= ct.times.back())) return false;
                ct.times.push_back(uint16_t(t));
            }
            ct.submesh = sub;
            ct.nV = nV;
            ct.nFrames = nFrames;
            ct.pos.resize(size_t(nFrames) * size_t(nV));
            ct.norm.resize(size_t(nFrames) * size_t(nV));
            for (uint32_t f = 0; f < nFrames; ++f) {
                const uint32_t fPosOff = posOff + f * frameStride;
                const uint32_t fNormOff = normOff + f * frameStride;
                for (uint16_t v = 0; v < nV; ++v) {
                    if (size_t(fPosOff) + size_t(v + 1) * 6 <= size) {
                        const uint8_t* vp = p + fPosOff + size_t(v) * 6;
                        ct.pos[size_t(f) * size_t(nV) + v] = {
                            float(s16(vp + 0)) * scale, float(s16(vp + 2)) * scale,
                            float(s16(vp + 4)) * scale};
                    }
                    if (v < nN && size_t(fNormOff) + size_t(v + 1) * 6 <= size) {
                        const uint8_t* np = p + fNormOff + size_t(v) * 6;
                        ct.norm[size_t(f) * size_t(nV) + v] = {
                            float(s16(np + 0)) / 4096.f, float(s16(np + 2)) / 4096.f,
                            float(s16(np + 4)) / 4096.f};
                    }
                }
            }
            out.cloth.push_back(std::move(ct));
        } else {
            OpeningData::MorphTarget mt;
            mt.submesh = sub;
            mt.pos.resize(nV);
            mt.norm.resize(nN);
            for (uint16_t v = 0; v < nV && size_t(posOff) + size_t(v + 1) * 6 <= size; ++v) {
                const uint8_t* vp = p + posOff + size_t(v) * 6;
                mt.pos[v] = {float(s16(vp + 0)) * scale, float(s16(vp + 2)) * scale,
                             float(s16(vp + 4)) * scale};
            }
            for (uint16_t v = 0; v < nN && size_t(normOff) + size_t(v + 1) * 6 <= size; ++v) {
                const uint8_t* np = p + normOff + size_t(v) * 6;
                mt.norm[v] = {float(s16(np + 0)) / 4096.f, float(s16(np + 2)) / 4096.f,
                              float(s16(np + 4)) / 4096.f};
            }
            out.morphs.push_back(std::move(mt));
        }
    }
    return true;
}

}  // namespace

bool OpeningData::readSkeleton(const uint8_t* parents, size_t parentsSize, const uint8_t* rest, size_t restSize,
                               const uint8_t* bound, size_t boundSize, Skeleton& out) {
    return loadSkeleton(parents, parentsSize, rest, restSize, bound, boundSize, out);
}

bool OpeningData::readAnim(const uint8_t* rot, size_t rotSize, const uint8_t* trans, size_t transSize, Anim& out) {
    return loadAnim(rot, rotSize, trans, transSize, out);
}

bool OpeningData::load(Disc& disc) {
    if (loaded) return true;
    if (!disc.load(kFileCity, raw0896) || !parseTableNoEnd(raw0896, offs0896) ||
        offs0896.size() < 24) {
        return false;
    }
    if (!disc.load(kFileActors, raw0897) || !parseTableNoEnd(raw0897, offs0897) ||
        offs0897.size() < 149) {
        return false;
    }

    size_t cityTexSz = 0;
    const uint8_t* cityTexP = partPtr(raw0896, offs0896, 2, cityTexSz);
    if (!cityTexP) return false;
    gsCity = GsMem{};
    gsCity.upload(cityTexP, cityTexSz);

    // Upload Ai GS textures (part 2 and part 3 kept separated because both target 0x1a80)
    GsMem gs2, gs3;
    size_t sz2 = 0, sz3 = 0;
    const uint8_t* p2 = partPtr(raw0897, offs0897, 2, sz2);
    const uint8_t* p3 = partPtr(raw0897, offs0897, 3, sz3);
    if (!p2 || !p3) return false;
    gs2.upload(p2, sz2);
    gs3.upload(p3, sz3);

    uint16_t rigidBones[44]{};
    if (const uint8_t* sb = disc.table(kVaSubBones)) {
        for (int i = 0; i < 44; ++i) rigidBones[i] = u16(sb + i * 2);
    }
    // Overwrite default bone index for head/hair submeshes: F_2337c8 sets bone 3 on sub 34..43.
    for (int i = 34; i < 44; ++i) rigidBones[i] = 3;

    size_t p0Sz = 0;
    const uint8_t* p0 = partPtr(raw0897, offs0897, 0, p0Sz);
    if (!loadFyModel(p0, p0Sz, gs2, gs3, rigidBones, aiModel, dynPages)) return false;

    // The original close-ups have muted skin and hair colours. Do this once
    // on the actor pages, leaving the alpha masks and the HUD untouched.
    for (Page& page : dynPages) {
        for (auto& c : page.px) {
            const int r = c & 255, g = (c >> 8) & 255, b = (c >> 16) & 255;
            const int grey = (r + 2 * g + b) / 4;
            c = (c & 0xff000000u) | ((r + grey) / 2) | (((g + grey) / 2) << 8) | (((b + grey) / 2) << 16);
        }
    }

    fzParts.resize(32);
    for (int i = 0; i < 32; ++i) {
        size_t fzSz = 0;
        const uint8_t* fzP = partPtr(raw0897, offs0897, size_t(4 + i), fzSz);
        loadFzPart(fzP, fzSz, fzParts[size_t(i)]);
    }

    if (const uint8_t* mt = disc.table(kVaMorphTables)) {
        for (int i = 0; i < 8; ++i) {
            const uint8_t* e = mt + size_t(i) * 64;
            for (int k = 0; k < 8; ++k) {
                morphTimelines[i].frames[k] = rd<int32_t>(e + k * 4);
                morphTimelines[i].parts[k] = rd<int32_t>(e + 32 + k * 4);
            }
        }
    }

    size_t s0 = 0, s1 = 0, s2 = 0;
    const uint8_t* aiSk = partPtr(raw0897, offs0897, 36, s0);
    const uint8_t* aiRs = partPtr(raw0897, offs0897, 37, s1);
    const uint8_t* aiBd = partPtr(raw0897, offs0897, 38, s2);
    if (!loadSkeleton(aiSk, s0, aiRs, s1, aiBd, s2, aiSkel)) return false;

    for (int i = 0; i < 19; ++i) {
        size_t rSz = 0, tSz = 0;
        const uint8_t* rP = partPtr(raw0897, offs0897, size_t(39 + i), rSz);
        const uint8_t* tP = partPtr(raw0897, offs0897, size_t(58 + i), tSz);
        loadAnim(rP, rSz, tP, tSz, aiAnims[i]);
    }

    const uint8_t* cSk = partPtr(raw0897, offs0897, 77, s0);
    const uint8_t* cRs = partPtr(raw0897, offs0897, 78, s1);
    const uint8_t* cBd = partPtr(raw0897, offs0897, 79, s2);
    if (!loadSkeleton(cSk, s0, cRs, s1, cBd, s2, carSkel)) return false;

    for (int i = 0; i < 14; ++i) {
        size_t rSz = 0, tSz = 0;
        const uint8_t* rP = partPtr(raw0897, offs0897, size_t(80 + i), rSz);
        const uint8_t* tP = partPtr(raw0897, offs0897, size_t(94 + i), tSz);
        loadAnim(rP, rSz, tP, tSz, carAnims[i]);
    }

    for (int i = 0; i < 32; ++i) {
        size_t cSz = 0;
        const uint8_t* cP = partPtr(raw0897, offs0897, size_t(108 + i), cSz);
        if (!cP || cSz < 16) continue;
        const uint16_t nf = u16(cP + 2);
        cams[i].frames.resize(nf);
        for (uint16_t f = 0; f < nf && 16 + size_t(f + 1) * 64 <= cSz; ++f) {
            const uint8_t* fp = cP + 16 + size_t(f) * 64;
            CamFrame cf;
            cf.eye = {f32(fp + 0), f32(fp + 4), f32(fp + 8)};
            cf.zoom = f32(fp + 12);
            cf.at = {f32(fp + 16), f32(fp + 20), f32(fp + 24)};
            cf.up = {f32(fp + 32), f32(fp + 36), f32(fp + 40)};
            cams[i].frames[f] = cf;
        }
    }

    // Overlays: part 140 (sun flare), 141 (spark), 147 (FM 76.5MHz)
    size_t fSz = 0;
    if (const uint8_t* fp = partPtr(raw0897, offs0897, 140, fSz)) {
        GsMem gs;
        gs.upload(fp, fSz);
        static constexpr uint32_t kTbp[5] = {0x1a80, 0x1aa0, 0x1ac0, 0x1ae0, 0x1b00};
        static constexpr uint32_t kCbp[5] = {0x1b40, 0x1b44, 0x1b50, 0x1b54, 0x1b48};
        for (int i = 0; i < 5; ++i) {
            flarePages[i] = decodeRegion(gs, makeTex0(kTbp[i], 4, 0x13, 6, 6, kCbp[i]), 64, 64, true);
        }
    }
    if (const uint8_t* dp = partPtr(raw0897, offs0897, 141, fSz)) {
        GsMem gs;
        gs.upload(dp, fSz);
        sparkPage = decodeRegion(gs, makeTex0(0x1a80, 1, 0, 4, 4, 0), 16, 16, true);
    }
    if (const uint8_t* fmp = partPtr(raw0897, offs0897, 147, fSz)) {
        GsMem gs;
        gs.upload(fmp, fSz);
        // part 147 is the finished "RIDGE CITY FM 76.5MHz" banner: one 512x56 PSMT8 page at
        // GS 0x1a80 with its CLUT at 0x1b00 (F_23bdf0).
        fmPage = decodeRegion(gs, makeTex0(0x1a80, 8, 0x13, 9, 6, 0x1b00), 512, 56, true);
    }

    if (const uint8_t* ft = disc.table(kVaFlareTex0)) {
        const uint8_t* fr = disc.table(kVaFlareRatio);
        const uint8_t* fs = disc.table(kVaFlareSize);
        static constexpr uint32_t kTbp[5] = {0x1a80, 0x1aa0, 0x1ac0, 0x1ae0, 0x1b00};
        for (int i = 0; i < 13; ++i) {
            const uint32_t tbp = uint32_t(u64(ft + size_t(i) * 8) & 0x3fffu);
            int pg = 2;
            for (int k = 0; k < 5; ++k) {
                if (kTbp[k] == tbp) { pg = k; break; }
            }
            flareEntries[i] = {pg, fr ? f32(fr + size_t(i) * 4) : 0.f, fs ? f32(fs + size_t(i) * 4) : 8.f};
        }
    }

    if (const uint8_t* idur = disc.table(kVaInterDurations)) {
        for (int i = 0; i < 5; ++i) interDurations[i] = s16(idur + size_t(i) * 2);
    }
    for (int t = 0; t < 5; ++t) {
        const uint8_t* tb = disc.table(kInterTableRange[t].va);
        if (!tb) continue;
        interTables[t].resize(size_t(kInterTableRange[t].count));
        interTex0s[t].resize(size_t(kInterTableRange[t].count));
        for (int i = 0; i < kInterTableRange[t].count; ++i) {
            interTables[t][size_t(i)] = parseSprite32(tb + size_t(i) * 32, &interTex0s[t][size_t(i)]);
        }
    }

    if (const uint8_t* sp = disc.table(kVaScript)) {
        script.clear();
        size_t i = 0;
        while (i + 2 <= 320) {
            const uint16_t op = u16(sp + i);
            if (op == 5) {
                script.push_back({op, 0});
                i += 2;
            } else if (op == 6 || i + 4 > 320) {
                script.push_back({6, 0});
                break;
            } else {
                script.push_back({op, u16(sp + i + 2)});
                i += 4;
            }
        }
    }

    loaded = true;
    return true;
}

bool OpeningData::loadChunk(int chunkIdx, Course& outCourse) const {
    if (!loaded || chunkIdx < 0 || chunkIdx >= 10) return false;
    size_t gSz = 0, sSz = 0;
    const uint8_t* gP = partPtr(raw0896, offs0896, size_t(3 + chunkIdx), gSz);
    const uint8_t* sP = partPtr(raw0896, offs0896, size_t(13 + chunkIdx), sSz);
    if (!gP || !sP) return false;
    if (!outCourse.loadParts(gP, gSz, sP, sSz, gsCity)) return false;

    // Approximate the opening's deeper blacks and cooler tint when uploading
    // the city. Keep the normal race pages and the transparent edges intact.
    uint32_t red[256], green[256], blue[256];
    for (int i = 0; i < 256; ++i) {
        red[i] = uint32_t(clampf(1.06f * i - 26, 0, 255));
        green[i] = uint32_t(clampf(1.08f * i - 25, 0, 255)) << 8;
        blue[i] = uint32_t(clampf(1.13f * i - 21, 0, 255)) << 16;
    }
    for (Page& page : outCourse.textures.pages) {
        for (auto& c : page.px) {
            c = (c & 0xff000000u) | red[c & 255] | green[(c >> 8) & 255] | blue[(c >> 16) & 255];
        }
    }
    for (auto& v : outCourse.sky) {
        v.r = uint8_t(v.r * 0.74f);
        v.g = uint8_t(v.g * 0.78f);
        v.b = uint8_t(v.b * 0.88f);
    }
    return true;
}

void OpeningData::evalSkeleton(const Skeleton& skel, const Anim& anim, int frame,
                               const Vec3& rootPos, const Vec3& rootRot,
                               std::vector<Mat4>& outSkins) {
    const int n = skel.nBones;
    outSkins.resize(size_t(n));
    if (n <= 0) return;

    const int f = (anim.nFrames > 0) ? (std::max(0, frame) % anim.nFrames) : 0;
    const Mat4 rootMat = mulEuler(rootRot, rootPos);

    std::vector<Mat4> world(static_cast<size_t>(n));
    int transIdx = 0;
    for (int b = 0; b < n; ++b) {
        Vec3 rot{};
        if (b < anim.nBones && size_t(f) * size_t(anim.nBones) + size_t(b) < anim.rots.size()) {
            rot = anim.rots[size_t(f) * size_t(anim.nBones) + size_t(b)];
        }
        Vec3 tr = skel.restTrans[size_t(b)];
        if (skel.transFlags[size_t(b)] != 0) {
            if (transIdx < anim.nTrans &&
                size_t(f) * size_t(anim.nTrans) + size_t(transIdx) < anim.trans.size()) {
                tr = anim.trans[size_t(f) * size_t(anim.nTrans) + size_t(transIdx)];
            }
            ++transIdx;
        }
        const Mat4 local = mulEuler(rot, tr);
        const int p = skel.parents[size_t(b)];
        world[size_t(b)] = (p < 0 || p >= b) ? local : (world[size_t(p)] * local);
    }

    for (int b = 0; b < n; ++b) {
        Mat4 m = world[size_t(b)];
        const Vec3& bp = skel.bindPos[size_t(b)];
        m.m[12] -= m.m[0] * bp.x + m.m[4] * bp.y + m.m[8] * bp.z;
        m.m[13] -= m.m[1] * bp.x + m.m[5] * bp.y + m.m[9] * bp.z;
        m.m[14] -= m.m[2] * bp.x + m.m[6] * bp.y + m.m[10] * bp.z;
        outSkins[size_t(b)] = rootMat * m;
    }
}

void OpeningData::buildAiSubmesh(int subIdx, const std::vector<Mat4>& skins, const Vec3& rootPosGl,
                                 const FzPart* morphA, const FzPart* morphB, float morphT,
                                 const FzPart* clothFz, int clothFrame,
                                 const Vec3 lightDirs[3], const float lightInt[3], float ambient,
                                 std::vector<Renderer::DynVertex>& outVerts) const {
    outVerts.clear();
    if (subIdx < 0 || size_t(subIdx) >= aiModel.submeshes.size()) return;
    const Submesh& sub = aiModel.submeshes[size_t(subIdx)];
    const size_t nV = sub.pos.size();
    if (nV == 0 || sub.tris.empty()) return;

    auto findMorph = [subIdx](const FzPart* fz) -> const MorphTarget* {
        if (!fz) return nullptr;
        for (const auto& mt : fz->morphs) {
            if (int(mt.submesh) == subIdx) return &mt;
        }
        return nullptr;
    };
    auto findCloth = [subIdx](const FzPart* fz) -> const ClothTarget* {
        if (!fz) return nullptr;
        for (const auto& ct : fz->cloth) {
            if (int(ct.submesh) == subIdx && ct.nFrames > 0) return &ct;
        }
        return nullptr;
    };

    const MorphTarget* mA = findMorph(morphA);
    const MorphTarget* mB = findMorph(morphB);
    const ClothTarget* cloth = findCloth(clothFz);

    thread_local std::vector<Vec3> srcP, srcN, outP, outN;
    srcP = sub.pos;
    srcN = sub.norm;

    if (cloth && cloth->nV == nV) {
        // FZ keys are sparse (typically four camera frames apart). Interpolate in
        // model space, before applying the head transform, and hold the last key.
        const auto next = std::upper_bound(cloth->times.begin(), cloth->times.end(), clothFrame);
        const size_t i1 = std::min(size_t(next - cloth->times.begin()), cloth->times.size() - 1);
        const size_t i0 = next == cloth->times.begin() ? 0 : size_t(next - cloth->times.begin() - 1);
        const float t = i0 == i1 ? 0.f : float(clothFrame - cloth->times[i0]) / (cloth->times[i1] - cloth->times[i0]);
        auto sample = [&](const std::vector<Vec3>& keys, size_t i) {
            const Vec3 a = keys[i0 * nV + i];
            return a + (keys[i1 * nV + i] - a) * t;
        };
        for (size_t i = 0; i < nV; ++i) {
            srcP[i] = sample(cloth->pos, i);
            if (i < srcN.size()) srcN[i] = norm(sample(cloth->norm, i));
        }
    } else if (mA && mA->pos.size() == nV) {
        if (mB && mB->pos.size() == nV && morphT > 0.f) {
            const float a = clampf(morphT, 0.f, 1.f);
            for (size_t i = 0; i < nV; ++i) {
                srcP[i] = mA->pos[i] + (mB->pos[i] - mA->pos[i]) * a;
                if (i < srcN.size() && i < mA->norm.size() && i < mB->norm.size()) {
                    srcN[i] = norm(mA->norm[i] + (mB->norm[i] - mA->norm[i]) * a);
                }
            }
        } else {
            srcP = mA->pos;
            if (mA->norm.size() == srcN.size()) srcN = mA->norm;
        }
    }

    outP.assign(nV, {});
    outN.assign(srcN.size(), {});

    auto xformVec = [](const Mat4& m, Vec3 p) -> Vec3 {
        return {m.m[0] * p.x + m.m[4] * p.y + m.m[8] * p.z + m.m[12],
                m.m[1] * p.x + m.m[5] * p.y + m.m[9] * p.z + m.m[13],
                m.m[2] * p.x + m.m[6] * p.y + m.m[10] * p.z + m.m[14]};
    };
    auto xformDir = [](const Mat4& m, Vec3 d) -> Vec3 {
        return {m.m[0] * d.x + m.m[4] * d.y + m.m[8] * d.z,
                m.m[1] * d.x + m.m[5] * d.y + m.m[9] * d.z,
                m.m[2] * d.x + m.m[6] * d.y + m.m[10] * d.z};
    };

    if (sub.chunks.empty()) {
        const size_t bi = std::min(size_t(sub.bone), skins.size() - 1);
        const Mat4& m = skins[bi];
        for (size_t i = 0; i < nV; ++i) outP[i] = xformVec(m, srcP[i]);
        for (size_t i = 0; i < srcN.size(); ++i) outN[i] = norm(xformDir(m, srcN[i]));
    } else {
        for (const auto& ch : sub.chunks) {
            for (uint16_t k = 0; k < ch.nV; ++k) {
                const size_t vi = size_t(ch.vStart) + size_t(k);
                if (vi >= nV) break;
                Vec3 wp{}, wn{};
                for (int b = 0; b < 4; ++b) {
                    const int16_t bi = ch.bones[b];
                    const uint8_t wb = ch.weights[size_t(k) * 4 + size_t(b)];
                    if (bi < 0 || size_t(bi) >= skins.size() || wb == 0) continue;
                    const float w = float(wb) / 255.f;
                    const Mat4& m = skins[size_t(bi)];
                    wp = wp + xformVec(m, srcP[vi]) * w;
                    if (vi < srcN.size()) wn = wn + xformDir(m, srcN[vi]) * w;
                }
                outP[vi] = wp;
                if (vi < outN.size()) outN[vi] = norm(wn);
            }
        }
    }

    outVerts.reserve(sub.tris.size());
    for (const auto& tv : sub.tris) {
        const Vec3 pPs2 = (tv.p < outP.size()) ? outP[tv.p] : Vec3{};
        const Vec3 nPs2 = (tv.n < outN.size()) ? outN[tv.n] : Vec3{0, -1, 0};
        const Submesh::UV tc = (tv.t < sub.uv.size()) ? sub.uv[tv.t] : Submesh::UV{};
        float lit = ambient;
        for (int li = 0; li < 3; ++li) {
            lit += lightInt[li] * std::max(0.f, dot(lightDirs[li], nPs2));
        }
        // A narrow specular layer lights the lip mask. Preserve dark roots
        // and a broader sheen on the strands facing the key light.
        if (subIdx == 11) {
            const float h = std::max(0.f, dot(lightDirs[0], nPs2));
            lit = 0.10f + 1.45f * std::pow(h, 10.f);
        } else if (subIdx >= 34) {
            const float h = std::max(0.f, dot(lightDirs[0], nPs2));
            lit = 0.45f * lit + 0.55f * h * h * h * h;
        } else {
            lit = std::max(0.f, lit * 0.94f - 0.16f);
        }
        // GS vertex modulation has headroom above unity (0x80), particularly
        // on sunlit hair and skin.
        const uint8_t c = uint8_t(clampf(lit * 128.f, 0.f, 255.f));
        // Skinning happens in PS2 1/16m Y-down space; convert to GL world metres and add rootPosGl.
        const Vec3 pGl = Vec3{pPs2.x, -pPs2.y, -pPs2.z} * (1.f / 16.f) + rootPosGl;
        outVerts.push_back({pGl.x, pGl.y, pGl.z, tc.u, tc.v, c, c, c, 0x80});
    }
}

bool OpeningData::unpackIntertitle(int idx, Intertitle& out) const {
    if (!loaded || idx < 0 || idx >= 5) return false;
    size_t sz = 0;
    const uint8_t* compressed = partPtr(raw0897, offs0897, size_t(142 + idx), sz);
    if (!compressed) return false;
    std::vector<uint8_t> raw;
    if (!lzhUnpack(compressed, sz, raw)) return false;

    GsMem gs;
    gs.upload(raw.data(), raw.size());
    out.duration = interDurations[idx];
    out.pages.clear();
    out.sprites.clear();

    const auto& specs = interTables[idx];
    const auto& tex0s = interTex0s[idx];
    // TEX0s with different palettes point into the same large sheet. Copying
    // each whole page overflows the HUD atlas and aliases later layers to (0,0).
    out.sprites = specs;
    for (size_t i = 0; i < specs.size(); ++i) {
        auto& sp = out.sprites[i];
        const int u = int(sp.u), v = int(sp.v);
        const int w = int(std::ceil(sp.u + sp.w)) - u, h = int(std::ceil(sp.v + sp.h)) - v;
        Page crop = decodeRegion(gs, tex0s[i], w, h, true, u, v);
        if (crop.px.empty()) return false;
        sp.u -= u;
        sp.v -= v;
        sp.page = int(out.pages.size());
        out.pages.push_back(std::move(crop));
    }

    // Identify dot tile (32x32) and main word layers
    out.dotIdx = -1;
    out.wordFirst = int(specs.size());
    out.wordCount = 0;
    for (size_t i = 0; i < specs.size(); ++i) {
        if (specs[i].w == 32.f && specs[i].h == 32.f && specs[i].delay == 0 && out.dotIdx < 0) {
            out.dotIdx = int(i);
            out.wordFirst = int(i + 1);
            out.wordCount = int(specs.size()) - out.wordFirst;
            break;
        }
    }
    return !out.pages.empty();
}

}  // namespace rrv
