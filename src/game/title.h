#pragma once
#include <cstdint>
#include <memory>

#include "audio/bank.h"
#include "audio/mixer.h"
#include "render/renderer.h"

namespace rrv {

class Disc;

// The Ridge Racer V Title Screen: animated blue-to-red perspective dot grid,
// RIDGE RACER V / namco / copyright / blinking PRESS START BUTTON, VAB 909 chime,
// 900-frame idle timeout looping back to Opening, or START -> main menu.
class TitleScreen {
public:
    bool start(Disc& disc, Renderer& r);
    void stop(Renderer& r, Mixer& mixer);
    void step(bool acceptOrStartPressed, Mixer& mixer);
    void draw(Renderer& r) const;

    bool accepted() const { return accepted_; }
    bool timedOut() const { return timedOut_; }
    int frame() const { return frame_; }

private:
    struct SpriteRect {
        float x = 0, y = 0, w = 0, h = 0;
        float u = 0, v = 0;
        int startFrame = 180;
    };

    void drawDotGrid(Renderer& r, int s3) const;

    SpriteRect sprites_[4]{};
    int atlasW_ = 512, atlasH_ = 128;
    std::shared_ptr<Bank> vabBank_;
    Voice chime_{};

    int frame_ = 0;
    bool active_ = false;
    bool accepted_ = false;
    bool timedOut_ = false;
    bool playedChime_ = false;
};

}  // namespace rrv
