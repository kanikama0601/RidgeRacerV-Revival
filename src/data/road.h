// The surface the cars drive on, as the original's physics sees it: about every
// 2.5 m a cross-section of six points, walls included. Disc axes (y down), metres.
#pragma once
#include <cstdint>
#include <vector>

#include "math3.h"

namespace rrv {

struct Road {
    struct Point {
        Vec3 pos;
        Vec3 edge[6];        // the cross-section, relative to pos
        uint16_t flags[6];   // 0x8000: a wall stands here; low four bits: surface
        int lengthCm;        // to the next point
        float heading, axis; // of the road, from +x towards +z
        float length, spread;  // metres to the next point, and more per metre off centre
        float half[2], run[2];  // half widths: negative side, positive side
        uint32_t zone;
    };
    enum Zone : uint32_t { kJump = 1u << 12, kJumpReverse = 1u << 13, kTunnel = 1u << 30 };  // for the races' direction, and against it
    struct Start { float x, z, heading; };
    // The line the rivals keep to, one per point: where on the road to aim and how much
    // room either side of it.
    struct Line {
        Vec3 offset;          // from the point, metres
        float heading;        // of the line
        float length, spread; // to the next one, and more per metre off it
        float ideal;          // lateral position the rivals prefer
        float room[2];        // either side of it
    };

    std::vector<Point> points;
    int lengthCm = 0;
    int startLine = 0;
    int section[2] = {};     // the two places that divide a lap in three
    int sectorCm[2] = {};    // how far they are from the start line, the way it is raced
    bool reverse = false;    // raced towards rising point numbers, as one Grand Prix is
    int onward() const { return reverse ? 1 : -1; }  // from a point to the next one raced over
    bool roughKerbs = true;  // surface 3 shakes the car on all courses but the oval
    std::vector<Start> grid;
    std::vector<int> gridPoint;
    std::vector<Line> line;  // empty: this course has none

    // `file` is the course's line bundle: `backwards` takes its second grid and racing line.
    bool load(const std::vector<uint8_t>& file, int course, bool backwards = false);

    int wrap(int i) const { const int n = int(points.size()); return (i % n + n) % n; }
    int nearest(Vec3 p) const;
    int find(Vec3 p, int from) const;  // the stretch that holds p

    struct Place { float along, lateral, part, across; };  // part: 0..1 of the stretch; across: -1..1 to the edges
    Place place(Vec3 p, int i) const;

    struct Ground { float distance; Vec3 normal; int surface; };
    // Distance from p to the road along `down`. `smooth` bends the middle strip.
    Ground ground(Vec3 p, Vec3 down, int i, bool smooth = true) const;

    struct Wall { bool hit; float depth; Vec3 normal; };
    Wall wall(Vec3 p, int from, bool positiveSide) const;
};

}  // namespace rrv
