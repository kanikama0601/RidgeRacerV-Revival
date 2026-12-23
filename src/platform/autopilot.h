#pragma once
#include <algorithm>

#include "game/game.h"

namespace rrv {

// Drives without a driver, for tests: aims ahead along the centre line and slows for bends.
inline Controls autopilot(const Game& g) {
    const Vehicle& v = g.vehicle();
    const Road& r = g.road();
    const float e = angleBetween(v.headingAhead(r, r.onward() * (4 + int(v.speed * 0.22f)), 0), wrapOnce(v.rot.y + kHalfPi));
    const auto& here = r.points[size_t(v.point)];
    float bend = 0;
    for (int k = 4; k < 8 + int(v.speed); k += 4)
        bend = std::max(bend, std::fabs(angleBetween(r.points[size_t(r.wrap(v.point + r.onward() * k))].heading, here.heading)));
    const float want = clampf(75 - bend * 32, 22, 75);
    Controls c;
    c.steer = int(clampf(-e * 2.5f, -1, 1) * 127);
    c.throttle = v.speed < want ? 7 : 0;
    c.brake = v.speed > want + 5 ? 5 : 0;
    return c;
}

}  // namespace rrv
