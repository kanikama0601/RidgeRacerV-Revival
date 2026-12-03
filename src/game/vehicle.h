// Arcade handling: a first approximation of the series' grip and drift feel,
// not the original's equations.
#pragma once
#include "data/track.h"
#include "math3.h"

namespace rrv {

struct Controls {
    float steer = 0;  // -1 left .. 1 right
    float throttle = 0, brake = 0;
};

struct Vehicle {
    Vec3 pos;
    float heading = 0;    // clockwise from -z, radians
    float travel = 0;     // direction of motion, same convention
    float speed = 0;      // m/s, never negative
    float steer = 0;      // smoothed
    float roll = 0;       // wheel rotation
    float yawRate = 0;
    bool drifting = false;
    bool scraping = false;
    bool braking = false;
    int gear = 1;
    float rpm = 1000;
    Track::Where where{};

    void place(const Track& t, int index, float lateral);
    void step(const Track& t, const Controls& c, float dt);
};

}  // namespace rrv
