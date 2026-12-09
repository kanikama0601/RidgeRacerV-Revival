#include "data/courseintro.h"

#include <algorithm>
#include <cstring>
#include <memory>

#include "data/bytes.h"
#include "data/disc.h"
#include "data/gsmem.h"

namespace rrv {
namespace {

constexpr uint32_t kBundleTable = 0x30adf8;
constexpr int kBaseBundleFile = 810;
constexpr int kBaseLogoFile = 775;
constexpr uint64_t kLogoTex0 = 0x2003dc05e5421a80ULL;  // sprite[271]: 396x24
constexpr int kLogoW = 396, kLogoH = 24;

template <class ReadVert>
void appendStripMesh(const uint8_t* sub, size_t subLen, size_t stride, std::vector<IntroVertex>& out, ReadVert&& readVert) {
    if (subLen < 4) return;
    const uint16_t nstrips = u16(sub);
    size_t pos = 4;
    for (uint16_t s = 0; s < nstrips && pos + 4 <= subLen; ++s) {
        const uint32_t k = u32(sub + pos);
        pos += 4;
        if (k > (subLen - pos) / stride) break;
        if (k >= 3) {
            IntroVertex a = readVert(sub + pos);
            IntroVertex b = readVert(sub + pos + stride);
            for (uint32_t i = 2; i < k; ++i) {
                IntroVertex c = readVert(sub + pos + size_t(i) * stride);
                if (i & 1) {
                    out.push_back(a);
                    out.push_back(c);
                    out.push_back(b);
                } else {
                    out.push_back(a);
                    out.push_back(b);
                    out.push_back(c);
                }
                a = b;
                b = c;
            }
        }
        pos += size_t(k) * stride;
    }
}

}  // namespace

bool CourseIntroData::load(Disc& disc, int course, bool reverse) {
    spline.clear();
    road.clear();
    markers.clear();
    buildings.clear();
    for (SubMesh& m : markerSubs) m = {};
    for (SubMesh& b : buildingSubs) b = {};
    vis.clear();
    visDiv = 60;

    if (course < 0 || course >= 7) return false;
    int file = kBaseBundleFile + (reverse ? 7 : 0) + course;
    if (const uint8_t* tbl = disc.table(kBundleTable))
        file = int(u32(tbl + size_t((reverse ? 7 : 0) + course) * 8));

    std::vector<uint8_t> d;
    if (!disc.load(file, d) || d.size() < 24) return false;
    const uint32_t cnt = u32(d.data());
    if (cnt < 5 || 4 + size_t(cnt) * 4 > d.size()) return false;

    uint32_t offs[6] = {};
    for (uint32_t i = 0; i < 5; ++i) offs[i] = u32(&d[4 + size_t(i) * 4]);
    offs[5] = uint32_t(d.size());
    for (uint32_t i = 0; i < 5; ++i)
        if (offs[i] > offs[i + 1] || offs[i + 1] > d.size()) return false;

    // sec[0]: flyover spline in metres; n == 1371 shifts origin by (-1000, 0, -500) in PS2 space (F_27daf8)
    const uint8_t* s0 = &d[offs[0]];
    const size_t s0Len = offs[1] - offs[0];
    if (s0Len < 12) return false;
    const uint32_t n = u32(s0);
    const uint32_t ptsOff = u32(s0 + 8);
    if (ptsOff > s0Len || size_t(n) > (s0Len - ptsOff) / 64) return false;
    const float sx = n == 1371 ? 1000.f : 0.f;
    const float sz = n == 1371 ? 500.f : 0.f;
    spline.resize(n);
    for (uint32_t i = 0; i < n; ++i) {
        const uint8_t* p = s0 + ptsOff + size_t(i) * 64;
        spline[i] = {f32(p) - sx, -f32(p + 4), -(f32(p + 8) - sz)};
    }

    // sec[1]: road ribbon (1 submesh, s16[4] in 1/16 m units)
    const uint8_t* s1 = &d[offs[1]];
    const size_t s1Len = offs[2] - offs[1];
    if (s1Len >= 8 && u32(s1) >= 1) {
        const uint32_t subOff = u32(s1 + 4);
        if (subOff < s1Len) {
            appendStripMesh(s1 + subOff, s1Len - subOff, 8, road, [&](const uint8_t* v) -> IntroVertex {
                return {float(s16(v)) / 16.f, -float(s16(v + 2)) / 16.f, -float(s16(v + 4)) / 16.f, 0x80, 0x80, 0x80, 0x80};
            });
        }
    }

    // sec[2]: visibility & fog table
    const uint8_t* s2 = &d[offs[2]];
    const size_t s2Len = offs[3] - offs[2];
    if (s2Len >= 8) {
        const uint32_t rows = u32(s2);
        visDiv = std::max(1, int(u32(s2 + 4)));
        const uint32_t maxRows = uint32_t((s2Len - 8) / 16);
        vis.resize(std::min(rows, maxRows));
        for (size_t i = 0; i < vis.size(); ++i) {
            const uint8_t* r = s2 + 8 + i * 16;
            vis[i].fogNear = r[0];
            vis[i].fogScale = r[1];
            std::memcpy(vis[i].vis, r + 2, 14);
        }
    }

    auto readColored = [](const uint8_t* v) -> IntroVertex {
        return {f32(v) / 16.f, -f32(v + 4) / 16.f, -f32(v + 8) / 16.f, v[12], v[13], v[14], v[15]};
    };

    // sec[3]: 3 marker submeshes
    const uint8_t* s3 = &d[offs[3]];
    const size_t s3Len = offs[4] - offs[3];
    if (s3Len >= 4) {
        const uint32_t subcnt = std::min<uint32_t>(3, u32(s3));
        if (4 + size_t(subcnt) * 4 <= s3Len) {
            for (uint32_t i = 0; i < subcnt; ++i) {
                const uint32_t subOff = u32(s3 + 4 + size_t(i) * 4);
                const uint32_t subEnd = (i + 1 < subcnt) ? u32(s3 + 4 + size_t(i + 1) * 4) : uint32_t(s3Len);
                if (subOff <= subEnd && subEnd <= s3Len) {
                    const uint32_t first = uint32_t(markers.size());
                    appendStripMesh(s3 + subOff, subEnd - subOff, 16, markers, readColored);
                    markerSubs[i] = {first, uint32_t(markers.size()) - first};
                }
            }
        }
    }

    // sec[4]: 14 building submeshes
    const uint8_t* s4 = &d[offs[4]];
    const size_t s4Len = offs[5] - offs[4];
    if (s4Len >= 4) {
        const uint32_t subcnt = std::min<uint32_t>(14, u32(s4));
        if (4 + size_t(subcnt) * 4 <= s4Len) {
            for (uint32_t i = 0; i < subcnt; ++i) {
                const uint32_t subOff = u32(s4 + 4 + size_t(i) * 4);
                const uint32_t subEnd = (i + 1 < subcnt) ? u32(s4 + 4 + size_t(i + 1) * 4) : uint32_t(s4Len);
                if (subOff <= subEnd && subEnd <= s4Len) {
                    const uint32_t first = uint32_t(buildings.size());
                    appendStripMesh(s4 + subOff, subEnd - subOff, 16, buildings, readColored);
                    buildingSubs[i] = {first, uint32_t(buildings.size()) - first};
                }
            }
        }
    }

    return !spline.empty();
}

bool loadIntroLogo(Disc& disc, int logoIdx, Page& out) {
    out = {};
    if (logoIdx < 0 || logoIdx >= 24) return false;
    std::vector<uint8_t> d;
    if (!disc.load(kBaseLogoFile + logoIdx, d)) return false;
    auto gs = std::make_unique<GsMem>();
    if (!gs->upload(d.data(), d.size())) return false;
    const Sampler s(*gs, kLogoTex0);
    if (s.w < kLogoW || s.h < kLogoH) return false;
    out = {kLogoW, kLogoH, false, std::vector<uint32_t>(size_t(kLogoW) * size_t(kLogoH))};
    for (int y = 0; y < kLogoH; ++y)
        for (int x = 0; x < kLogoW; ++x) {
            const uint32_t c = s(uint32_t(x), uint32_t(y));
            const uint32_t a = c >> 24;
            const uint32_t r = ((c & 0xff) * a + 127) / 255;
            const uint32_t g = (((c >> 8) & 0xff) * a + 127) / 255;
            const uint32_t b = (((c >> 16) & 0xff) * a + 127) / 255;
            out.px[size_t(y) * size_t(kLogoW) + size_t(x)] = r | (g << 8) | (b << 16) | (a << 24);
        }
    return true;
}

}  // namespace rrv
