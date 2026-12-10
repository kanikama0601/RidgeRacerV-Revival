// The original's replay cameras: for every course the disc holds lists of them, each
// watching one stretch of road.
#pragma once
#include <cstdint>
#include <vector>

#include "data/road.h"
#include "game/vehicle.h"

namespace rrv {

class Disc;

// Disc axes, metres.
struct View { Vec3 eye, at; float zoom = 530, roll = 0; };  // zoom: distance of the projection, 530 while driving

class ReplayCameras {
public:
    bool load(Disc& disc, int course, int time = -1, bool reverse = false);
    void reset() { for (Channel& c : channels_) c = {}; }
    bool hasIntro() const { return !intro_.empty(); }
    int introEndFrame() const { return intro_.empty() ? 0 : intro_.back().to; }
    void stepIntro();
    View introView(int frame, const Vehicle& v, const Road& road) const;
    // One frame. Channel 0 changes between two lists by lap; channel 1 follows closely.
    void step(const Vehicle& v, const Road& road, int lap);
    bool cut(int channel) const { return channels_[channel].fresh; }  // a new shot began this frame
    View view(int channel, const Vehicle& v, const Road& road) const;
    static constexpr int kChannels = 2;

private:
    struct Point { int kind = 0; Vec3 v; };
    struct Shot {
        int from = 0, to = 0;     // road points; the races run towards falling numbers
        bool moves = false;
        Point eye[2], at[2];
        float zoom[2] = {}, roll[2] = {};
        float start = 0, seconds = 0, easeIn = 0, easeOut = 0;
        bool zoomByDistance = false, shakes = false;
        float zoomScale = 0, zoomMin = 0, zoomMax = 0;
        int shake = 0;
    };
    struct Channel { const Shot* shot = nullptr; bool moving = false, fresh = false; int frames = 0; float part = 0; };
    const Shot* find(const std::vector<Shot>& list, int point) const;
    static Vec3 place(const Point& p, const Vehicle& v, const Road& road);
    View evalShot(const Shot& s, float part, const Vehicle& v, const Road& road, bool allowShake) const;

    std::vector<Shot> intro_;
    std::vector<Shot> lists_[3];  // channel 1's, and channel 0's two
    Channel channels_[kChannels];
    uint32_t seed_ = 1;
    float sway_[2] = {};
};

}  // namespace rrv
