// The original's driver for the cars the player races against. It does not drive the
// way the player does: it picks a place across the road, presses the pedals, and turns
// the car itself along the course, while its car's engine, gears, springs and walls are
// the player's. Axes and units as in Vehicle.
#pragma once
#include <cstdint>
#include <vector>

#include "data/road.h"
#include "game/vehicle.h"

namespace rrv {

// The cars nearest along the course, ahead and behind, as the original lists them
// each frame for every car.
struct Neighbours {
    static constexpr int kMost = 7;
    struct Near { const Vehicle* car = nullptr; bool player = false; int gapCm = 0; };
    Near ahead[kMost], behind[kMost];
};

struct Rival {
    // Which modes' rule for waiting for the player (F_205e90 acts in modes 1 and 5 alone).
    enum WaitRule { kNoWait, kDuelWait, kPacManWait };
    // From the disc's table of rivals: the car's performance, and the push it gets from
    // the start.
    struct Entry {
        CarSpec spec;
        float boostTime = 0, boostPower = 0;
        // Which car it is: the model, its livery's skin and paint, its rims, and the row of
        // colours among the livery's.
        int model = 0, livery = 0, rims = 0, colours = 0;
        // The table is the original's own: one more than the player's car data, with what
        // it adds to the weight and the torque.
        bool load(const uint8_t* p, size_t size);
        // Duel and Pac-Man only (F_219bb0): the metres ahead of the player at which it waits
        // for the player, and behind at which it stops waiting. From file 212 + the
        // difficulty, 8 bytes a row of the rivals' table.
        int wait = kNoWait, waitAhead = 0, waitBehind = 0;
    };

    Vehicle car;
    int model = 0, index = 0;
    int wait = kNoWait, waitAhead = 0, waitBehind = 0;
    // Set by the race before each step: the lap it is on (from 1 at the start line), the
    // lines passed on it (0 to 2), and the race's laps.
    int lap = 0, sections = 0, laps = 0;
    float boostTime = 0, boostPower = 0, boostFull = 0;

    // `grid`: from the front, 0 to 13.
    void setup(const Entry& e, const uint8_t* info, int model, int index, const Road& road, int grid, uint32_t seed);
    // `player`: the car it may keep behind it. `frame`: since the cars were put on the grid.
    void step(const Road& road, const Neighbours& near, const Vehicle& player, Vehicle::Phase phase, int frame);

    // What it chose, for the display and for checking against the original.
    struct Mind {
        uint32_t pad = 0;            // as the player's pad: steering, throttle << 8, brake << 11
        int lineMode = 0;            // 0: a share of the room beside the racing line; 1: of the road's
        float shareTo = 0, share = 0, latTo = 0, lat = 0;
        float left = 0, hold = 0, span = 0, rate = 0;
        bool decided = false, passing = false;
        float closing = 0;           // seconds until it would reach the player ahead
        float blocker[2] = {};
        int blockers = 0;
        float roomLow = 0, roomHigh = 0;
        float look = 0, curveLeft = 0, curveRight = 0, curve = 0, sharpest = 0;
        float aim = 0, demand = 0, turn = 0, course = 0;
        bool swerving = false;
        int swerveTo = 0;
        float swerveTime = 0, swerveFor = 0, swerveBy = 0, swerveNow = 0;
        int hurry = 0;               // frames: braking to let the player by (> 0) or not again (< 0)
        float rev = 0;               // on the grid: the revs it lets the engine reach
        // Duel and Pac-Man (F_205e90): 1, far enough ahead, it waits for the player at no
        // more than 50 km/h; 2, a duel's model 13 a little ahead, it eases off.
        int waiting = 0;
        int waitSide = 0;            // waiting: 0 to the left of the road, 1 to the right, by the bends
    } mind;

private:
    void lanes(const Road& road, const Neighbours& near, const Vehicle& player);
    void neighbours(const Road& road, const Neighbours& near);
    void closing(const Neighbours& near);
    bool gap(const Road& road, float& share) const;
    void blockPlayer(const Road& road, const Neighbours& near, const Vehicle& player);
    void waitFor(const Vehicle& player);
    void waitAside(const Road& road);
    void setMode(const Road& road, int mode);
    void moveAcross();
    void lookAhead(const Road& road);
    void pedals(const Road& road);
    void startSwerve(const Road& road);
    void swerve(const Road& road);
    void revOnGrid(int frame);
    void drive(Vehicle::Phase phase);
    void steer(const Road& road);
    float aimAt(const Road& road) const;
};

// Fills `out` with each car's neighbours; `player`: its index in `cars`, or -1.
void listNeighbours(const std::vector<const Vehicle*>& cars, int player, int lengthCm, std::vector<Neighbours>& out);

// After every car has moved: the cars that touch push each other apart, as the original
// does, in its order. `cars[i]->slot` must be i.
void touchCars(const std::vector<Vehicle*>& cars, const Road& road);

}  // namespace rrv
