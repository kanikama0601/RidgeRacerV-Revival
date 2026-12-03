#include "data/track.h"

#include <algorithm>
#include <cmath>
#include <cstdlib>

#include "data/bytes.h"

namespace rrv {

bool Track::load(const std::vector<unsigned char>& f) {
    if (f.size() < 16) return false;
    const uint32_t n = u32(&f[0]), a = u32(&f[8]), b = u32(&f[12]);
    if (n < 16 || n > 8192 || size_t(a) + size_t(n) * 64 > f.size() || size_t(b) + size_t(n) * 40 > f.size()) return false;
    points.resize(n);
    for (uint32_t i = 0; i < n; ++i) {
        Point& p = points[i];
        const uint8_t* q = &f[a + i * 64];
        const uint8_t* w = &f[b + i * 40];
        p.pos = {f32(q), -f32(q + 4), -f32(q + 8)};
        p.left = f32(w + 8);
        p.rightW = f32(w + 12);
    }
    float d = 0;
    for (uint32_t i = 0; i < n; ++i) {
        Point& p = points[i];
        const Vec3 prev = points[(i + n - 1) % n].pos, next = points[(i + 1) % n].pos;
        p.fwd = next - prev;
        p.fwd.y = 0;
        p.fwd = norm(p.fwd);
        p.right = {-p.fwd.z, 0, p.fwd.x};
        p.dist = d;
        const Vec3 s = next - p.pos;
        d += std::sqrt(dot(s, s));
    }
    length = d;
    // The gradient between two points is a step function; driving over it raw shakes
    // the car and the camera at every point.
    for (uint32_t i = 0; i < n; ++i) {
        float sum = 0, weight = 0;
        for (int k = -4; k <= 4; ++k) {
            const Vec3 a = points[(i + n + k - 1) % n].pos, b = points[(i + n + k + 1) % n].pos;
            const float run = std::sqrt((b.x - a.x) * (b.x - a.x) + (b.z - a.z) * (b.z - a.z)), w = float(5 - std::abs(k));
            if (run < 0.01f) continue;
            sum += w * (b.y - a.y) / run;
            weight += w;
        }
        points[i].slope = weight > 0 ? sum / weight : 0;
    }
    return true;
}

Track::Where Track::locate(Vec3 p, int hint) const {
    const int n = int(points.size());
    auto d2 = [&](int i) { const Vec3 v = p - points[i].pos; return v.x * v.x + v.z * v.z; };
    int best = 0;
    if (hint < 0) {
        for (int i = 1; i < n; ++i) if (d2(i) < d2(best)) best = i;
    } else {
        best = hint;
        for (int k = -12; k <= 12; ++k) { const int i = (hint + k + n) % n; if (d2(i) < d2(best)) best = i; }
    }
    // Project on the segment that starts at or before the nearest point.
    const Vec3 v = p - points[best].pos;
    const int i0 = v.x * points[best].fwd.x + v.z * points[best].fwd.z >= 0 ? best : (best + n - 1) % n;
    const Point &a = points[i0], &b = points[(i0 + 1) % n];
    Vec3 s = b.pos - a.pos;
    const float len2 = std::max(s.x * s.x + s.z * s.z, 1e-4f);
    const Vec3 r = p - a.pos;
    const float t = clampf((r.x * s.x + r.z * s.z) / len2, 0, 1);

    Where w;
    w.index = i0;
    w.t = t;
    w.fwd = norm(a.fwd * (1 - t) + b.fwd * t);
    w.right = {-w.fwd.z, 0, w.fwd.x};
    const Vec3 c = a.pos + s * t;
    w.lateral = (p.x - c.x) * w.right.x + (p.z - c.z) * w.right.z;
    w.left = lerp(a.left, b.left, t);
    w.rightW = lerp(a.rightW, b.rightW, t);
    w.surface = {p.x, c.y, p.z};  // the road is level across its width
    const Vec3 along = norm(Vec3{w.fwd.x, lerp(a.slope, b.slope, t), w.fwd.z});
    w.up = norm(cross(w.right, along));
    w.dist = a.dist + t * std::sqrt(dot(s, s));
    return w;
}

}  // namespace rrv
