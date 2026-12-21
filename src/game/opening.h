#pragma once
#include <cstdint>
#include <memory>
#include <vector>

#include "data/ambience.h"
#include "data/car.h"
#include "data/course.h"
#include "data/opening.h"
#include "game/effects.h"
#include "game/loader.h"
#include "render/renderer.h"

namespace rrv {

class Disc;
class Music;

// Plays the 39-cut real-time 3D Opening Demo (R5.ALL files 896 + 897 + BGM 0).
//
// It is made ready while something else is shown (the Namco logo): prepare() reads and
// decodes on the loading thread, upload() hands it to the GPU a piece a frame, begin()
// starts it. While it plays, each chunk of the city is decoded and sent ahead of its cut.
class OpeningSequence {
public:
    ~OpeningSequence();
    // On the loading thread: everything read from the disc and decoded. No GPU work, and
    // the main thread must not read the disc meanwhile.
    bool prepare(Disc& disc, std::shared_ptr<OpeningData> data);
    bool prepared() const { return prepared_; }
    // On the main thread, once prepared: one piece to the GPU a call; true once all are
    // there. Until `logoGone`, the pictures the Namco logo still draws with are left alone.
    bool upload(Renderer& r, bool logoGone);
    // Once uploaded: the first cut, and the music.
    bool begin(Renderer& r, Music& music);
    bool begun() const { return active_; }
    // All of the above at once.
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
    int firstChunk() const;
    void prefetchChunk(Renderer& r);
    static void dropPixels(Course& c);
    void uploadIntertitlePages(int interIdx, Renderer& r);
    void drawScene3d(Renderer& r) const;
    void drawOverlayFx(Renderer& r) const;
    void drawIntertitle(Renderer& r) const;

    const Disc* disc_ = nullptr;
    std::shared_ptr<OpeningData> data_;
    std::unique_ptr<Course> course_ = std::make_unique<Course>();
    std::vector<uint16_t> allBlocks_;
    int activeChunk_ = -1;

    // Made ready before begin(): what upload() has sent so far.
    bool prepared_ = false;
    int uploadStep_ = 0;
    bool uploaded_ = false;  // something of this is on the GPU
    Page flareAtlas_;

    // The next chunk of the city, decoded on a thread of its own and staged on the GPU.
    Loader prefetch_;
    std::unique_ptr<Course> next_;
    int nextChunk_ = -1;
    bool nextRead_ = false, nextStaged_ = false;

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
