// The main menu's figure (R5.ALL file 808): a woman of 30 meshes on 61 bones, in the forms of
// the opening's (data/opening.h), with five motions that follow one another.
#pragma once
#include <cstdint>
#include <vector>

#include "data/mesh.h"
#include "data/opening.h"

namespace rrv {

class Disc;

struct Figure {
    static constexpr int kMotions = 5;
    static constexpr int kFadeFrames = 48;  // to come in and to go
    struct Point { float x, y, u, v; };     // on the original's 640 by 448 screen, and in `page`

    bool load(Disc& disc);
    bool ready() const { return !index.empty(); }
    int frames(int motion) const { return motions_[motion].nFrames; }
    // The corners of its triangles as motion `motion` has them on `frame`.
    void pose(int motion, int frame, std::vector<Point>& out) const;

    // How much of it shows, of 48 (F_236538): none on a motion's last frame.
    static int fade(int frame, int frames);
    // Its colour, 0xRRGGBB (F_2360e8).
    static uint32_t colour(int motion);

    Page page;                    // its skin and its hair, for how solid they are
    std::vector<uint16_t> index;  // three to a triangle, body first and hair over it

private:
    struct Bones { int16_t bone[4]; uint8_t weight[4]; };
    struct Corner { uint16_t at; float u, v; };
    std::vector<Vec3> points_;
    std::vector<Bones> bones_;  // the four that move each point
    std::vector<Corner> corners_;
    OpeningData::Skeleton skeleton_;
    OpeningData::Anim motions_[kMotions];
    Vec3 eye_{};
    float zoom_ = 0;
};

}  // namespace rrv
