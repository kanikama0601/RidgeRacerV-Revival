#pragma once
#include <string>
#include <vector>

#include "data/car.h"
#include "data/course.h"
#include "data/disc.h"
#include "data/track.h"
#include "game/vehicle.h"
#include "render/renderer.h"

namespace rrv {

struct Input {
    Controls drive;
    // Pressed this frame:
    bool accept = false, start = false, camera = false, next = false, left = false, right = false, up = false, down = false;
};

class Game {
public:
    explicit Game(Renderer& r) : r_(r) {}
    bool open(const std::string& discPath);
    const std::string& error() const { return error_; }

    bool select(int course, int car, int variant = 0);  // loads and puts the car on the grid
    void update(const Input& in, float seconds);
    void draw();

    Camera camera() const;
    const Vehicle& vehicle() const { return v_; }
    const Track& track() const { return track_; }
    int lap() const { return lap_; }
    float lastLap() const { return last_; }
    bool racing() const { return state_ == Race; }
    bool showStats = false;
    static constexpr float kStep = 1.f / 60;

private:
    enum State { Menu, Countdown, Race, Finished, Paused };
    void step(const Controls& c);
    void resetRace();
    float slopeAhead() const;
    void visibleBlocks();
    void hud();

    Renderer& r_;
    Disc disc_;
    Course course_;
    Track track_;
    Car car_;
    Vehicle v_;
    std::string error_;
    State state_ = Menu, resume_ = Race;
    int courseId_ = -1, carId_ = -1, variant_ = 0, lap_ = 0, cam_ = 0;
    float acc_ = 0, time_ = 0, last_ = 0, best_ = 0, total_ = 0, countdown_ = 0, camHeading_ = 0, camY_ = 0, camSlope_ = 0, orbit_ = 0;
    float progress_ = 0, prevDist_ = 0, fps_ = 60;
    std::vector<uint16_t> blocks_;
    std::vector<uint8_t> mark_;
};

}  // namespace rrv
