#include "data/ambience.h"

#include <algorithm>
#include <memory>

#include "data/bytes.h"
#include "data/disc.h"
#include "game/ps2math.h"

namespace rrv {
namespace {

// From the original's tables, per course and time of day (0 DAY, 1 EVENING, 2 NIGHT; 0: unavailable).
struct Look {
    int lights, mirror;        // files
    float r, g, b, near, far;  // haze; distances in 1/16 m
};
const Look kLooks[7 * 3] = {
    {449, 262, 110, 150, 170, 800, 12000}, {450, 264, 110, 100, 85, 800, 10000}, {451, 266, 17, 23, 19, 2000, 12000},
    {452, 262, 110, 150, 180, 600, 12000}, {453, 264, 110, 100, 90, 700, 10000}, {0, 0, 0, 0, 0, 0, 0},
    {454, 261, 110, 150, 170, 600, 12000}, {455, 263, 110, 100, 90, 600, 10000}, {456, 267, 7, 13, 5, 2000, 12100},
    {457, 262, 140, 200, 225, 800, 11000}, {458, 264, 110, 100, 90, 800, 11000}, {0, 0, 0, 0, 0, 0, 0},
    {459, 261, 110, 150, 190, 600, 15000}, {0, 0, 0, 0, 0, 0, 0}, {460, 265, 17, 23, 19, 2000, 15000},
    {0, 0, 0, 0, 0, 0, 0}, {461, 264, 110, 100, 85, 800, 10000}, {462, 268, 7, 13, 5, 2000, 12000},
    {0, 0, 0, 0, 0, 0, 0}, {463, 264, 110, 100, 90, 600, 28000}, {0, 0, 0, 0, 0, 0, 0},
};
constexpr int kDefaultTime[7] = {0, 0, 0, 0, 2, 1, 1};
constexpr int kNight = 2;

struct Span { int from, to, scenery; };
constexpr int kEnd = 1 << 20;
const std::vector<Span> kScenery[] = {
    {{-100, 241, 2}, {241, 327, 1}, {334, 1262, 3}, {1262, 1421, 1}, {1424, kEnd, 2}},
    {{-100, 340, 2}, {340, 861, 3}, {861, 947, 2}, {947, 1026, 1}, {1038, 1968, 3}, {1968, 2124, 1}, {2127, kEnd, 2}},
    {{-100, 1034, 2}, {1034, 1269, 1}, {1272, kEnd, 2}},
    {{-100, 334, 2}, {334, 415, 1}, {421, 1523, 3}, {1528, 1696, 1}, {1702, kEnd, 2}},
    {{-100, 1699, 2}, {1703, 1935, 1}, {1938, kEnd, 2}},
    {{-100, 849, 2}, {849, 1571, 3}, {1571, 1651, 2}, {1651, 1734, 1}, {1737, 2843, 3}, {2847, 3014, 1}, {3018, kEnd, 2}},
    {{-100, 128, 2}, {128, 181, 1}, {181, 922, 3}, {922, 981, 1}, {981, kEnd, 2}},
};
// The images inside a mirror file. The scenery uses the lower half of its picture.
constexpr uint64_t kSky = 0x20047385ddb09180u;
constexpr uint64_t kBands[] = {0x20047365dec09380u, 0x20047345e2c11080u, 0x20047325e2411080u};

Vec3 mixed(Vec3 a, Vec3 b, float t) { return a + (b - a) * t; }

}  // namespace

int Ambience::defaultTime(int course) {
    return course >= 0 && course < 7 ? kDefaultTime[course] : 0;
}

bool Ambience::validTime(int course, int time) {
    return course >= 0 && course < 7 && time >= 0 && time < 3 && kLooks[course * 3 + time].lights != 0;
}

bool Ambience::load(Disc& disc, int course, int points, int time) {
    if (course < 0 || course >= 7) return false;
    if (!validTime(course, time)) time = kDefaultTime[course];
    const Look& look = kLooks[course * 3 + time];
    course_ = course;
    points_ = points;
    night = time == kNight;
    fog = Vec3{look.r, look.g, look.b} * (1 / 255.f);
    fogNear = look.near / 16;
    fogFar = look.far / 16;

    std::vector<uint8_t> f;
    if (!disc.load(look.lights, f) || f.size() < 16 + 40) return false;
    const uint8_t* d = f.data() + 16;
    const size_t size = f.size() - 16, half = size_t(points + 1) / 2;
    const uint32_t n = u32(d), dirs = u32(d + 4), colours = u32(d + 8);
    if (n > 64 || dirs + size_t(n) * 64 > size || colours + size_t(n) * 64 > size) return false;
    sets_.assign(n, {});
    for (uint32_t i = 0; i < n; ++i) {
        auto row = [&](size_t o, int k) { const uint8_t* p = d + o + i * 64 + size_t(k) * 16; return Vec3{f32(p), f32(p + 4), f32(p + 8)}; };
        for (int k = 0; k < 3; ++k) { sets_[i].dir[k] = row(dirs, k); sets_[i].colour[k] = row(colours, k); }
        sets_[i].ambient = row(colours, 3);
    }
    for (int side = 0; side < 2; ++side) {  // runs of {set, length}
        std::vector<uint8_t>& out = side ? right_ : left_;
        out.clear();
        for (size_t o = u32(d + 12 + side * 4); out.size() < size_t(points); o += 2) {
            if (o + 2 > size || d[o] >= n || !d[o + 1]) return false;
            out.insert(out.end(), d[o + 1], d[o]);
        }
    }
    for (int k = 0; k < 5; ++k) {
        const size_t o = u32(d + 20 + k * 4);
        if (o + half > size) return false;
        share_[k].assign(d + o, d + o + half);
    }

    if (!disc.load(look.mirror, f) || f.size() < 32) return false;
    auto gs = std::make_unique<GsMem>();
    gs->upload(f.data() + 16, f.size() - 16);
    for (int i = -1; i < 3; ++i) {
        Page& p = i < 0 ? sky : scenery[i];
        const Sampler tex(*gs, i < 0 ? kSky : kBands[i]);
        p = {tex.w, 128, i >= 0, {}};
        p.px.resize(size_t(p.w) * p.h);
        for (int y = 0; y < p.h; ++y)
            for (int x = 0; x < p.w; ++x) p.px[size_t(y) * p.w + x] = tex(uint32_t(x), uint32_t(i < 0 ? y : y + 128));
    }
    return true;
}

Ambience::Set Ambience::mix(const Set& a, const Set& b, float t) const {
    Set r;
    for (int k = 0; k < 3; ++k) { r.dir[k] = mixed(a.dir[k], b.dir[k], t); r.colour[k] = mixed(a.colour[k], b.colour[k], t); }
    r.ambient = mixed(a.ambient, b.ambient, t);
    return r;
}

Ambience::Set Ambience::sample(int point, float across) const {
    const float lane = clampf(across * 2, -2, 2) + 2;
    const int k = std::min(int(lane), 3);
    auto share = [&](int i) { const uint8_t v = share_[i][size_t(point) / 2]; return float(point & 1 ? v >> 4 : v & 15) / 15; };
    return mix(sets_[left_[size_t(point)]], sets_[right_[size_t(point)]], lerp(share(k), share(k + 1), lane - float(k)));
}

CarLight Ambience::light(const Road& road, int point, const Road::Place& at) const {
    const Set s = mix(sample(road.wrap(point), at.across), sample(road.wrap(point + 1), at.across), clampf(at.part, 0, 1));
    CarLight l;
    for (int k = 0; k < 3; ++k) { l.to[k] = toView(norm(s.dir[k]) * -1); l.colour[k] = s.colour[k]; }
    l.ambient = s.ambient;
    return l;
}

Reflection Ambience::reflection(const Road& road, int point, const Road::Place& at, float metres) const {
    Reflection r;
    for (const Span& s : kScenery[course_]) {
        if (point < s.from || point >= s.to) continue;
        r.scenery = s.scenery;
        r.strength = clampf(std::min(float(point - s.from) + at.part, float(s.to - point) - at.part) / 3, 0, 1);
        break;
    }
    r.scroll = -std::fmod(metres * 100 / 64, 512.f);
    r.across = at.across;
    const float a = road.points[size_t(road.wrap(point))].heading, b = road.points[size_t(road.wrap(point + 1))].heading;
    r.heading = a + wrapPi(b - a) * at.part;
    r.glowing = night || r.scenery == 1;
    return r;
}

}  // namespace rrv
