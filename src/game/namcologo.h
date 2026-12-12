#pragma once
#include <cstdint>
#include <vector>

#include "math3.h"
#include "render/renderer.h"

namespace rrv {

class Disc;

// The Namco startup logo (R5.ALL file 1132): rotating 3D metallic letters with feedback glow,
// snapping into the crisp red logo and PRODUCED BY, then fading out over ~320 frames.
class NamcoLogo {
public:
    bool start(Disc& disc, Renderer& r);
    void stop(Renderer& r);
    void step();
    void draw(Renderer& r) const;

    bool finished() const { return phase_ >= 3; }
    // The 3D letters (phase 0) are drawn with the renderer's dynamic textures; after them the
    // opening may put its own there, and stop() leaves those alone.
    bool spinning() const { return active_ && phase_ == 0; }
    void handOverDynamic() { ownsDynamic_ = false; }
    int frame() const { return totalFrame_; }

private:
    struct RawVert { Vec3 p, n; float u, v; };
    struct Strip { std::vector<RawVert> v; };
    struct Letter {
        std::vector<Strip> strips;
        int delay = 0;       // initial frame counter (<0 before spinning starts)
        int spinFrames = 55; // spin duration
        int timer = 0;       // current animation frame within state
        int glowAlpha = 128; // 128 -> 0 blur decay
        uint32_t flags = 1;  // bit 0: wait, bit 1: spinning, bit 2: glow sprite, bit 3: crisp sprite
        float rx = -kPi * 0.5f;
    };
    struct SpriteRect { float x, y, u, v, w, h; };
    struct Dot { float x, y; uint8_t r, g, b; int bucket; };

    void loadLetters(const uint8_t* sub0, size_t size);
    void loadPixels(const uint8_t* part0, size_t size, Renderer& r);
    void loadTextures(Disc& disc, const uint8_t* part1, size_t size, Renderer& r);
    void stepPhase0();
    void drawLetters3d(Renderer& r) const;

    int phase_ = 0;       // 0 = 3D spin (140f), 1 = crisp hold (120f), 2 = fade out (60f), 3 = done
    int phaseFrame_ = 0;
    int totalFrame_ = 0;
    bool active_ = false;
    bool ownsDynamic_ = false;
    mutable bool haveFeedback_ = false;

    Letter letters_[5];
    SpriteRect sprites_[11]{};
    int16_t spritePos_[10][2]{};
    std::vector<Dot> dots_;

    int atlasW_ = 512, atlasH_ = 128;
    float globalFade_ = 1.f;
};

}  // namespace rrv
