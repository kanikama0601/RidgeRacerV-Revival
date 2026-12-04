// The original's car: what its program does each 60th of a second for a player's
// car, with the car's data from the disc. Axes as on the disc: x right, y down, z ahead.
#pragma once
#include "data/road.h"
#include "game/carspec.h"
#include "game/ps2math.h"

namespace rrv {

// What the pad sends: the original reads the stick as -127..127 (right positive) and
// both pedals in eight steps.
struct Controls {
    int steer = 0, throttle = 0, brake = 0;
    int shift = 0;  // +1 up, -1 down; ignored by the automatic gearbox
};

struct Vehicle {
    static constexpr float kDt = 1.f / 60;

    struct Wheel {
        // Fixed
        Vec3 arm;       // from the centre of mass
        Vec3 top;       // upper end of the suspension, from the centre of mass
        float radius = 0, reach = 0, spring = 0, damperIn = 0, damperOut = 0;
        // Moving
        bool down = false;       // on the ground
        bool bottomed = false;   // and at the end of its suspension
        int surface = 0;
        Vec3 normal, force;
        float travel = 0, before = 0, rate = 0, jerk = 0, drop = 0, load = 0, push = 0, gap = 0, sink = 0;
        float spin = 0;          // rotation, radians
    };
    struct Engine {
        bool manual = false;
        int shifting = 0, shiftFrames = 0, gear = 0;
        float clutch = 0, grab = 0, throttle = 0, power = 0, rpm = 0, tacho = 0;
        float torque = 0, omega = 0, pull = 0, driveSide = 0, roadSide = 0, carSide = 0, lag = 0;
        float spinTime = 0, spinLeft = 0, brake = 0;
    };
    enum Phase { Grid = 1, Go = 2, Racing = 3 };

    CarSpec spec;
    Wheel wheel[4];              // front left, front right, rear left, rear right
    Vec3 corner[4];              // of the body, for walls
    Vec3 centre;                 // of mass, in the model
    float nose = 0, tail = 0;
    bool reversedRoll = false;   // model 17

    Vec3 pos, rot, posBefore;    // rot: pitch, yaw, roll
    Vec3 vel, velBefore, local;  // local: along the body
    Vec3 acc, spin, spinAcc;
    Vec3 push;                   // engine and brakes, along the ground
    Vec3 grip;                   // from the tyres
    Mat3 toWorld, toBody, toLevel, fromLevel;
    Vec3 down, gravity;
    Vec3 surface, out;              // the road's normal under the car; the way out of the ground
    float edge = 0;              // metres to the side of the road
    float yawStep = 0, pathStep = 0;  // per frame: the body's turn and its path's
    float heading = 0;           // of travel, from +x towards +z
    float steer = 0, steerMax = 0, steerRate = 0, frontAngle = 0;
    float slip = 0, speed = 0, longLoad = 0;
    bool sliding = false, drifting = false, noDrift = false, wallHit = false;
    bool frontDown = false, rearDown = false, driveDown = false;
    int wheelsDown = 0;
    int flight = 0, flightFrames = 0, jumpPoint = 0;  // see Vehicle::airborne
    int point = 0, pointBefore = 0;
    bool alongRoad = false;      // facing rising point numbers, by its motion
    Road::Place place{};
    int progressCm = 0;          // of the current stretch's start, from the start line
    float metres = 0;            // driven from the start line; negative before it
    uint32_t seed = 1;
    Engine engine;

    // With other cars about
    bool rival = false;          // driven by the original's own driver
    float aiSlip = 0;            // a rival's: how far its driver is turning, for its tyres
    float velHeading = 0;        // of the velocity on the ground, from +x towards +z
    float lineShare = 0;         // lateral, as a share of the room to that side
    int distCm = 0, lapCm = 0;   // from the start line: in all, and on this lap
    const Vehicle* draft[2] = {};  // the nearest two ahead, whose wake it may ride
    float draftScale = 0;        // how much a wake can take off the air's drag
    float slipstream = 0;
    bool bumped = false;         // touched another car this frame
    int slot = 0;                // among the cars, for the bits below
    uint32_t pushed = 0, stacked = 0;  // this frame's contacts; cars over or under it
    int impact = 0;              // how hard it was hit this frame, 0 to 255
    Vec3 rotBefore, velStart, localStart;  // before this frame's turn and forces

    // `info` is the model's 112-byte description, in geometry file 269 + 10 n.
    void setup(const CarSpec& s, const uint8_t* info, int model);
    void start(const Road& road, int slot);
    void step(const Road& road, const Controls& c, Phase phase);
    // The parts of step(), for a rival: its driver sets its turn between them.
    void inputs(const Controls& c, Phase phase);  // engine, gears, pedals
    void turnWheel(const Controls& c);
    void physics(const Road& road, Phase phase);
    float random();

    float kmh() const { return speed * 3.6f; }
    // Direction (as `heading`) to a point `steps` stretches on, `lateral` off the centre.
    float headingAhead(const Road& road, int steps, float lateral) const;
    Controls coast(const Road& road) const;
    // How far a wheel stands above its place in the model.
    float wheelLift(int i) const { return wheel[i].reach - spec.sag - wheel[i].travel; }

private:
    void startSpin(Phase phase);
    void runEngine(Phase phase);
    void shiftGears(const Controls& c, Phase phase);
    void pedals(const Controls& c);
    void steering(const Road& road, const Controls& c);
    void gripSteering();
    void driftSteering(const Road& road);
    float torqueAt(float rpm) const;

    void wheelLoads();
    void tyres();
    void forces();
    void airborne();
    void move(const Road& road, Phase phase);
    void suspension(const Road& road);
    void follow(const Road& road);
    void turnWheels();
    void walls(const Road& road);
    void settle(const Road& road);
    void jumps(const Road& road);
    void locate(const Road& road);
};

}  // namespace rrv
