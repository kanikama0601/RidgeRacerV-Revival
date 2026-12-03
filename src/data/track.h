#pragma once
#include <vector>

#include "math3.h"

namespace rrv {

// The course's driving line: one point about every 2.5 m.
struct Track {
    struct Point {
        Vec3 pos;        // centre of the road
        Vec3 fwd, right; // unit, horizontal
        float left, rightW;  // metres from centre to the edges
        float dist;      // metres from the start
        float slope;     // rise over run, smoothed over a few points
    };
    std::vector<Point> points;
    float length = 0;

    bool load(const std::vector<unsigned char>& file);

    struct Where { int index; float t; float lateral; float dist; Vec3 surface; Vec3 fwd, right, up; float left, rightW; };
    // `hint` is the previous index (or -1 to search everything).
    Where locate(Vec3 p, int hint) const;
};

}  // namespace rrv
