#include "game/vehicle.h"

#include <algorithm>

namespace rrv {
namespace {
constexpr float kTopSpeed = 67;      // 241 km/h
constexpr float kAccel = 9.5f;
constexpr float kBrake = 17;
constexpr float kHalfWidth = 1.0f;
constexpr float kWheelRadius = 0.31f;
constexpr float kGearTop[7] = {0, 17, 27, 37, 47, 57, 70};
float headingOf(Vec3 f) { return std::atan2(f.x, -f.z); }
}  // namespace

void Vehicle::place(const Track& t, int index, float lateral) {
    const Track::Point& p = t.points[size_t(index) % t.points.size()];
    *this = Vehicle{};
    pos = p.pos + p.right * lateral;
    heading = travel = headingOf(p.fwd);
    where = t.locate(pos, -1);
    pos.y = where.surface.y;
}

void Vehicle::step(const Track& t, const Controls& c, float dt) {
    braking = c.brake > 0.1f && speed > 5;
    steer += clampf(c.steer - steer, -5.5f * dt, 5.5f * dt);

    // Longitudinal: force falls off towards the top speed.
    const float k = speed / kTopSpeed;
    speed += c.throttle * kAccel * std::max(0.f, 1 - k * k) * dt;
    speed -= (c.brake * kBrake + 0.6f + 1.2f * k * (1 - c.throttle)) * dt;

    // Lateral: the car's nose and its path are separate; grip pulls them together.
    float slip = wrapPi(heading - travel);
    const float turn = std::fabs(steer);
    if (!drifting && speed > 22 && turn > 0.55f && (c.brake > 0.3f || c.throttle < 0.1f)) drifting = true;
    if (drifting && (speed < 14 || (std::fabs(slip) < 0.06f && turn < 0.35f))) drifting = false;

    const float low = clampf(speed / 9, 0, 1);
    const float grip = lerp(1.15f, 0.62f, clampf(k, 0, 1));
    float yaw = steer * low * (drifting ? grip * 1.55f : grip);
    if (drifting) yaw -= slip * (turn < 0.2f ? 3.2f : 1.5f);  // self-centring keeps the slide catchable
    yawRate += (yaw - yawRate) * std::min(1.f, 9 * dt);
    heading = wrapPi(heading + yawRate * dt);
    slip = wrapPi(heading - travel);
    if (drifting) slip = clampf(slip, -0.75f, 0.75f);
    travel = wrapPi(heading - slip * std::exp(-(drifting ? 2.1f : 11.f) * dt));
    speed -= std::fabs(std::sin(slip)) * (drifting ? 4.f : 10.f) * dt;
    speed = std::max(0.f, speed);

    pos = pos + Vec3{std::sin(travel), 0, -std::cos(travel)} * (speed * dt);
    where = t.locate(pos, where.index);

    // Walls: hold the car inside the road and turn it along the barrier.
    scraping = false;
    const float limL = -(where.left - kHalfWidth), limR = where.rightW - kHalfWidth;
    const float lat = clampf(where.lateral, limL, limR);
    if (lat != where.lateral) {
        const float along = headingOf(where.fwd);
        float off = wrapPi(travel - along);
        const bool backwards = std::fabs(off) > kPi / 2;
        const float base = backwards ? wrapPi(along + kPi) : along;
        off = wrapPi(travel - base);
        const float outward = std::sin(wrapPi(travel - along)) * (where.lateral > lat ? 1.f : -1.f);
        pos = pos + where.right * (lat - where.lateral);
        if (outward > 0) {
            speed *= 1 - std::min(0.5f, outward * 0.6f);
            travel = wrapPi(base - off * 0.25f);
            heading = wrapPi(heading + wrapPi(travel - heading) * 0.5f);
            drifting = false;
        }
        speed -= 5 * dt;
        speed = std::max(0.f, speed);
        scraping = true;
        where = t.locate(pos, where.index);
    }
    pos.y = where.surface.y;

    roll += speed * dt / kWheelRadius;
    if (roll > 2 * kPi) roll -= 2 * kPi;
    while (gear < 6 && speed > kGearTop[gear]) ++gear;
    while (gear > 1 && speed < kGearTop[gear - 1] * 0.86f) --gear;
    rpm += (lerp(1000, 8200, clampf(speed / kGearTop[gear], 0, 1)) - rpm) * std::min(1.f, 12 * dt);
}

}  // namespace rrv
