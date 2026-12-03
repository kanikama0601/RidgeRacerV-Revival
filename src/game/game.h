#pragma once
#include <string>
#include <vector>

#include "audio/audio.h"
#include "data/ambience.h"
#include "data/car.h"
#include "data/course.h"
#include "data/disc.h"
#include "data/road.h"
#include "game/carsound.h"
#include "game/effects.h"
#include "game/hud.h"
#include "game/replay.h"
#include "game/vehicle.h"
#include "render/renderer.h"

namespace rrv {

struct Input {
    Controls drive;
    // Pressed this frame:
    bool accept = false, start = false, camera = false, next = false, gearbox = false, song = false, left = false, right = false, up = false, down = false;
};

class Game {
public:
    explicit Game(Renderer& r) : r_(r), display_(r) {}
    bool open(const std::string& discPath);
    const std::string& error() const { return error_; }

    bool select(int course, int car, int variant = 0);  // loads and puts the car on the grid
    void update(const Input& in, float seconds);
    void draw();

    Camera camera() const;
    const Vehicle& vehicle() const { return v_; }
    const Road& road() const { return road_; }
    int lap() const { return lap_; }
    float lastLap() const { return last_; }
    bool racing() const { return state_ == Race; }
    bool replaying() const { return replay_; }
    const Effects& effects() const { return effects_; }
    bool manual() const { return manual_; }
    // For the platform's two sound threads: one reads, one plays.
    Audio& audio() { return audio_; }
    bool showStats = false;
    static constexpr float kStep = Vehicle::kDt;

private:
    enum State { Menu, Countdown, Race, Finished, Paused };
    void step(const Controls& c);
    void resetRace();
    void startReplay();
    void startDrive();
    void toMenu();
    void playSong();
    void hear();
    Camera viewFrom(Vec3 eye, Vec3 at, Vec3 up, float zoom) const;
    void drawHeadlights(const Camera& c);
    void follow();
    void lamps();
    void visibleBlocks();
    void hud();
    void raceHud();
    void clockSectors();
    int recordClass() const { return carId_ < 18 ? carId_ % 3 : 2; }

    Renderer& r_;
    Hud display_;
    int records_[3][7] = {}, fastest_[3][7][3] = {};  // since the game was started
    bool recordsRead_ = false;
    int lapMs_[3] = {-1, -1, -1}, sectorMs_[3] = {}, sectorAt_ = 0, sectorFrom_ = 0;
    Hud::Sector sector_;
    int sectorFrame_ = -1, wrongFrame_ = -1, pauseFrame_ = 0, chosen_ = 0, chosenFor_ = 0, replayFrame_ = 0;
    Disc disc_;
    Audio audio_;
    CarSound sound_;
    int song_ = 0;        // 0: the course's own, then the disc's fourteen, then none
    float fade_ = 1;      // of everything, around the start and the finish
    int hearView_ = -1;
    Course course_;
    Road road_;
    Ambience ambience_;
    Car car_;
    std::vector<uint8_t> line_;  // the course's line bundle
    float lamps_[kLamps] = {}, popup_ = 0;
    int frame_ = 0;
    CarSpec spec_;
    Vehicle v_;
    std::string error_;
    State state_ = Menu, resume_ = Race;
    int courseId_ = -1, carId_ = -1, model_ = -1, variant_ = 0, lap_ = 0, cam_ = 0, shift_ = 0;
    bool manual_ = false, go_ = false;
    float acc_ = 0, time_ = 0, last_ = 0, best_ = 0, total_ = 0, countdown_ = 0, orbit_ = 0, fps_ = 60;
    Vec3 view_;       // the following camera's pitch and yaw, on the disc's axes
    float reach_ = 0; // how far it stays behind the car
    Effects effects_;
    ReplayCameras cameras_;
    // The drive is repeated from what the driver did: the car's calculations always come
    // out the same.
    std::vector<Controls> record_;
    size_t replayAt_ = 0;
    bool replay_ = false;
    int replayView_ = 0;                // 0, 1: the original's cameras, 2: behind the car
    float finished_ = 0, result_ = 0;   // seconds since the finish; the race's time
    std::vector<uint16_t> blocks_;
    std::vector<uint8_t> mark_;
};

}  // namespace rrv
