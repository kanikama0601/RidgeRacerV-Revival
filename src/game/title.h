#pragma once
#include <cstdint>
#include <memory>

#include "audio/bank.h"
#include "audio/mixer.h"
#include "render/renderer.h"

namespace rrv {

class Disc;

// The title screen: SELECT GAME's state 1 of F_24efc0, drawn by F_24a240.
// Two glows of blurred dots (blue, then red, F_2498c8) are multiplied by a scrolling grid seen in
// perspective (F_249c48 draws the grid, F_249f28 the floor), under RIDGE RACER V, namco, the
// copyright and a blinking PRESS START BUTTON (F_2496e0) and two black bands (F_24a058).
// START fades out to the main menu; 900 frames without it fade out to the opening.
class TitleScreen {
public:
    bool start(Disc& disc, Renderer& r);
    void stop(Renderer& r, Mixer& mixer);
    void step(bool startPressed, Mixer& mixer);  // one frame of F_24efc0's state 1
    void draw(Renderer& r) const;

    bool accepted() const { return state_ == kDone && !timedOut_; }  // START: on to the main menu
    bool timedOut() const { return state_ == kDone && timedOut_; }   // nothing pressed: the opening again
    bool startedLeaving() const { return state_ == kLeaving; }  // START was pressed this frame
    int frame() const { return counter_; }

private:
    struct Sprite { float x0, y0, x1, y1, u0, v0, u1, v1; int start; };

    void drawGlow(Renderer& r, bool red, int s2, int s0) const;
    void drawFloor(Renderer& r, int s0) const;

    enum State { kShowing, kLeaving, kTimeOut, kDone };
    Sprite sprites_[4]{};
    Page grid_;  // the 64x64 grid of F_249c48's second pass, made again each frame
    mutable bool gridReady_ = false;
    std::shared_ptr<Bank> vabBank_;
    Voice chime_{};

    int counter_ = 0;  // [0x1e2f05c]
    int fade_ = 0;     // [0x332684] of F_25a210
    State state_ = kShowing;
    bool timedOut_ = false;
    bool active_ = false;
};

}  // namespace rrv
