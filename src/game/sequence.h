// Opening (NEW ENTRY introduction, R5.ALL 908) and Ending (GP victory staff roll, R5.ALL 900).
#pragma once
#include <cstdint>
#include <string>
#include <vector>

#include "data/disc.h"
#include "data/sequence.h"
#include "render/renderer.h"

namespace rrv {

struct SeqSlideEntry {
    int32_t startFrame = 0, inFrames = 0, holdFrames = 0, outFrames = 0;
    int part = 0;
    uint64_t tex0 = 0;
    int w = 0, h = 0;
    float x0 = 0, x1 = 0, y0 = 0, y1 = 0;
};

class SeqSlidePlayer {
public:
    void reset();
    void update(int frame, const std::vector<SeqSlideEntry>& timeline, const SequenceBundle& bundle, Renderer& r, bool& finished);
    void draw(Renderer& r, float masterAlpha, float zoom) const;

private:
    struct Slot {
        bool active = false;
        int inRem = 0, inTot = 0, holdRem = 0, outRem = 0, outTot = 0;
        int w = 0, h = 0;
        float x = 0, y = 0, dx = 0, dy = 0;
        float alpha = 0;
    };
    Slot slots_[3];
    size_t timelineAt_ = 0;
    int nextSlot_ = 0;
};

class IntroSequence {
public:
    bool start(Disc& disc, Renderer& r);
    void stop(Renderer& r);
    void step(Renderer& r);
    void draw(Renderer& r) const;
    bool finished() const { return finished_; }
    int frame() const { return frame_; }

private:
    struct P3Item {
        uint32_t uv0 = 0, uv1 = 0;
        uint16_t cx0 = 0, cy0 = 0, hw0 = 0, hh0 = 0;
        uint32_t uv0b = 0, uv1b = 0, xy0b = 0, xy1b = 0;
    };
    struct P4Item { uint32_t xy0 = 0, xy1 = 0; };
    struct P5Item { int32_t hw = 0, hh = 0, dw = 0, dh = 0, cx = 0, cy = 0, fx = 0, fy = 0; };
    struct DjLine { int start = 0, end = 0; std::string text; };
    struct JpSub { int start = 0, dur = 0; float y0 = 0, y1 = 0; };

    SequenceBundle bundle_;
    IntroAtlas atlas_{};
    SeqSlidePlayer slides_;
    std::vector<SeqSlideEntry> timeline_;
    std::vector<P3Item> p3_;
    std::vector<P4Item> p4Phase1_;
    std::vector<P5Item> p5_;
    std::vector<DjLine> djLines_;
    std::vector<JpSub> jpSubs_;
    std::string nowTuning_, okText_;
    int p4Pos1_[12] = {}, p4Pos2_[3] = {}, p4Pos3_[4] = {}, p4Pos4_[4] = {};
    int p4End_[4] = {}, p5Starts_[5] = {};
    float p6Coords_[4] = {};
    int frame_ = 0;
    bool finished_ = false;
};

class EndingSequence {
public:
    bool start(Disc& disc, Renderer& r);
    void stop(Renderer& r);
    void step(Renderer& r);
    void draw(Renderer& r) const;
    bool finished() const { return finished_; }
    int frame() const { return frame_; }

private:
    struct EnvKey { int start = 0, dur = 0, hold = 0, out = 0; };
    struct EnvAnim {
        bool active = false;
        int inRem = 0, inTot = 0, holdRem = 0, outRem = 0, outTot = 0;
        float val = 1.f;
    };
    struct ZoomKey { int start = 0, dur = 0, from = 100, to = 100; };
    struct Timed56 {
        int start = 0, dur = 0;
        float cx0 = 0, cy0 = 0, hw0 = 0, hh0 = 0;
        float cx1 = 0, cy1 = 0, hw1 = 0, hh1 = 0;
    };
    struct StaffLine {
        int font = 0, x = 0, y = 0;
        std::string text;
    };

    SequenceBundle bundle_;
    EndingAtlas atlas_{};
    SeqSlidePlayer slides_;
    std::vector<SeqSlideEntry> timeline_;
    std::vector<EnvKey> fadeKeys_;
    std::vector<ZoomKey> zoomKeys_;
    EnvAnim fadeEnv_;
    size_t fadeAt_ = 0, zoomAt_ = 0;
    bool zoomActive_ = false;
    int zoomRem_ = 0, zoomTot_ = 0, zoomFrom_ = 100, zoomTo_ = 100;
    float masterAlpha_ = 1.f, zoom_ = 1.f;

    float c1c0_w_ = 0, c1c0_h_ = 0;
    float c1e0_cx_ = 0, c1e0_cy_ = 0, c1e0_hw_ = 0, c1e0_hh_ = 0;
    struct P200Item { float x0 = 0, y0 = 0, vx = 0, vy = 0, w = 0, h = 0; } c200_[3];
    std::vector<Timed56> timed56_;
    int lineOffsets_[8] = {};
    std::vector<StaffLine> staff_;
    int frame_ = 0;
    bool finished_ = false;
};

}  // namespace rrv
