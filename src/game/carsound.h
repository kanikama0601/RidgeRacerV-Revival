// What one hears of a car, as the original works it out each frame: engine, tyres, road,
// wind, walls. The pitches, loudnesses and limits are the original's.
#pragma once
#include <memory>
#include <vector>

#include "audio/mixer.h"
#include "game/vehicle.h"

namespace rrv {

class CarSound {
public:
    bool loadCourse(Disc& disc, int course);
    bool loadCar(Disc& disc, int car);
    // A car's engine apart, to be changed to while the sounds go on.
    struct Engine { std::shared_ptr<const Bank> bank; int level = 100, skid = 120; };
    static bool readEngine(Disc& disc, int car, Engine& to);
    void useEngine(Mixer& m, const Engine& e);
    void reset(Mixer& m);

    // Who listens. During a race that is the car itself, and only `inside` matters.
    struct Ear {
        bool replay = false, inside = false, cut = false;  // cut: the camera has just changed
        bool seesCar = true;
        Vec3 eye, look;                                    // disc axes
    };
    void step(Mixer& m, const Vehicle& v, const Road& road, int course, int model, const Ear& ear);

private:
    struct Heard { float distance = 0, fromBehind = 1; int pan = 64, doppler = 0; };  // doppler: 128ths of a semitone
    struct Layer;
    Heard hear(Vec3 at, Vec3 vel, Vec3 ahead, const Ear& ear) const;
    void keep(Mixer& m, Voice& v, int wave, int pitch, int volume, int pan);
    void engine(Mixer& m, const Vehicle& v, const Ear& ear, const Heard& h);
    void skid(Mixer& m, const Vehicle& v, const Heard& h);
    void roadNoise(Mixer& m, const Vehicle& v, int course, const Ear& ear, const Heard& h);
    void sideNoise(Mixer& m, const Vehicle& v, const Road& road);
    void joints(Mixer& m, const Vehicle& v, const Road& road, const Heard& h);
    void wind(Mixer& m, const Vehicle& v);
    void ambience(Mixer& m, const Vehicle& v, const Ear& ear);
    void wall(Mixer& m, const Vehicle& v, const Road& road, const Ear& ear);
    void backfire(Mixer& m, const Vehicle& v, int model, const Ear& ear, const Heard& h);
    uint32_t flagsAt(int point) const { return size_t(point) < flags_.size() ? flags_[size_t(point)] : 0; }
    int random();

    std::shared_ptr<const Bank> common_, engineBank_;
    std::vector<uint32_t> flags_;     // by road point: echoes, what stands beside the road, joints
    int level_ = 100, secondSkid_ = 120;

    int set_ = 0, counter_[2] = {};   // throttle closed, open; frames since each took over
    Voice layer_[2][16];
    int begun_[2][16] = {};

    Voice skid_[2], spinning_, road_, side_, joint_[2], wind_[2], around_[2], scrape_, scratch_;
    int roadWave_ = 0, lastJoint_ = -1, jointDelay_ = 0;
    int wallTimer_ = 0, wallSide_ = 0, scratchFrames_ = 0;
    float charge_ = 0;
    Vec3 eyeBefore_, eyeVel_;
    bool heardBefore_ = false;
    uint32_t seed_ = 1;
};

}  // namespace rrv
