#include "game/carspec.h"

#include "data/bytes.h"

namespace rrv {

bool CarSpec::load(const std::vector<uint8_t>& f) {
    if (f.size() < 268) return false;
    const uint8_t* p = f.data();
    auto at = [&](size_t o) { return f32(p + o); };
    drive = int(u32(p + 8));
    throttleYaw = at(0x0c);
    mass = at(0x10);
    sag = at(0x14);
    damperIn = at(0x18);
    damperOut = at(0x1c);
    const size_t e = 0x20, s = 0xd4;
    for (size_t i = 0; i < 21; ++i) torque[i] = at(e + 4 + i * 4);  // one entry more than the curve, as read
    for (size_t i = 0; i < 8; ++i) ratio[i] = at(e + 0x54 + i * 4);
    finalDrive = at(e + 0x74);
    gears = int(u32(p + e + 0x78));
    maxRpm = at(e + 0x7c);
    idleRpm = at(e + 0x80);
    tachoScale = at(e + 0x84);
    inertia = at(e + 0x88);
    engineBraking = at(e + 0x8c);
    for (size_t i = 0; i < 7; ++i) shiftUp[i] = at(e + 0x90 + i * 4);
    kickdown = at(e + 0xac);
    brake = at(e + 0xb0);
    steerSpeed = at(s + 4);
    if (u32(p + s + 0x1c) == 0) steerSpeed *= 0.277777791f;  // km/h on the disc
    steerBase = at(s + 8);
    steerTime = at(s + 0xc);
    yawTime = at(s + 0x10);
    loadScale = at(s + 0x14);
    steerLoad = at(s + 0x18);
    grip = at(0xf4);
    slipLimit = at(0xf8);
    scrub = at(0xfc);
    followRate = at(0x100);
    followSpread = at(0x104);
    slideSteer = at(0x108);
    return mass > 0 && gears > 0 && gears <= 7 && drive >= 1 && drive <= 3;
}

}  // namespace rrv
