// PS2 Course Introduction 3D bundles (files 810..823) and mode/GP title logos (files 775..798).
#pragma once
#include <cstdint>
#include <vector>

#include "data/mesh.h"

namespace rrv {

class Disc;

struct IntroVertex {
    float x, y, z;
    uint8_t r, g, b, a;  // GS scale: a = 0x80 is 1.0
};
static_assert(sizeof(IntroVertex) == 16, "vertex layout is shared with the GPU");

struct CourseIntroData {
    struct VisRow {
        uint8_t fogNear = 0, fogScale = 0;
        uint8_t vis[14] = {};
    };
    struct SubMesh {
        uint32_t first = 0, count = 0;
    };

    std::vector<Vec3> spline;
    std::vector<IntroVertex> road;
    std::vector<IntroVertex> markers;
    std::vector<IntroVertex> buildings;
    SubMesh markerSubs[3];
    SubMesh buildingSubs[14];
    int visDiv = 60;
    std::vector<VisRow> vis;

    bool load(Disc& disc, int course, bool reverse = false);
};

bool loadIntroLogo(Disc& disc, int logoIdx, Page& out);

}  // namespace rrv
