#pragma once
#include <cstdint>
#include <memory>
#include <vector>

#include "data/ambience.h"
#include "data/car.h"
#include "data/course.h"
#include "data/opening.h"
#include "game/effects.h"
#include "render/renderer.h"

namespace rrv {

class Disc;
class Music;

// Plays the 39-cut real-time 3D Opening Demo (R5.ALL files 896 + 897 + BGM 0).
class OpeningSequence {
public:
    bool start(Disc& disc, Renderer& r, Music& music,
               std::shared_ptr<OpeningData> preloaded = nullptr);
    void stop(Renderer& r, Music& music);
    void step(bool skipPressed, Renderer& r);
    void draw(Renderer& r) const;

    bool finished() const { return finished_; }
    int frame() const { return totalFrame_; }
    int cut() const { return currentCut_; }

private:
    bool advanceScript(Renderer& r);
    void enterCut(int cutId, Renderer& r);
    void uploadIntertitlePages(int interIdx, Renderer& r);
    void drawScene3d(Renderer& r) const;
    void drawOverlayFx(Renderer& r) const;
    void drawIntertitle(Renderer& r) const;

    const Disc* disc_ = nullptr;
    std::shared_ptr<OpeningData> data_;
    Course course_;
    std::vector<uint16_t> allBlocks_;
    int activeChunk_ = -1;

    Car car1_, car2_;
    Ambience ambience_;
    Effects effects_;

    size_t scriptCursor_ = 0;
    int currentCut_ = 0;  // 1..39
    int cutFrame_ = 0;
    int cutDuration_ = 0;
    int totalFrame_ = 0;
    bool active_ = false;
    bool finished_ = false;

    OpeningData::Intertitle activeIntertitle_;
    int activeInterIdx_ = -1;

    // Per-cut runtime state
    bool showAi_ = false;
    bool showCar1_ = false;
    bool showCar2_ = false;
    int camIdx_ = -1;
    int blackFrames_ = 0;
    int aiAnimIdx_ = -1;
    Vec3 aiRootPos_{};
    int aiMorphTimeline_ = -1;
    int aiClothPart_ = -1;  // 0897 part 26..35
    uint16_t aiHidden_[44]{};
    int car1Anim_ = -1;
    int car2Anim_ = -1;
    Vec3 aiLightDirs_[3]{{0, -1, 0}, {1, 0, 0}, {0, 0, -1}};
    float aiLightInt_[3]{0.6f, 0.35f, 0.25f};
    float aiAmbient_ = 0.45f;

    std::vector<Mat4> aiSkins_;
    std::vector<Mat4> car1Skins_;
    std::vector<Mat4> car2Skins_;
    mutable std::vector<Renderer::DynVertex> aiMeshScratch_;
    mutable std::vector<Vec3> aiShadow_;
};

}  // namespace rrv
