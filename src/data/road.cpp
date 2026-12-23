#include "data/road.h"

#include <algorithm>
#include <cstddef>

#include "data/bytes.h"
#include "game/ps2math.h"

namespace rrv {
namespace {

// Turns the world so that `direction` becomes +z.
Mat3 facing(Vec3 d) {
    const float yaw = -atan2Step(d.x, d.z), pitch = atan2Step(d.y, std::sqrt(d.x * d.x + d.z * d.z));
    return turnX(turnY({}, yaw), pitch);
}
float crossZ(Vec3 a, Vec3 b) { return a.x * b.y - a.y * b.x; }
float crossGround(Vec3 a, Vec3 b) { return a.x * b.z - a.z * b.x; }
constexpr float kInside = -0.0001f;

}  // namespace

bool Road::load(const std::vector<uint8_t>& f, int course, bool backwards) {
    if (f.size() < 40) return false;
    // F_215cb0: the start's second half is for the races run backwards.
    const size_t line = u32(&f[4]), start = u32(&f[8]) + (backwards ? 368 : 0), zones = u32(&f[32]);
    if (line + 16 > f.size() || start + 80 > f.size()) return false;
    const uint32_t n = u32(&f[line]);
    const size_t a = line + u32(&f[line + 8]), b = line + u32(&f[line + 12]);
    if (n < 16 || n > 8192 || a + size_t(n) * 64 > f.size() || b + size_t(n) * 40 > f.size()) return false;
    points.assign(n, {});
    lengthCm = 0;
    for (uint32_t i = 0; i < n; ++i) {
        Point& p = points[i];
        const uint8_t *q = &f[a + i * 64], *w = &f[b + i * 40];
        p.pos = {f32(q), f32(q + 4), f32(q + 8)};
        for (int k = 0; k < 6; ++k) {
            const uint8_t* e = q + 16 + k * 8;
            p.edge[k] = Vec3{float(s16(e)), float(s16(e + 2)), float(s16(e + 4))} * 0.01f;
            p.flags[k] = u16(e + 6);
        }
        p.lengthCm = int(u32(w));
        p.heading = f32(w + 4);
        p.half[0] = f32(w + 8);
        p.half[1] = f32(w + 12);
        p.run[0] = f32(w + 16);
        p.run[1] = f32(w + 20);
        p.axis = f32(w + 24);
        p.length = f32(w + 28);
        p.spread = f32(w + 32);
        if (zones + 8 + size_t(i) * 4 + 4 <= f.size()) p.zone = u32(&f[zones + 8 + i * 4]);
        lengthCm += p.lengthCm;
    }
    if (course == 2) {  // the original smooths a bump here as it loads the course
        points[149].pos.y -= 0.05f;
        points[150].pos.y -= 0.06f;
        points[151].pos.y -= 0.05f;
    }
    roughKerbs = course != 6;
    reverse = backwards;
    startLine = wrap(int(u32(&f[start])));
    if (lengthCm <= 0) return false;
    for (size_t k = 0; k < 2; ++k) {
        section[k] = wrap(int(u32(&f[start + 4 + k * 4])));
        // As the car counts its way: forwards the numbers fall.
        int cm = reverse ? 0 : -points[size_t(startLine)].lengthCm;
        for (int i = startLine; i != section[k]; i = wrap(i + onward())) cm += points[size_t(i)].lengthCm;
        sectorCm[k] = (cm % lengthCm + lengthCm) % lengthCm;
    }
    grid.clear();
    gridPoint.clear();
    this->line.clear();
    // The racing line, for the direction the race runs (F_215cf0).
    const size_t lines = u32(&f[12]);
    if (lines + 16 <= f.size()) {
        const size_t at = lines + u32(&f[lines + (backwards ? 12 : 8)]);
        if (at + size_t(n) * 32 <= f.size()) {
            this->line.resize(n);
            for (uint32_t i = 0; i < n; ++i) {
                const uint8_t* q = &f[at + i * 32];
                Line& l = this->line[i];
                l.offset = Vec3{float(s16(q)), float(s16(q + 2)), float(s16(q + 4))} * 0.01f;
                l.heading = f32(q + 8);
                l.length = f32(q + 12);
                l.spread = f32(q + 16);
                l.ideal = f32(q + 20);
                l.room[0] = f32(q + 24);
                l.room[1] = f32(q + 28);
            }
        }
    }
    int at = startLine + int(u32(&f[start + 12]));
    for (size_t k = 0; k < 16 && start + 80 + k * 16 + 16 <= f.size(); ++k) {
        const uint8_t* g = &f[start + 80 + k * 16];
        grid.push_back({f32(g), f32(g + 8), f32(g + 12)});
        gridPoint.push_back(wrap(at));
        at += s16(&f[start + 32 + k * 2]);
    }
    return true;
}

int Road::nearest(Vec3 p) const {
    size_t best = 0;
    float bestD = 1e30f;
    for (size_t i = 0; i < points.size(); ++i) {
        const Vec3 d = points[i].pos - p;
        const float l = d.x * d.x + d.z * d.z;
        if (l < bestD) { bestD = l; best = i; }
    }
    return find(p, int(best));
}

int Road::find(Vec3 p, int from) const {
    const int n = int(points.size());
    int i = from;
    for (int step = 1; step <= n; ++step) {
        const Point &a = points[size_t(i)], &b = points[size_t(i + 1 == n ? 0 : i + 1)];
        const Vec3 q = p - a.pos, ab = b.pos - a.pos;
        if (crossGround(b.edge[5] - b.edge[0], q - (ab + b.edge[5])) >= kInside &&
            crossGround(a.edge[0] - a.edge[5], q - a.edge[0]) >= kInside) return i;
        i = wrap(step & 1 ? i + step : i - step);  // +1, -1, +2, -2 ...
    }
    return from;
}

Road::Place Road::place(Vec3 p, int i) const {
    const Point& a = points[size_t(i)];
    const Vec3 v = turnY({}, a.axis) * (p - a.pos);
    Place r;
    r.lateral = v.z;
    const float len = a.length + a.spread * v.z;
    r.along = std::min(std::max(v.x, 0.f), len);
    r.part = std::min(r.along / len, 1.f);
    r.across = v.z / a.half[v.z >= 0];
    return r;
}

Road::Ground Road::ground(Vec3 p, Vec3 down, int i, bool smooth) const {
    const Point &A = points[size_t(i)], &B = points[size_t(wrap(i + 1))];
    const Mat3 m = facing(down);
    Vec3 wa, wb, wc, wd, a, b, c, d;
    // The four corners of one strip, in the world and looking along `down`.
    auto corner = [&](const Point& q, int k, Vec3& world, Vec3& seen) { world = q.pos + q.edge[k]; seen = m * (world - p); };
    corner(A, 0, wa, a);
    corner(B, 0, wc, c);
    int k = 0;
    for (;; ++k) {
        corner(A, k + 1, wb, b);
        corner(B, k + 1, wd, d);
        const float left = crossZ(c, a), right = crossZ(b, d);
        if (left >= kInside && right >= kInside) break;
        // Beyond a wall the road goes on as it was.
        if (k < 3 && left < 0 && ((A.flags[k] | B.flags[k]) & 0x8000)) break;
        if (k >= 2 && right < 0 && ((A.flags[k + 1] | B.flags[k + 1]) & 0x8000)) break;
        if (k == 4) break;
        wa = wb; wc = wd;
        a = b; c = d;
    }
    Vec3 n = cross(d - a, c - b);
    if (smooth && k == 2) {
        // The middle strip bends from one triangle's slope to the other's.
        const float z = (turnY({}, A.axis) * (p - A.pos)).z;
        const float t = z / A.run[z >= 0];
        const Vec3 side = t < 0 ? cross(a - c, b - a) : cross(b - a, d - b);
        n = norm(side * std::fabs(t) + n * (1 - std::fabs(t)));
    }
    Ground g;
    g.distance = n.z == 0 ? 100 : dot(n, a) / n.z;
    g.normal = norm(cross(wc - wb, wd - wa));
    g.surface = A.flags[k] & 15;
    return g;
}

Road::Wall Road::wall(Vec3 p, int from, bool positive) const {
    const int i = find(p, from);
    const Point &A = points[size_t(i)], &B = points[size_t(wrap(i + 1))];
    // The innermost wall line on this side, at both ends of the stretch.
    auto line = [&](const Point& q) {
        int k = 0;
        if (positive) {
            for (int j = 5; j >= 3; --j) if (q.flags[j] & 0x8000) k = j;
            return std::max(k - 1, 0);
        }
        for (int j = 0; j < 3; ++j) if (q.flags[j] & 0x8000) k = j;
        return k;
    };
    const int ka = line(A), kb = line(B);
    Vec3 a = A.pos + A.edge[ka], b = A.pos + A.edge[ka + 1], c = B.pos + B.edge[kb], d = B.pos + B.edge[kb + 1];
    const Vec3 up = norm(cross(c - b, d - a)) * 10;
    if (positive) { a = b + up; c = d + up; } else { b = a + up; d = c + up; }
    Wall w;
    w.normal = norm(cross(c - b, d - a));
    const Mat3 m = facing(w.normal);
    w.depth = (m * (a - p)).z;
    w.hit = w.depth < 0;
    return w;
}

}  // namespace rrv
