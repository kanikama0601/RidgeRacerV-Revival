// The showroom's 3D backdrop behind SELECT YOUR CAR: environment reflection maps for the
// car, the engine and GARAGE's trophies and medals (files 744, 745, 748), the floor spotlight (file 756), the
// presentation's shade (file 747), and the curved glowing
// arches and their floor reflections (file 763 parts 0 and 1, coloured from file 510).
#pragma once
#include <cstdint>
#include <vector>

#include "data/mesh.h"

namespace rrv {

class Disc;

struct ArchVertex {
    float x, y, z;
    uint8_t r, g, b, a;  // GS scale: a = 0x80 is 1.0
};
static_assert(sizeof(ArchVertex) == 16, "vertex layout is shared with the GPU");

struct ShowroomArt {
    Page carEnv, engineEnv, awardEnv;
    Page spotlight;
    Page shade;  // the presentation's light: dark but for a band (file 747)
    std::vector<ArchVertex> arches;  // triangle list in metres (disc / 16, negated Y and Z)

    bool load(Disc& disc);
    // A map that things mirror, on its own.
    static bool loadMirror(Disc& disc, int file, Page& out);
};

}  // namespace rrv
