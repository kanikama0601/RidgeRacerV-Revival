// The arithmetic the original's handling code is built on. Everything that uses it
// works in the disc's own axes: x right, y down, z ahead. See toView() below.
#pragma once
#include <cmath>

#include "math3.h"

namespace rrv {

constexpr float kTwoPi = 6.28318548f, kHalfPi = 1.57079637f;

// Disc axes to the renderer's: both y and z change sign (and back again).
inline Vec3 toView(Vec3 v) { return {v.x, -v.y, -v.z}; }

// The original looks angles up in a 16384-step table, which is visible in how a car
// settles, so the steps are kept.
inline float atanStep(float ratio) { return std::atan(std::fabs(std::trunc(16383 * ratio)) / 16384); }
inline float atan2Step(float y, float x) {
    if (x == 0) return y > 0 ? kHalfPi : y < 0 ? -kHalfPi : 0;
    if (y == 0) return x < 0 ? kPi : 0;
    float a;
    if (std::fabs(y) < std::fabs(x)) {
        a = atanStep(y / x);
        if (x < 0) a = kPi - a;
    } else {
        a = atanStep(x / y);
        a = x > 0 ? kHalfPi - a : kHalfPi + a;
    }
    return y < 0 ? -a : a;
}
inline float wrapOnce(float a) { return a > kPi ? a - kTwoPi : a < -kPi ? a + kTwoPi : a; }
inline float angleBetween(float a, float b) { return wrapOnce(a - b); }
// Motion is stored in whole thousandths.
inline float thousandths(float v) { return std::trunc(v * 1000) * 0.001f; }
inline Vec3 thousandths(Vec3 v) { return {thousandths(v.x), thousandths(v.y), thousandths(v.z)}; }

struct Mat3 {
    Vec3 x{1, 0, 0}, y{0, 1, 0}, z{0, 0, 1};  // columns
    Vec3 operator*(Vec3 v) const { return x * v.x + y * v.y + z * v.z; }
};
// Each applies its turn after `m`.
inline Mat3 turnX(const Mat3& m, float a) {
    const float s = std::sin(a), c = std::cos(a);
    auto f = [&](Vec3 v) { return Vec3{v.x, v.y * c - v.z * s, v.y * s + v.z * c}; };
    return {f(m.x), f(m.y), f(m.z)};
}
inline Mat3 turnY(const Mat3& m, float a) {
    const float s = std::sin(a), c = std::cos(a);
    auto f = [&](Vec3 v) { return Vec3{v.x * c + v.z * s, v.y, v.z * c - v.x * s}; };
    return {f(m.x), f(m.y), f(m.z)};
}
inline Mat3 turnZ(const Mat3& m, float a) {
    const float s = std::sin(a), c = std::cos(a);
    auto f = [&](Vec3 v) { return Vec3{v.x * c - v.y * s, v.x * s + v.y * c, v.z}; };
    return {f(m.x), f(m.y), f(m.z)};
}

// For rot = pitch, yaw, roll.
inline Mat3 bodyToWorld(Vec3 r) { return turnY(turnX(turnZ({}, -r.z), -r.x), -r.y); }
inline Mat3 worldToBody(Vec3 r) { return turnZ(turnX(turnY({}, r.y), r.x), r.z); }

// A surface's lean about x and z, from its normal, and the turns to and from it.
struct Lean {
    float x = 0, z = 0;
    Lean() = default;
    explicit Lean(Vec3 n) : x(-atan2Step(n.z, -n.y)), z(atan2Step(n.x, std::sqrt(n.y * n.y + n.z * n.z))) {}
    Mat3 level() const { return turnZ(turnX({}, -x), -z); }
    Mat3 lean() const { return turnX(turnZ({}, z), x); }
};

}  // namespace rrv
