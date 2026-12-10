// PS2 Course Introduction 3D bundles (files 810..823) and mode/GP title logos (files 775..798).
#pragma once
#include <cstdint>
#include <vector>

#include "data/mesh.h"

namespace rrv {

class Disc;

// In the original's units and axes: 1/16 m, y down.
struct IntroVertex {
    float x, y, z;
    uint8_t r, g, b, a;  // GS scale: a = 0x80 is 1.0
};
static_assert(sizeof(IntroVertex) == 16, "vertex layout is shared with the GPU");

// Triangle strips, as the bundle keeps them.
struct IntroMesh {
    std::vector<IntroVertex> vertices;
    std::vector<uint32_t> strips;  // where each strip starts, then the end
};

struct CourseIntroData {
    struct VisRow {
        uint8_t fogNear = 0, fogScale = 0;
        uint8_t vis[14] = {};
    };

    std::vector<Vec3> spline;  // metres, the original's axes, the course's shift applied
    IntroMesh road;
    IntroMesh markers[3];
    IntroMesh buildings[14];
    int visDiv = 60;
    std::vector<VisRow> vis;
    // Colours 92 to 95 of file 510, as RGBA: the fills of the two pictures and the road's.
    uint8_t colours[4][4] = {};

    bool load(Disc& disc, int course, bool reverse = false);
    bool parse(const std::vector<uint8_t>& bundle);
    void setColours(const std::vector<uint8_t>& file510);
};

// A corner the original sends the GS: x, y in pixels from the middle of its screen (y in lines
// of a field), z what the road's depth test uses; colour as sent.
struct IntroPoint {
    float x, y, z;
    uint8_t r, g, b, a;
};
static_assert(sizeof(IntroPoint) == 16, "vertex layout is shared with the GPU");

// One frame of the flyover (F_27daf8), as triangles in the order the GS draws them.
struct IntroScene {
    std::vector<IntroPoint> buildings, road, markers;
};

// What the original keeps from frame to frame: the fog it eases towards each stretch's, and the
// camera, which it turns into a matrix only at the start of the next frame (F_220e58).
class CourseIntroView {
public:
    // The fog is kept from one flyover to the next, as the original does; the camera is not.
    void start() { haveCamera_ = false; }
    void frame(const CourseIntroData& d, int index, bool reverse, IntroScene& out);

private:
    struct Camera { float right[3], down[3], ahead[3], eye[3]; };
    int fogNear_ = 0, fogScale_ = 0;
    bool haveCamera_ = false;
    Camera camera_{};
};

bool loadIntroLogo(Disc& disc, int logoIdx, Page& out);

}  // namespace rrv
