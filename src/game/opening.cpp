#include "game/opening.h"

#include <algorithm>
#include <cmath>
#include <cstring>

#include "audio/music.h"
#include "data/bytes.h"
#include "data/disc.h"
#include "data/road.h"

namespace rrv {
namespace {

struct CutSpec {
    int camPart;       // 108..139, or -1 for intertitle
    int interIdx;      // 0..4 for intertitles, -1 otherwise
    int blackFrames;   // 0 or 2
    int aiAnim;        // 0..18, or -1
    Vec3 aiRoot;       // GL world position (x, y, z) in metres
    uint32_t visVa;    // 0x2f7360..0x2f75c8
    int morphTimeline; // 0..7, or -1
    int clothPart;     // 26..35, or -1
    uint32_t lightVa;  // 0x2f7620..0x2f7bf8
    int car1Anim;      // 0..13, or -1
    int car2Anim;      // 0..13, or -1
};

// Exact cut descriptors for 1-based cut IDs 1..39 from F_234348.
const CutSpec kCuts[39] = {
    // 1: Helicopter opening over city + FM 76.5MHz
    {108, -1, 0, -1, {}, 0, -1, -1, 0x2f7620, -1, -1},
    // 2: Building pan -> Ai in white dress on rooftop + sun flare
    {109, -1, 0, 1, {-357.374f, 9.4103f, 254.5184f}, 0x2f75c8, -1, 26, 0x2f7620, -1, -1},
    // 3: Ai face close-up + eye blink morph 0
    {110, -1, 0, 2, {-357.401f, 9.3926f, 298.9765f}, 0x2f73b8, 0, 27, 0x2f7678, -1, -1},
    // 4: Ai upper torso
    {111, -1, 0, 3, {-357.379f, 9.4027f, 287.9629f}, 0x2f7518, -1, -1, 0x2f76d0, -1, -1},
    // 5: Ai waist/dress back
    {112, -1, 0, 4, {-354.328f, 9.3999f, 291.893f}, 0x2f73b8, 1, 28, 0x2f7728, -1, -1},
    // 6: Intertitle 0 "A New Beginning"
    {-1, 0, 0, -1, {}, 0, -1, -1, 0, -1, -1},
    // 7: Red Fiera launches
    {113, -1, 2, -1, {}, 0, -1, -1, 0, 0, -1},
    // 8: Ai by roadside
    {114, -1, 0, 5, {-175.847f, -9.9934f, 774.0347f}, 0x2f73b8, 2, 28, 0x2f7780, -1, -1},
    // 9: Red & Blue cars battle
    {115, -1, 0, -1, {}, 0, -1, -1, 0, 1, 2},
    // 10: Intertitle 1 "JumP to the rhythm"
    {-1, 1, 0, -1, {}, 0, -1, -1, 0, -1, -1},
    // 11: Red Fiera sweeps by
    {116, -1, 0, -1, {}, 0, -1, -1, 0, 3, -1},
    // 12: Ai windblown hair
    {117, -1, 0, 6, {-403.548f, 2.0019f, 565.1898f}, 0x2f73b8, 3, 29, 0x2f77d8, -1, -1},
    // 13: Red Fiera drift
    {118, -1, 0, -1, {}, 0, -1, -1, 0, 4, -1},
    // 14: Ai turning head
    {119, -1, 0, 7, {-401.239f, 2.00192f, 567.2456f}, 0x2f7410, -1, -1, 0x2f7830, -1, -1},
    // 15: Intertitle 2 "Control your desire"
    {-1, 2, 0, -1, {}, 0, -1, -1, 0, -1, -1},
    // 16: Red & Blue duel
    {120, -1, 0, -1, {}, 0, -1, -1, 0, 5, 6},
    // 17: Ai highway overpass
    {121, -1, 2, 8, {218.0067f, -3.979f, 610.7202f}, 0x2f7518, -1, -1, 0x2f7888, -1, -1},
    // 18: Ai highway close-up + morph 4 + cloth 30
    {122, -1, 0, 9, {213.8355f, -3.999f, 608.7809f}, 0x2f73b8, 4, 30, 0x2f78e0, -1, -1},
    // 19: Ai hair wind + cloth 31
    {123, -1, 0, 10, {216.434f, -3.9909f, 610.3028f}, 0x2f7410, -1, 31, 0x2f7938, -1, -1},
    // 20: Unused slot
    {-1, -1, 0, -1, {}, 0, -1, -1, 0, -1, -1},
    // 21: City overpass scenery
    {124, -1, 2, -1, {}, 0, -1, -1, 0, -1, -1},
    // 22: Red Fiera tunnel/straight
    {125, -1, 2, -1, {}, 0, -1, -1, 0, 7, -1},
    // 23: Ai walking back shot
    {126, -1, 2, 11, {-154.155f, -9.9934f, 776.7267f}, 0x2f73b8, -1, -1, 0x2f7990, -1, -1},
    // 24: Unused slot
    {-1, -1, 0, -1, {}, 0, -1, -1, 0, -1, -1},
    // 25: Red Fiera passing camera
    {128, -1, 2, -1, {}, 0, -1, -1, 0, 8, -1},
    // 26: Red & Blue dual run
    {129, -1, 2, -1, {}, 0, -1, -1, 0, 9, 10},
    // 27: Unused slot
    {-1, -1, 0, -1, {}, 0, -1, -1, 0, -1, -1},
    // 28: Red & Blue dual high-speed
    {130, -1, 2, -1, {}, 0, -1, -1, 0, 11, 12},
    // 29: Ai plaza profile + cloth 32
    {131, -1, 0, 12, {-511.328f, 0.0071f, 500.522f}, 0x2f73b8, -1, 32, 0x2f79e8, -1, -1},
    // 30: Ai profile looking left
    {132, -1, 0, 13, {-486.718f, -0.0009f, 497.3051f}, 0x2f7410, -1, -1, 0x2f7a40, -1, -1},
    // 31: Ai hair + morph 5 + cloth 28
    {133, -1, 0, 14, {-488.096f, -0.0009f, 494.208f}, 0x2f7468, 5, 28, 0x2f7a98, -1, -1},
    // 32: Intertitle 3 "Push it to the limit"
    {-1, 3, 0, -1, {}, 0, -1, -1, 0, -1, -1},
    // 33: City highway low-angle
    {134, -1, 0, -1, {}, 0, -1, -1, 0, -1, -1},
    // 34: Ai boots/legs on road
    {135, -1, 0, 15, {-483.114f, -0.0236f, 500.0303f}, 0x2f7518, -1, -1, 0x2f7af0, -1, -1},
    // 35: Ai eyes closed -> smile + morph 6 + cloth 33
    {136, -1, 0, 16, {-479.025f, 0.0f, 497.7625f}, 0x2f7570, 6, 33, 0x2f7b48, -1, -1},
    // 36: Red Fiera finale pass
    {137, -1, 0, -1, {}, 0, -1, -1, 0, 13, -1},
    // 37: Ai finale close-up + morph 7 + cloth 34 + sparkles
    {138, -1, 0, 17, {-517.496f, -0.0009f, 504.906f}, 0x2f73b8, 7, 34, 0x2f7ba0, -1, -1},
    // 38: Ai standing in front of R5 tower + cloth 35
    {139, -1, 0, 18, {-536.808f, -0.0009f, 501.7552f}, 0x2f7410, -1, 35, 0x2f7bf8, -1, -1},
    // 39: Intertitle 4 "RIDGE RACER V" finale
    {-1, 4, 0, -1, {}, 0, -1, -1, 0, -1, -1},
};

struct ScreenMap {
    float xOff = 0, scaleX = 1, scaleY = 1;
    explicit ScreenMap(const Renderer& r) {
        scaleY = float(r.height()) / 448.f;
        scaleX = float(r.height()) * (4.f / 3.f) / 640.f;
        xOff = (float(r.width()) - 640.f * scaleX) * 0.5f;
    }
    float sx(float x) const { return xOff + x * scaleX; }
    float sy(float y) const { return y * scaleY; }
};

uint32_t gsCol(int r, int g, int b, int a) {
    auto cl = [](int v) { return uint8_t(v < 0 ? 0 : v > 255 ? 255 : v); };
    return (uint32_t(cl(r)) << 24) | (uint32_t(cl(g)) << 16) | (uint32_t(cl(b)) << 8) | uint32_t(cl(a));
}

void drawSpr(Renderer& r, const ScreenMap& m, Renderer::HudPage page, Renderer::HudBlend blend,
             float x, float y, float w, float h, float u0, float v0, float rw, float rh,
             int pw, int ph, uint32_t col) {
    const float sx0 = m.sx(x), sy0 = m.sy(y), sx1 = m.sx(x + w), sy1 = m.sy(y + h);
    const float fw = float(pw), fh = float(ph);
    const float in[4] = {(u0 + 0.5f) / fw, (v0 + 0.5f) / fh, (u0 + rw - 0.5f) / fw, (v0 + rh - 0.5f) / fh};
    const Renderer::HudCorner a{sx0, sy0, u0 / fw, v0 / fh, col, {in[0], in[1], in[2], in[3]}};
    const Renderer::HudCorner b{sx1, sy0, (u0 + rw) / fw, v0 / fh, col, {in[0], in[1], in[2], in[3]}};
    const Renderer::HudCorner c{sx0, sy1, u0 / fw, (v0 + rh) / fh, col, {in[0], in[1], in[2], in[3]}};
    const Renderer::HudCorner d{sx1, sy1, (u0 + rw) / fw, (v0 + rh) / fh, col, {in[0], in[1], in[2], in[3]}};
    const Renderer::HudCorner tri[6] = {a, b, c, c, b, d};
    r.hudTriangles(page, blend, tri, 6);
}

void drawLetterbox(Renderer& r, const ScreenMap& m) {
    const float fw = float(r.width()), fh = float(r.height());
    const float yTop = m.sy(46.f), yBot = m.sy(402.f);
    r.rect(0, 0, fw, yTop, 0x000000ffu);
    r.rect(0, yBot, fw, fh - yBot, 0x000000ffu);
}

Mat4 carPoseWorld(const Mat4& ps2) {
    // Convert PS2 bone 0 matrix (1/16m Y-down, +Z back) to Car GL space (metres Y-up, -Z ahead):
    // M_gl = S * M_ps2 * S, with S = diag(1, -1, -1), translation divided by 16.
    Mat4 g;
    g.m[0] = ps2.m[0];   g.m[1] = -ps2.m[1];  g.m[2] = -ps2.m[2];
    g.m[4] = -ps2.m[4];  g.m[5] = ps2.m[5];   g.m[6] = ps2.m[6];
    g.m[8] = -ps2.m[8];  g.m[9] = ps2.m[9];   g.m[10] = ps2.m[10];
    g.m[12] = ps2.m[12] / 16.f;
    g.m[13] = -ps2.m[13] / 16.f;
    g.m[14] = -ps2.m[14] / 16.f;
    return g;
}

CarLight neutralCarLight() {
    CarLight l;
    l.to[0] = norm({0.4f, 0.7f, 0.5f});
    l.to[1] = norm({-0.6f, 0.3f, -0.5f});
    l.to[2] = norm({0.2f, -0.3f, 0.8f});
    l.colour[0] = {0.75f, 0.72f, 0.70f};
    l.colour[1] = {0.35f, 0.40f, 0.48f};
    l.colour[2] = {0.25f, 0.25f, 0.25f};
    l.ambient = {0.42f, 0.42f, 0.45f};
    return l;
}

void readLightParams(Disc& disc, uint32_t va, Vec3 dirs[3], float ints[3], float& ambient) {
    const uint8_t* p = va ? disc.table(va) : nullptr;
    if (!p) {
        dirs[0] = norm({6, 9, 4});
        dirs[1] = norm({-2.3f, -6.03f, -2.8f});
        dirs[2] = norm({5.34f, 6.25f, 2.7f});
        ints[0] = 0.65f;
        ints[1] = 0.30f;
        ints[2] = 0.25f;
        ambient = 0.45f;
        return;
    }
    for (int i = 0; i < 3; ++i) {
        const Vec3 v{f32(p + size_t(i) * 12), f32(p + size_t(i) * 12 + 4), f32(p + size_t(i) * 12 + 8)};
        const float mag = std::sqrt(dot(v, v));
        dirs[i] = mag > 1e-5f ? v * (1.f / mag) : Vec3{0, -1, 0};
    }
    // Normalized weights from 2f7620 layout: keep facial shading soft and legible
    ints[0] = 0.60f;
    ints[1] = 0.25f;
    ints[2] = 0.20f;
    const float c = f32(p + 36);
    ambient = clampf(0.35f + (c > 0.f ? (c - 1.f) * 0.25f : 0.f), 0.35f, 0.65f);
}

void readVisibility(Disc& disc, uint32_t va, uint16_t hidden[44]) {
    std::memset(hidden, 0, 44 * sizeof(uint16_t));
    if (!va) return;
    if (const uint8_t* p = disc.table(va)) {
        for (int i = 0; i < 44; ++i) hidden[i] = u16(p + size_t(i) * 2);
    }
}

}  // namespace

bool OpeningSequence::start(Disc& disc, Renderer& r, Music& music,
                            std::shared_ptr<OpeningData> preloaded) {
    stop(r, music);
    data_ = preloaded ? std::move(preloaded) : std::make_shared<OpeningData>();
    if (!data_->loaded && !data_->load(disc)) return false;

    std::vector<uint8_t> line;
    if (disc.load(253, line)) {
        Road road;
        if (road.load(line, 0)) {
            ambience_.load(disc, 0, int(road.points.size()), Ambience::defaultTime(0));
        }
    }
    car1_.load(disc, 8, 0, line);
    car2_.load(disc, 15, 1, line);
    r.setCar(car1_, 0);
    r.setCar(car2_, 1);
    r.setAmbience(ambience_);
    r.setDynamicTextures(data_->dynPages);

    r.setHudPage(Renderer::kSeq0, data_->fmPage);
    r.setHudPage(Renderer::kSeqOverlay, data_->dotPage);

    // Pack the 5 flare 64x64 pages into one 512x64 HUD sheet on kSeq1.
    Page flareAtlas{512, 64, false, std::vector<uint32_t>(512 * 64, 0)};
    for (int f = 0; f < 5; ++f) {
        const Page& src = data_->flarePages[f];
        if (src.w != 64 || src.h != 64 || src.px.size() < 4096) continue;
        for (int y = 0; y < 64; ++y) {
            std::memcpy(&flareAtlas.px[size_t(y) * 512 + size_t(f) * 64], &src.px[size_t(y) * 64], 64 * 4);
        }
    }
    r.setHudPage(Renderer::kSeq1, flareAtlas);

    activeChunk_ = -1;
    scriptCursor_ = 0;
    currentCut_ = 0;
    cutFrame_ = 0;
    cutDuration_ = 0;
    totalFrame_ = 0;
    activeInterIdx_ = -1;
    finished_ = false;
    active_ = true;

    music.play(0, 1.f, false);

    if (!advanceScript(r)) {
        finished_ = true;
        return false;
    }
    // Load dynamic light/vis tables for cut 1 (plus future mid-cut updates via step())
    enterCut(currentCut_, r);
    readLightParams(disc, kCuts[currentCut_ - 1].lightVa, aiLightDirs_, aiLightInt_, aiAmbient_);
    readVisibility(disc, kCuts[currentCut_ - 1].visVa, aiHidden_);
    return true;
}

void OpeningSequence::stop(Renderer& r, Music& music) {
    if (!active_) return;
    r.clearCourse();
    r.clearCars(0);
    r.clearDynamicTextures();
    r.clearHudPage(Renderer::kSeq0);
    r.clearHudPage(Renderer::kSeq1);
    r.clearHudPage(Renderer::kSeq2);
    r.clearHudPage(Renderer::kSeqOverlay);
    course_ = Course{};
    allBlocks_.clear();
    activeChunk_ = -1;
    music.play(-1, 0.f);
    active_ = false;
}

bool OpeningSequence::advanceScript(Renderer& r) {
    if (!data_) return false;
    while (scriptCursor_ < data_->script.size()) {
        const auto op = data_->script[scriptCursor_++];
        if (op.op == 6) {
            finished_ = true;
            return false;
        }
        if (op.op == 2) {
            const int chunk = int(op.arg);
            if (chunk != activeChunk_ && data_->loadChunk(chunk, course_)) {
                activeChunk_ = chunk;
                allBlocks_.resize(course_.blocks.size());
                for (size_t i = 0; i < course_.blocks.size(); ++i) allBlocks_[i] = uint16_t(i);
                r.setCourse(course_);
            }
        } else if (op.op == 4) {
            currentCut_ = int(op.arg);
        } else if (op.op == 5) {
            return currentCut_ >= 1 && currentCut_ <= 39;
        }
    }
    finished_ = true;
    return false;
}

void OpeningSequence::enterCut(int cutId, Renderer& r) {
    if (cutId < 1 || cutId > 39 || !data_) {
        finished_ = true;
        return;
    }
    const CutSpec& cs = kCuts[cutId - 1];
    cutFrame_ = 0;
    camIdx_ = (cs.camPart >= 108) ? (cs.camPart - 108) : -1;
    blackFrames_ = cs.blackFrames;
    aiAnimIdx_ = cs.aiAnim;
    aiRootPos_ = cs.aiRoot;
    aiMorphTimeline_ = cs.morphTimeline;
    aiClothPart_ = cs.clothPart;
    car1Anim_ = cs.car1Anim;
    car2Anim_ = cs.car2Anim;
    showAi_ = (aiAnimIdx_ >= 0);
    showCar1_ = (car1Anim_ >= 0);
    showCar2_ = (car2Anim_ >= 0);

    if (cs.interIdx >= 0) {
        cutDuration_ = data_->interDurations[cs.interIdx];
        uploadIntertitlePages(cs.interIdx, r);
    } else if (camIdx_ >= 0 && camIdx_ < 32) {
        cutDuration_ = int(data_->cams[camIdx_].frames.size());
    } else {
        cutDuration_ = 1;
    }

    // Apply per-cut visibility and lighting tables from ELF (disc already loaded them into tables_)
    std::memset(aiHidden_, 0, sizeof(aiHidden_));
    if (cs.visVa == 0x2f75c8u) {
        for (auto& h : aiHidden_) h = 1;
    } else if (cs.visVa == 0x2f73b8u) {
        static constexpr int kHide[] = {6, 8, 13, 14, 18, 19, 20, 21, 22, 23, 24};
        for (int idx : kHide) aiHidden_[idx] = 1;
    } else if (cs.visVa == 0x2f7410u) {
        static constexpr int kHide[] = {0, 1, 2, 5, 9, 10, 11, 29, 30, 31, 32};
        for (int idx : kHide) aiHidden_[idx] = 1;
    } else if (cs.visVa == 0x2f7468u) {
        static constexpr int kHide[] = {6, 8, 13, 14, 20, 21, 22, 23, 24};
        for (int idx : kHide) aiHidden_[idx] = 1;
    } else if (cs.visVa == 0x2f7518u) {
        static constexpr int kHide[] = {0, 1, 2, 5, 9, 10, 11, 29, 30, 31, 32, 34, 35, 36, 37, 38, 39, 40, 41, 42, 43};
        for (int idx : kHide) aiHidden_[idx] = 1;
    } else if (cs.visVa == 0x2f7570u) {
        static constexpr int kHide[] = {4, 6, 7, 8, 12, 13, 14, 16, 18, 19, 20, 21, 22, 23, 24, 25, 26, 27};
        for (int idx : kHide) aiHidden_[idx] = 1;
    }

    if (showAi_) {
        data_->evalSkeleton(data_->aiSkel, data_->aiAnims[aiAnimIdx_], 0, {}, {}, aiSkins_);
    }
    if (showCar1_) {
        data_->evalSkeleton(data_->carSkel, data_->carAnims[car1Anim_], 0, {}, {}, car1Skins_);
    }
    if (showCar2_) {
        data_->evalSkeleton(data_->carSkel, data_->carAnims[car2Anim_], 0, {}, {}, car2Skins_);
    }
}

void OpeningSequence::uploadIntertitlePages(int interIdx, Renderer& r) {
    if (!data_ || interIdx == activeInterIdx_) return;
    if (!data_->unpackIntertitle(interIdx, activeIntertitle_)) return;
    activeInterIdx_ = interIdx;

    // Pack all sprites/pages for this intertitle cleanly onto one 1024x512 HUD atlas on kSeq2.
    Page atlas{1024, 512, false, std::vector<uint32_t>(1024 * 512, 0)};
    int xCur = 0, yCur = 0, rowH = 0;
    struct Remap { int ox, oy; };
    std::vector<Remap> pagePos(activeIntertitle_.pages.size(), {0, 0});
    for (size_t pi = 0; pi < activeIntertitle_.pages.size(); ++pi) {
        const Page& src = activeIntertitle_.pages[pi];
        if (src.w <= 0 || src.h <= 0) continue;
        if (xCur + src.w > atlas.w) {
            xCur = 0;
            yCur += rowH;
            rowH = 0;
        }
        if (yCur + src.h > atlas.h) break;
        pagePos[pi] = {xCur, yCur};
        for (int y = 0; y < src.h; ++y) {
            std::memcpy(&atlas.px[size_t(yCur + y) * atlas.w + size_t(xCur)],
                        &src.px[size_t(y) * src.w], size_t(src.w) * 4);
        }
        xCur += src.w;
        rowH = std::max(rowH, src.h);
    }
    for (auto& sp : activeIntertitle_.sprites) {
        if (sp.page >= 0 && size_t(sp.page) < pagePos.size()) {
            sp.u += float(pagePos[size_t(sp.page)].ox);
            sp.v += float(pagePos[size_t(sp.page)].oy);
        }
    }
    r.setHudPage(Renderer::kSeq2, atlas);
}

void OpeningSequence::step(bool skipPressed, Renderer& r) {
    if (!active_ || finished_ || !data_) return;
    if (skipPressed && totalFrame_ >= 15) {
        finished_ = true;
        return;
    }

    ++totalFrame_;
    ++cutFrame_;

    // Mid-cut visibility switches from F_235bf0
    if (currentCut_ == 2 && cutFrame_ == 55) {
        static constexpr int kHide[] = {0, 1, 2, 5, 9, 10, 11, 29, 30, 31, 32};
        std::memset(aiHidden_, 0, sizeof(aiHidden_));
        for (int idx : kHide) aiHidden_[idx] = 1;
    } else if (currentCut_ == 4 && cutFrame_ == 49) {
        std::memset(aiHidden_, 0, sizeof(aiHidden_));
        aiHidden_[13] = 1;
        aiHidden_[14] = 1;
    }

    if (cutFrame_ >= cutDuration_) {
        if (!advanceScript(r)) {
            finished_ = true;
            return;
        }
        enterCut(currentCut_, r);
        return;
    }

    if (showAi_) {
        data_->evalSkeleton(data_->aiSkel, data_->aiAnims[aiAnimIdx_], cutFrame_, {}, {}, aiSkins_);
    }
    if (showCar1_) {
        data_->evalSkeleton(data_->carSkel, data_->carAnims[car1Anim_], cutFrame_, {}, {}, car1Skins_);
    }
    if (showCar2_) {
        data_->evalSkeleton(data_->carSkel, data_->carAnims[car2Anim_], cutFrame_, {}, {}, car2Skins_);
    }
}

void OpeningSequence::drawScene3d(Renderer& r) const {
    if (camIdx_ < 0 || camIdx_ >= 32 || !data_) return;
    const auto& tr = data_->cams[camIdx_];
    if (tr.frames.empty()) return;
    const int fi = clampf(float(cutFrame_), 0.f, float(tr.frames.size() - 1));
    const auto& cf = tr.frames[size_t(fi)];

    const Vec3 eye{cf.eye.x / 16.f, -cf.eye.y / 16.f, -cf.eye.z / 16.f};
    const Vec3 at{cf.at.x / 16.f, -cf.at.y / 16.f, -cf.at.z / 16.f};
    const Vec3 rawUp{cf.up.x - cf.eye.x, -(cf.up.y - cf.eye.y), -(cf.up.z - cf.eye.z)};
    const float upLen = std::sqrt(dot(rawUp, rawUp));
    const Vec3 up = upLen > 1e-4f ? rawUp * (1.f / upLen) : Vec3{0, 1, 0};

    const float zoom = std::max(100.f, cf.zoom);
    const float fovY = 2.f * std::atan(112.f / (zoom * 0.46f));
    const float aspect = float(r.width()) / float(std::max(1, r.height()));
    r.beginView(lookAt(eye, at, up), perspective(fovY, aspect, 0.25f, 4000.f), eye,
                totalFrame_, true, {}, 0.f, 0.f);

    if (!allBlocks_.empty()) r.drawCourse(allBlocks_);

    const CarLight cl = neutralCarLight();
    if (showCar1_ && !car1Skins_.empty()) {
        CarPose p;
        p.world = carPoseWorld(car1Skins_[0]);
        p.light = cl;
        p.reflection = {2, 0.7f, float(totalFrame_) * 0.5f, 0.f, 0.f, false};
        r.drawCar(p, 0);
    }
    if (showCar2_ && !car2Skins_.empty()) {
        CarPose p;
        p.world = carPoseWorld(car2Skins_[0]);
        p.light = cl;
        p.reflection = {2, 0.7f, float(totalFrame_) * 0.5f, 0.f, 0.f, false};
        r.drawCar(p, 1);
    }

    if (showAi_ && !aiSkins_.empty()) {
        const OpeningData::FzPart* morphA = nullptr;
        const OpeningData::FzPart* morphB = nullptr;
        float morphT = 0.f;
        if (aiMorphTimeline_ >= 0 && aiMorphTimeline_ < 8) {
            const auto& mt = data_->morphTimelines[aiMorphTimeline_];
            int k = 1;
            while (k < 8 && mt.frames[k] >= 0 && cutFrame_ >= mt.frames[k]) ++k;
            const int pPrev = mt.parts[k - 1] - 4;
            if (pPrev >= 0 && size_t(pPrev) < data_->fzParts.size()) morphA = &data_->fzParts[size_t(pPrev)];
            if (k < 8 && mt.frames[k] > mt.frames[k - 1]) {
                const int pNext = mt.parts[k] - 4;
                if (pNext >= 0 && size_t(pNext) < data_->fzParts.size()) {
                    morphB = &data_->fzParts[size_t(pNext)];
                    morphT = float(cutFrame_ - mt.frames[k - 1]) / float(mt.frames[k] - mt.frames[k - 1]);
                }
            }
        }
        const OpeningData::FzPart* clothFz = nullptr;
        if (aiClothPart_ >= 4 && size_t(aiClothPart_ - 4) < data_->fzParts.size()) {
            clothFz = &data_->fzParts[size_t(aiClothPart_ - 4)];
        }

        const int nSub = int(data_->aiModel.submeshes.size());
        for (int s = 0; s < nSub; ++s) {
            if (s < 44 && aiHidden_[s] != 0) continue;
            data_->buildAiSubmesh(s, aiSkins_, aiRootPos_, morphA, morphB, morphT, clothFz, cutFrame_,
                                  aiLightDirs_, aiLightInt_, aiAmbient_, aiMeshScratch_);
            if (!aiMeshScratch_.empty()) {
                // Ai Fukami is drawn opaque with an alpha-tested cutout. The PS2 draws her with
                // TEST_1 = 0x547f7 (F_233b38): a transparent pass (ATST=LEQUAL, AREF=127) paired
                // with an opaque pass, so texels with alpha>=128 are solid, 1..127 are alpha-blended,
                // and only alpha==0 (the gaps in the hair sheets and the denim/boot cut-outs) is
                // discarded. We approximate that single-pass by keeping every non-zero texel solid
                // and discarding only alpha==0 -- a higher reference carves spikes out of the
                // low-alpha denim shorts and boots and drops them entirely.
                r.drawDynamicMesh(data_->aiModel.submeshes[size_t(s)].texPage,
                                  aiMeshScratch_.data(), int(aiMeshScratch_.size()),
                                  Renderer::kBlendAlpha, true, true, false, 1.f / 255.f);
            }
        }
    }
}

void OpeningSequence::drawOverlayFx(Renderer& r) const {
    const ScreenMap m(r);
    if (cutFrame_ < blackFrames_) {
        r.rect(0, 0, float(r.width()), float(r.height()), 0x000000ffu);
        drawLetterbox(r, m);
        return;
    }

    // Cut 1: "RIDGE CITY FM 76.5 MHz" radio banner (frames 120..480).
    // The PS2 builds this from a per-glyph sprite table (F_245ac8 / 0x302cd8) that flies the
    // pieces in with a centre-zoom, but the artwork in part 147 (uploaded to GS 0x1a80 as one
    // 512x56 PSMT8 page, CLUT 0x1b00) is already the finished "RIDGE CITY FM 76.5MHz" strip.
    // Drawing that strip 1:1 reproduces the resting frame pixel-for-pixel; the fade+centre-zoom
    // below mirrors F_245ac8's 0.8->1.0 scale ramp so the entrance reads like the original.
    if (currentCut_ == 1 && cutFrame_ >= 120 && cutFrame_ < 480) {
        const int t = cutFrame_ - 120;
        const int fade = t < 30 ? t * 255 / 30 : t > 330 ? std::max(0, (360 - t) * 255 / 30) : 255;
        const float zoom = 0.8f + 0.2f * clampf(float(t) / 60.f, 0.f, 1.f);  // F_245ac8 f13 ramp
        const float texU = 0.f, texV = 8.f, texW = 340.f, texH = 34.f;  // text region of the page
        const float cx = 320.f, cy = 221.f;                              // banner centre (640x448)
        const float sw = texW * zoom, sh = texH * zoom;
        drawSpr(r, m, Renderer::kSeq0, Renderer::kBlendAlpha, cx - sw * 0.5f, cy - sh * 0.5f, sw, sh,
                texU, texV, texW, texH, data_->fmPage.w, data_->fmPage.h,
                gsCol(255, 255, 255, fade));
    }

    // Cut 2: sun lens flare (F_23c0c0)
    if (currentCut_ == 2 && camIdx_ >= 0 && !data_->cams[camIdx_].frames.empty()) {
        const auto& tr = data_->cams[camIdx_];
        const auto& cf = tr.frames[size_t(std::min(cutFrame_, int(tr.frames.size() - 1)))];
        const Vec3 eye{cf.eye.x / 16.f, -cf.eye.y / 16.f, -cf.eye.z / 16.f};
        const Vec3 at{cf.at.x / 16.f, -cf.at.y / 16.f, -cf.at.z / 16.f};
        const Vec3 fwd = norm(at - eye);
        const Vec3 sunGl{data_->sunPos.x / 16.f, -data_->sunPos.y / 16.f, -data_->sunPos.z / 16.f};
        const Vec3 toSun = sunGl - eye;
        const float z = dot(toSun, fwd);
        if (z > 1.f) {
            const Vec3 right = norm(cross(fwd, {0, 1, 0}));
            const Vec3 upv = cross(right, fwd);
            const float fScale = std::max(100.f, cf.zoom) * 0.46f / 112.f;
            const float sx = 320.f + (dot(toSun, right) / z) * fScale * 224.f;
            const float sy = 224.f - (dot(toSun, upv) / z) * fScale * 224.f;
            const float dx = 320.f - sx, dy = 224.f - sy;
            const float dist = std::sqrt(dx * dx + dy * dy);
            const int masterA = clampf(1.f - dist / 460.f, 0.f, 1.f) * 140.f;
            if (masterA > 2) {
                for (int i = 0; i < 13; ++i) {
                    const auto& fe = data_->flareEntries[i];
                    const float px = 320.f + (sx - 320.f) * fe.ratio;
                    const float py = 224.f + (sy - 224.f) * fe.ratio;
                    const float sz = fe.size * 3.5f;
                    drawSpr(r, m, Renderer::kSeq1, Renderer::kBlendAdd,
                            px - sz * 0.5f, py - sz * 0.5f, sz, sz,
                            float(fe.page * 64), 0.f, 64.f, 64.f, 512, 64,
                            gsCol(255, 235, 200, masterA));
                }
            }
        }
    }

    // Cut 37: ending sparkle dots + initial white bloom
    if (currentCut_ == 37) {
        if (cutFrame_ < 28) {
            const int a = (28 - cutFrame_) * 180 / 28;
            r.rect(0, 0, float(r.width()), float(r.height()), (0xffffff00u) | uint32_t(a));
        }
        const int nSparkles = 22;
        for (int i = 0; i < nSparkles; ++i) {
            const float phase = float((cutFrame_ + i * 7) % 80) / 80.f;
            const float x = std::fmod(float(i * 173 + cutFrame_ * (1.2f + (i % 3) * 0.4f)), 640.f);
            const float y = 60.f + std::fmod(float(i * 97 + cutFrame_ * 0.9f), 320.f);
            const float sz = 10.f + 18.f * std::sin(phase * kPi);
            const int a = int(std::sin(phase * kPi) * 180.f);
            drawSpr(r, m, Renderer::kSeqOverlay, Renderer::kBlendAdd, x, y, sz, sz,
                    0, 0, 16, 16, 16, 16, gsCol(140, 200, 255, a));
        }
    }

    drawLetterbox(r, m);
}

void OpeningSequence::drawIntertitle(Renderer& r) const {
    const ScreenMap m(r);
    const int idx = kCuts[currentCut_ - 1].interIdx;
    if (idx < 0 || idx >= 5 || activeInterIdx_ != idx) return;

    // Intertitle 4 ("RIDGE RACER V") plays orange horizontal flare -> crisp silver logo on black.
    if (idx == 4) {
        const float f = float(cutFrame_);
        if (f < 55.f) {
            const float glowA = clampf(std::sin((f / 55.f) * kPi), 0.f, 1.f);
            const float barH = 120.f - f * 1.4f;
            r.rect(0, m.sy(224.f - barH * 0.5f), float(r.width()), m.sy(barH),
                   gsCol(255, 110, 15, int(glowA * 180.f)));
        }
        const int alpha = cutFrame_ < 20 ? cutFrame_ * 255 / 20
                          : cutFrame_ > 200 ? std::max(0, (240 - cutFrame_) * 255 / 40) : 255;
        for (int wi = activeIntertitle_.wordFirst;
             wi < activeIntertitle_.wordFirst + activeIntertitle_.wordCount; ++wi) {
            const auto& sp = activeIntertitle_.sprites[size_t(wi)];
            if (sp.w < 100.f) continue;
            const float x = 320.f - sp.w * 0.5f;
            const float y = 224.f - sp.h * 0.5f;
            drawSpr(r, m, Renderer::kSeq2, Renderer::kBlendAlpha, x, y, sp.w, sp.h,
                    sp.u, sp.v, sp.w, sp.h, 1024, 512, gsCol(255, 255, 255, alpha));
        }
        return;
    }

    // Intertitles 0..3: animated blue dot grid backdrop + per-glyph reveal + main crisp text
    const int dIdx = activeIntertitle_.dotIdx;
    if (dIdx >= 0 && size_t(dIdx) < activeIntertitle_.sprites.size()) {
        const auto& dp = activeIntertitle_.sprites[size_t(dIdx)];
        const float bgA = clampf(std::sin(clampf(float(cutFrame_) / float(cutDuration_), 0.f, 1.f) * kPi) * 1.3f, 0.f, 1.f);
        const float scrollX = std::fmod(float(cutFrame_) * 1.4f, 32.f);
        const float scrollY = std::fmod(float(cutFrame_) * 0.8f, 32.f);
        for (int gy = -1; gy <= 14; ++gy) {
            for (int gx = -1; gx <= 20; ++gx) {
                const float x = float(gx) * 32.f - scrollX;
                const float y = float(gy) * 32.f - scrollY;
                const float band = 0.25f + 0.75f * clampf(y / 448.f, 0.f, 1.f);
                const uint32_t col = gsCol(25, 110, 255, int(band * bgA * 220.f));
                drawSpr(r, m, Renderer::kSeq2, Renderer::kBlendAdd, x, y, 32.f, 32.f,
                        dp.u, dp.v, 32.f, 32.f, 1024, 512, col);
            }
        }
    }

    const int endFade = cutFrame_ > cutDuration_ - 16
                            ? std::max(0, (cutDuration_ - cutFrame_) * 255 / 16)
                            : 255;
    // Main crisp composite title sprites (centered)
    const int wEnd = activeIntertitle_.wordFirst + activeIntertitle_.wordCount;
    for (int wi = activeIntertitle_.wordFirst; wi < wEnd; ++wi) {
        const auto& sp = activeIntertitle_.sprites[size_t(wi)];
        const int fadeIn = clampf((float(cutFrame_) - 10.f) / 14.f, 0.f, 1.f) * float(endFade);
        const float x = 320.f - sp.w * 0.5f;
        const float y = 224.f - sp.h * 0.5f;
        drawSpr(r, m, Renderer::kSeq2, Renderer::kBlendAlpha, x, y, sp.w, sp.h,
                sp.u, sp.v, sp.w, sp.h, 1024, 512, gsCol(255, 255, 255, fadeIn));
    }
    // Animated flying letters during entry
    if (cutFrame_ < 34) {
        for (int li = 0; li < dIdx; ++li) {
            const auto& sp = activeIntertitle_.sprites[size_t(li)];
            if (cutFrame_ < sp.delay) continue;
            const float lt = clampf(float(cutFrame_ - sp.delay) / 16.f, 0.f, 1.f);
            const float a = std::sin(lt * kPi);
            const float scale = 2.0f - lt;
            const float dw = sp.w * scale, dh = sp.h * scale;
            const float cx = sp.scrX;
            const float cy = sp.scrY;
            drawSpr(r, m, Renderer::kSeq2, Renderer::kBlendAdd,
                    cx - dw * 0.5f, cy - dh * 0.5f, dw, dh,
                    sp.u, sp.v, sp.w, sp.h, 1024, 512,
                    gsCol(255, 255, 255, int(a * 160.f)));
        }
    }
}

void OpeningSequence::draw(Renderer& r) const {
    if (!active_ || finished_ || currentCut_ < 1 || currentCut_ > 39) return;
    if (kCuts[currentCut_ - 1].interIdx >= 0) {
        r.beginHud();
        r.rect(0, 0, float(r.width()), float(r.height()), 0x000000ffu);
        drawIntertitle(r);
        r.endHud();
        return;
    }

    drawScene3d(r);
    r.beginHud();
    drawOverlayFx(r);
    r.endHud();
}

}  // namespace rrv
