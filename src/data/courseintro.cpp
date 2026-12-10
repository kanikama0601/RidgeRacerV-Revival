#include "data/courseintro.h"

#include <algorithm>
#include <climits>
#include <cmath>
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
void readStrips(const uint8_t* sub, size_t subLen, size_t stride, IntroMesh& out, ReadVert&& readVert) {
    out = {};
    if (subLen < 4) return;
    const uint16_t nstrips = u16(sub);
    size_t pos = 4;
    for (uint16_t s = 0; s < nstrips && pos + 4 <= subLen; ++s) {
        const uint32_t k = u32(sub + pos);
        pos += 4;
        if (k > (subLen - pos) / stride) break;
        out.strips.push_back(uint32_t(out.vertices.size()));
        for (uint32_t i = 0; i < k; ++i) out.vertices.push_back(readVert(sub + pos + size_t(i) * stride));
        pos += size_t(k) * stride;
    }
    out.strips.push_back(uint32_t(out.vertices.size()));
}

// Submesh `i` of a section that lists its submeshes' offsets.
bool subOf(const uint8_t* sec, size_t len, uint32_t i, uint32_t count, size_t& from, size_t& to) {
    from = u32(sec + 4 + size_t(i) * 4);
    to = i + 1 < count ? u32(sec + 4 + size_t(i + 1) * 4) : len;
    return from <= to && to <= len;
}

}  // namespace

bool CourseIntroData::load(Disc& disc, int course, bool reverse) {
    spline.clear();
    if (course < 0 || course >= 7) return false;
    int file = kBaseBundleFile + (reverse ? 7 : 0) + course;
    if (const uint8_t* tbl = disc.table(kBundleTable))
        file = int(u32(tbl + size_t((reverse ? 7 : 0) + course) * 8));
    std::vector<uint8_t> d, c;
    if (disc.load(510, c)) setColours(c);
    return disc.load(file, d) && parse(d);
}

void CourseIntroData::setColours(const std::vector<uint8_t>& file) {
    for (int i = 0; i < 4; ++i)
        if (file.size() >= 32 + size_t(96 + i) * 4) std::memcpy(colours[i], &file[32 + size_t(92 + i) * 4], 4);
}

bool CourseIntroData::parse(const std::vector<uint8_t>& d) {
    spline.clear();
    road = {};
    for (IntroMesh& m : markers) m = {};
    for (IntroMesh& b : buildings) b = {};
    vis.clear();
    visDiv = 60;

    if (d.size() < 24) return false;
    const uint32_t cnt = u32(d.data());
    if (cnt < 5 || 4 + size_t(cnt) * 4 > d.size()) return false;
    uint32_t offs[6] = {};
    for (uint32_t i = 0; i < 5; ++i) offs[i] = u32(&d[4 + size_t(i) * 4]);
    offs[5] = uint32_t(d.size());
    for (uint32_t i = 0; i < 5; ++i)
        if (offs[i] > offs[i + 1] || offs[i + 1] > d.size()) return false;

    // sec[0]: the flyover's points in metres; the one of 1371 points is moved by (-1000, 0, -500) (F_27daf8)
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
        spline[i] = {f32(p) - sx, f32(p + 4), f32(p + 8) - sz};
    }

    // sec[1]: the road, one submesh of s16 corners
    const uint8_t* s1 = &d[offs[1]];
    const size_t s1Len = offs[2] - offs[1];
    if (s1Len >= 8 && u32(s1) >= 1) {
        const uint32_t subOff = u32(s1 + 4);
        if (subOff < s1Len)
            readStrips(s1 + subOff, s1Len - subOff, 8, road, [](const uint8_t* v) -> IntroVertex {
                return {float(s16(v)), float(s16(v + 2)), float(s16(v + 4)), 0, 0, 0, 0};
            });
    }

    // sec[2]: for each stretch of the flyover, its fog and which buildings show
    const uint8_t* s2 = &d[offs[2]];
    const size_t s2Len = offs[3] - offs[2];
    if (s2Len >= 8) {
        const uint32_t rows = u32(s2);
        visDiv = int(u32(s2 + 4));
        vis.resize(std::min<size_t>(rows, (s2Len - 8) / 16));
        for (size_t i = 0; i < vis.size(); ++i) {
            const uint8_t* r = s2 + 8 + i * 16;
            vis[i].fogNear = r[0];
            vis[i].fogScale = r[1];
            std::memcpy(vis[i].vis, r + 2, 14);
        }
    }

    auto coloured = [](const uint8_t* v) -> IntroVertex {
        return {f32(v), f32(v + 4), f32(v + 8), v[12], v[13], v[14], v[15]};
    };
    // sec[3]: 3 marker submeshes; sec[4]: 14 building submeshes
    const uint8_t* s3 = &d[offs[3]];
    const size_t s3Len = offs[4] - offs[3];
    if (s3Len >= 4) {
        const uint32_t subs = std::min<uint32_t>(3, u32(s3));
        size_t from, to;
        if (4 + size_t(subs) * 4 <= s3Len)
            for (uint32_t i = 0; i < subs; ++i)
                if (subOf(s3, s3Len, i, subs, from, to)) readStrips(s3 + from, to - from, 16, markers[i], coloured);
    }
    const uint8_t* s4 = &d[offs[4]];
    const size_t s4Len = offs[5] - offs[4];
    if (s4Len >= 4) {
        const uint32_t subs = std::min<uint32_t>(14, u32(s4));
        size_t from, to;
        if (4 + size_t(subs) * 4 <= s4Len)
            for (uint32_t i = 0; i < subs; ++i)
                if (subOf(s4, s4Len, i, subs, from, to)) readStrips(s4 + from, to - from, 16, buildings[i], coloured);
    }
    return !spline.empty() && visDiv > 0 && !vis.empty();
}

namespace {

// The VU's ftoi4, which saturates.
int32_t ftoi4(float v) {
    const double f = double(v) * 16.0;
    if (!(f == f)) return 0;
    if (f >= 2147483647.0) return INT32_MAX;
    if (f <= -2147483648.0) return INT32_MIN;
    return int32_t(f);
}

// A corner on the original's screen (F_259478, F_2590e8): view space times the projection of
// F_220e58, then ftoi4. `gx`, `gy` are in sixteenths of a pixel with the middle at 2048. The
// fourth word it stores is w through ftoi4, and the GS takes its bit 15 as "draw nothing" (ADC):
// a corner behind the eye does not finish a triangle.
struct Projected { int32_t gx, gy, zi; bool adc; };

}  // namespace

void CourseIntroView::frame(const CourseIntroData& d, int index, bool reverse, IntroScene& out) {
    out.buildings.clear();
    out.road.clear();
    out.markers.clear();
    const int n = int(d.spline.size());
    if (n == 0 || d.vis.empty() || d.visDiv <= 0) return;
    index = ((index % n) + n) % n;

    // The frame is drawn with the camera of the frame before: what F_220e58 made of 0x1ddf650 at
    // its start. On the first, that holds what the executable starts with.
    if (!haveCamera_) camera_ = {{1, 0, 0}, {0, 1, 0}, {0, 0, 1}, {0, 0, -2000}};
    // As the original multiplies it out: the view (rows right, down, ahead and where the eye
    // goes) times the projection of 0x1ddf670, then each corner by the product.
    const Camera& c = camera_;
    const float t[3] = {-(c.eye[0] * c.right[0] + c.eye[1] * c.right[1] + c.eye[2] * c.right[2]),
                        -(c.eye[0] * c.down[0] + c.eye[1] * c.down[1] + c.eye[2] * c.down[2]),
                        -(c.eye[0] * c.ahead[0] + c.eye[1] * c.ahead[1] + c.eye[2] * c.ahead[2])};
    const float view[4][3] = {{c.right[0], c.down[0], c.ahead[0]}, {c.right[1], c.down[1], c.ahead[1]},
                              {c.right[2], c.down[2], c.ahead[2]}, {t[0], t[1], t[2]}};
    float m[4][4];
    for (int i = 0; i < 4; ++i) {
        const float x = view[i][0], y = view[i][1], z = view[i][2], w = i == 3 ? 1.f : 0.f;
        m[i][0] = x + 4.f * z;
        m[i][1] = 0.46f * y + 4.f * z;
        m[i][2] = -0.003046875f * z + 327.68f * w;
        m[i][3] = 0.001953125f * z;
    }
    auto project = [&](const IntroVertex& v) -> Projected {
        float o[4];
        for (int k = 0; k < 4; ++k) o[k] = m[0][k] * v.x + m[1][k] * v.y + m[2][k] * v.z + m[3][k];
        const float q = 1.f / o[3];
        return {ftoi4(o[0] * q), ftoi4(o[1] * q), ftoi4(o[2] * q) >> 4, (ftoi4(o[3]) & 0x8000) != 0};
    };
    auto point = [](const Projected& p, float z, int r, int g, int b, int a) -> IntroPoint {
        // XYZ2 keeps 16 bits of each.
        return {float(p.gx & 0xffff) / 16.f - 2048.f, float(p.gy & 0xffff) / 16.f - 2048.f, z, uint8_t(r), uint8_t(g), uint8_t(b), uint8_t(a)};
    };
    std::vector<IntroPoint> s;
    std::vector<uint8_t> kick;
    auto strips = [&](const IntroMesh& m, std::vector<IntroPoint>& to, auto&& corner) {
        // Triangle strips: each corner from the third on finishes a triangle.
        for (size_t k = 0; k + 1 < m.strips.size(); ++k) {
            s.clear();
            kick.clear();
            bool drawn = true;
            for (uint32_t i = m.strips[k]; i < m.strips[k + 1] && drawn; ++i) {
                IntroPoint p;
                bool on = true;
                drawn = corner(m.vertices[i], p, on);
                s.push_back(p);
                kick.push_back(on);
            }
            if (!drawn) continue;
            for (size_t i = 2; i < s.size(); ++i)
                if (kick[i]) {
                    to.push_back(s[i - 2]);
                    to.push_back(s[i - 1]);
                    to.push_back(s[i]);
                }
        }
    };

    // F_259478: a strip is left out whole if a corner of it is too far (nearer than the fog's
    // start), too near, or off the GS's guard band; alpha grows with nearness and wraps as a byte.
    auto solid = [&](int fogNear, int fogScale) {
        return [=](const IntroVertex& v, IntroPoint& p, bool& on) {
            const Projected q = project(v);
            on = !q.adc;
            if (q.zi < fogNear || float(q.zi) > 507.677551f) return false;
            if (q.gx < 8192 || q.gx > 0xe000 || q.gy < 8192 || q.gy > 0xe000) return false;
            int a = int8_t(uint8_t(((q.zi - fogNear) * (fogScale + 30)) / 32));
            a = a < 0 ? 0 : a > 128 ? 128 : a;
            p = point(q, float(q.zi - fogNear), v.r, v.g, v.b, a);
            return true;
        };
    };

    // Markers, as F_27daf8 asks for them: 2, 1, 0 (the GS draws its packets last first).
    for (int i = 2; i >= 0; --i) strips(d.markers[i], out.markers, solid(0, 0));

    // F_2590e8: the road's colour is 93 plus 95 scaled by its depth, which wraps as a byte; a
    // corner too near or off the guard band does not finish its triangle.
    const uint8_t* c93 = d.colours[1];
    const uint8_t* c95 = d.colours[3];
    strips(d.road, out.road, [&](const IntroVertex& v, IntroPoint& p, bool& on) {
        const Projected q = project(v);
        on = !(q.adc || float(q.zi) > 332.711548f || q.gx < 16384 || q.gx > 0xc000 || q.gy < 16384 || q.gy > 0xc000);
        int zz = q.zi >> 3;
        if (unsigned(zz) > 126u) zz = 0;
        p = point(q, float(zz), (c93[0] + ((zz * c95[0]) >> 8)) & 255, (c93[1] + ((zz * c95[1]) >> 8)) & 255, (c93[2] + ((zz * c95[2]) >> 8)) & 255, 64);
        return true;
    });

    // The camera for the next frame: up from this point and looking 82 points on (F_27daf8).
    const int dir = reverse ? -1 : 1;
    const Vec3 at = d.spline[size_t(((index - 82 * dir) % n + n) % n)];
    const Vec3 from = d.spline[size_t(index)];
    const float eye[3] = {from.x * 16.f, (from.y - 194.7f) * 16.f, from.z * 16.f};
    float ahead[3] = {at.x * 16.f - eye[0], at.y * 16.f - eye[1], at.z * 16.f - eye[2]};
    const float len = std::sqrt(ahead[0] * ahead[0] + ahead[1] * ahead[1] + ahead[2] * ahead[2]);
    const float flat = std::sqrt(ahead[0] * ahead[0] + ahead[2] * ahead[2]);
    if (len > 0 && flat > 0) {
        for (float& a : ahead) a /= len;
        Camera next{};
        next.ahead[0] = ahead[0], next.ahead[1] = ahead[1], next.ahead[2] = ahead[2];
        next.right[0] = ahead[2] * len / flat, next.right[1] = 0, next.right[2] = -ahead[0] * len / flat;
        next.down[0] = ahead[1] * next.right[2] - ahead[2] * next.right[1];
        next.down[1] = ahead[2] * next.right[0] - ahead[0] * next.right[2];
        next.down[2] = ahead[0] * next.right[1] - ahead[1] * next.right[0];
        for (int i = 0; i < 3; ++i) next.eye[i] = eye[i];
        camera_ = next;
    }
    haveCamera_ = true;

    // The fog eases a step a frame towards the stretch's, kept four times finer.
    const CourseIntroData::VisRow& row = d.vis[std::min(size_t(index / d.visDiv), d.vis.size() - 1)];
    fogNear_ += fogNear_ < row.fogNear * 4;
    fogNear_ -= row.fogNear * 4 < fogNear_;
    fogScale_ += fogScale_ < row.fogScale * 4;
    fogScale_ -= row.fogScale * 4 < fogScale_;

    // Buildings: those the stretch shows, 13 down to 0.
    for (int i = 13; i >= 0; --i)
        if (row.vis[i] == 1) strips(d.buildings[i], out.buildings, solid(fogNear_ / 4, fogScale_ / 4));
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
