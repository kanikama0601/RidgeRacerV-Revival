#pragma once
#include "game/game.h"

namespace rrv {

// Follows the driving line: aims at a point ahead, lifts for corners.
inline Controls autopilot(const Game& g) {
    const Vehicle& v = g.vehicle();
    const Track& t = g.track();
    const int n = int(t.points.size());
    const auto& aim = t.points[size_t((v.where.index + 6 + int(v.speed * 0.28f)) % n)];
    const Vec3 d = aim.pos - v.pos;
    const float e = wrapPi(std::atan2(d.x, -d.z) - v.heading);
    const auto &a = t.points[size_t(v.where.index)], &far = t.points[size_t((v.where.index + 10 + int(v.speed * 0.8f)) % n)];
    const float bend = std::fabs(wrapPi(std::atan2(far.fwd.x, -far.fwd.z) - std::atan2(a.fwd.x, -a.fwd.z)));
    const float want = clampf(70 - bend * 30, 20, 70);
    Controls c;
    c.steer = clampf(e * 3.2f, -1, 1);
    c.throttle = v.speed < want ? 1.f : 0.f;
    c.brake = v.speed > want + 6 ? 0.8f : 0.f;
    return c;
}

}  // namespace rrv
