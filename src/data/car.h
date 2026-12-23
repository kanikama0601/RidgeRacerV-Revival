#pragma once
#include <cstdint>
#include <vector>

#include "data/mesh.h"

namespace rrv {

class Disc;

struct CarVertex {
    float x, y, z;
    float u, v;
    uint8_t r, g, b, a;  // 0x80 is 1.0
    int16_t nx, ny, nz;
    int16_t mirror;      // share of the surroundings added, 32767 = 1; kGlows: not lit at all
    static constexpr int16_t kGlows = -32767;
};
static_assert(sizeof(CarVertex) == 32, "vertex layout is shared with the GPU");

// Lamps lie on top of the body and are added to it in the colour they shine with.
// kHeadLamp is lamp row 4 (type 14), kFullLamp row 0 (type 10): the same in a race, apart in
// the new car's presentation (F_228d38: dipped and full beam).
enum Lamp { kHeadLamp, kTailLamp, kBrakeLamp, kNightLamp, kFlashLamp, kBrakeDisc, kFullLamp, kLamps };

// Car space: origin on the rear axle, -z ahead. Textures are premultiplied by alpha.
struct Car {
    struct Range { uint32_t first = 0, count = 0; };
    // solid: the indices before the lamps'; opaque: the first of those, whose picture has no hole
    // and lets nothing through.
    // covers: those of the solid strips that let something through, such as a lamp's lens.
    struct Part { std::vector<CarVertex> vertices; std::vector<uint16_t> indices; Range lamps[kLamps], covers; uint32_t solid = 0, opaque = 0; };
    Part body, hub[4], wheel[4];
    Part inside;             // the driver and the seats, and the body's lamps
    Part glass;              // drawn twice: its frame first, the panes over everything
    // Pop-up lamps or a steering wheel, about its own pivot.
    struct Moving {
        enum Kind { None, Popup, Steering } kind = None;
        Vec3 pivot;
        float turn = 0, yaw = 0;  // radians: about x (when up), and then about y
        Part part, glass;
    } moving[2];
    std::vector<Vec3> shadow;  // a prism over the car's outline, as triangles; y: 0 the top, 1 the foot
    Vec3 wheelPos[4];        // front left, front right, rear left, rear right
    std::vector<uint8_t> info;  // the model's measurements, for Vehicle::setup
    Page bodyTex, detailTex, wheelTex, frameTex, paneTex;  // detail: hubs, lamps, inside

    static constexpr int kModels = 18;
    static constexpr int kVariants = 3;
    // variant: livery, paint and rims. `line` is a course's line bundle, which holds the paints.
    bool load(Disc& disc, int model, int variant, const std::vector<uint8_t>& line) { return load(disc, model, variant, variant, variant, line); }
    // As the original picks a rival's: the livery's skin and paint files, the rims' file,
    // and the row of colours among the livery's.
    // `own`: instead of that row, the four colours of the player's own car (12 bytes); `number`:
    // on its doors.
    bool load(Disc& disc, int model, int livery, int rims, int colours, const std::vector<uint8_t>& line, const uint8_t* own = nullptr, int number = 99);

    // A painted page whose colours may be changed again and again (DESIGN's, F_22bec0): each
    // texel's own colour, and how much of each of the car's four it takes besides.
    struct Repaint {
        Page base;
        std::vector<uint32_t> at, share;  // the texels that take any, and their four shares, a byte each
        void paint(const uint8_t* colours, Page& out) const;  // 12 bytes, as `own`
    };
    // The car in black, and what repaints its body and its glass's frame.
    bool loadRepaints(Disc& disc, int model, int livery, int rims, int number, Repaint& body, Repaint& frame);

    static constexpr int kEngines = 24;
    // The showroom's 3D engine model (files 542..565), as one textured Car::Part.
    static bool loadEngine(Disc& disc, int engine, Part& part, Page& tex);
    // GARAGE's trophies and medals, made as the engines are: the model in file `file`, what it
    // wears in the next.
    static bool loadAward(Disc& disc, int file, Part& part, Page& tex);
};

}  // namespace rrv
