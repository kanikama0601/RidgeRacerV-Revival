// A car's performance, as stored on the disc (files 216 to 242).
#pragma once
#include <cstdint>
#include <vector>

namespace rrv {

struct CarSpec {
    enum Drive { Rear = 1, Front = 2, Four = 3 };
    int drive = Rear;
    float throttleYaw = 0;          // how the throttle turns a sliding car
    float mass = 0, sag = 0, damperIn = 0, damperOut = 0;

    float torque[21] = {};          // per 500 rpm
    float ratio[8] = {}, finalDrive = 0;
    int gears = 0;
    float maxRpm = 0, idleRpm = 0, tachoScale = 0, inertia = 0, engineBraking = 0;
    float shiftUp[7] = {}, kickdown = 0, brake = 0;

    float steerSpeed = 0;           // m/s; below it the car turns more tightly
    float steerBase = 0, steerTime = 0, yawTime = 0, loadScale = 0, steerLoad = 0;

    float grip = 0, slipLimit = 0;  // slipLimit in degrees
    float scrub = 0;                // share of the weight that slows a slide undiminished
    float followRate = 0, followSpread = 0, slideSteer = 0;

    bool load(const std::vector<uint8_t>& file);
};

}  // namespace rrv
