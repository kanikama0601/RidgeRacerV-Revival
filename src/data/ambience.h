// What a course does to the look of things on it: the light falling on cars at every
// stretch of road, what their paint reflects there, and the haze.
#pragma once
#include <cstdint>
#include <vector>

#include "data/mesh.h"
#include "data/road.h"

namespace rrv {

class Disc;

// Three directions (pointing at the light) and their colours, in the renderer's axes.
struct CarLight { Vec3 to[3], colour[3], ambient{1, 1, 1}; };

// The surroundings a car mirrors: a dome of sky and a band of scenery that slides past.
struct Reflection {
    int scenery = 0;       // 0: nothing, 1: tunnel lamps, 2: buildings, 3: trees
    float strength = 0;    // fades where the scenery changes
    float scroll = 0;      // texels
    float across = 0;      // of the road, -1..1
    float heading = 0;     // of the road
    bool glowing = false;  // not dimmed by the light on the car
};

class Ambience {
public:
    bool load(Disc& disc, int course, int points, int time = -1);
    static int defaultTime(int course);
    static bool validTime(int course, int time);

    CarLight light(const Road& road, int point, const Road::Place& at) const;
    Reflection reflection(const Road& road, int point, const Road::Place& at, float metres) const;

    bool night = false;
    Vec3 fog;                  // colour
    float fogNear = 0, fogFar = 0;  // metres
    Page sky, scenery[3];

private:
    struct Set { Vec3 dir[3], colour[3], ambient; };
    Set mix(const Set& a, const Set& b, float t) const;
    Set sample(int point, float across) const;

    int course_ = 0, points_ = 0;
    std::vector<Set> sets_;
    std::vector<uint8_t> left_, right_;  // the light sets either side of each point
    std::vector<uint8_t> share_[5];      // of the right one, 0..15, in five lanes
};

}  // namespace rrv
