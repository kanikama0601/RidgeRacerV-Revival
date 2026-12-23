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
    // 37: Ai finale close-up + morph 7 + cloth 34
    {138, -1, 0, 17, {-517.496f, -0.0009f, 504.906f}, 0x2f73b8, 7, 34, 0x2f7ba0, -1, -1},
    // 38: Ai standing in front of R5 tower + cloth 35
    {139, -1, 0, 18, {-536.808f, -0.0009f, 501.7552f}, 0x2f7410, -1, 35, 0x2f7bf8, -1, -1},
    // 39: Intertitle 4 "RIDGE RACER V" finale
    {-1, 4, 0, -1, {}, 0, -1, -1, 0, -1, -1},
};

// The opening camera fills a 360-line picture inside the 448-line frame.
// Using the full race viewport here cuts off the feet and their shadows.
constexpr float kOpeningZoom = 0.46f * 360.f / 448.f;

struct ScreenMap {
    float xOff, yOff, scaleX, scaleY;
    explicit ScreenMap(const Renderer& r) {
        // Fill the screen's width with the original frame's, preserving the pixel
        // aspect of 640x448 on a 4:3 display. On a 16:9 screen this trims some 9 of
        // the 360 filmed lines at the top and bottom. Showing more at the sides
        // instead would uncover where the city meshes stop, just outside the frame.
        scaleY = r.width() / 640.f * (480.f / 448.f);
        scaleX = scaleY * (448.f / 480.f);
        xOff = (r.width() - 640.f * scaleX) * 0.5f;
        yOff = (r.height() - 448.f * scaleY) * 0.5f;
    }
    float sx(float x) const { return xOff + x * scaleX; }
    float sy(float y) const { return yOff + y * scaleY; }
};

uint32_t gsCol(int r, int g, int b, int a) {
    // Renderer::hudTriangles takes GS factors (128 = unity), unlike rect().
    auto cl = [](int v) { return uint8_t((std::clamp(v, 0, 255) + 1) / 2); };
    return (uint32_t(cl(r)) << 24) | (uint32_t(cl(g)) << 16) | (uint32_t(cl(b)) << 8) | uint32_t(cl(a));
}

void drawSpr(Renderer& r, const ScreenMap& m, Renderer::HudPage page, Renderer::HudBlend blend,
             float x, float y, float w, float h, float u0, float v0, float rw, float rh,
             int pw, int ph, uint32_t col, float shear = 0, float tilt = 0) {
    const float sx0 = m.sx(x), sy0 = m.sy(y), sx1 = m.sx(x + w), sy1 = m.sy(y + h);
    const float fw = float(pw), fh = float(ph);
    const float in[4] = {(u0 + 0.5f) / fw, (v0 + 0.5f) / fh, (u0 + rw - 0.5f) / fw, (v0 + rh - 0.5f) / fh};
    const Renderer::HudCorner a{sx0, sy0, u0 / fw, v0 / fh, col, {in[0], in[1], in[2], in[3]}};
    const Renderer::HudCorner b{sx1, sy0 + tilt * m.scaleY, (u0 + rw) / fw, v0 / fh, col, {in[0], in[1], in[2], in[3]}};
    const Renderer::HudCorner c{sx0 + shear * m.scaleX, sy1, u0 / fw, (v0 + rh) / fh, col, {in[0], in[1], in[2], in[3]}};
    const Renderer::HudCorner d{sx1 + shear * m.scaleX, sy1 + tilt * m.scaleY, (u0 + rw) / fw, (v0 + rh) / fh, col, {in[0], in[1], in[2], in[3]}};
    const Renderer::HudCorner tri[6] = {a, b, c, c, b, d};
    r.hudTriangles(page, blend, tri, 6);
}

// F_245d28: nine staggered waves of perspective sprites. The same seed
// recreates the endpoints every frame. Four closely spaced samples form a trail.
void drawSparkTrails(Renderer& r, const ScreenMap& m, int frame) {
    uint32_t seed = 128;
    auto random = [&]() {
        seed = seed * 0x41c64e6du + 12345u;
        return float(seed & 0x7fffffffu) / 1073741824.f;
    };
    const int age = frame + 60;
    const int red = 112 * (128 - age) / 128;
    for (int wave = 0; wave < 9; ++wave) {
        const int phase = age * 48 - wave * 320;
        const int alpha = phase < 0 ? 0 : std::max(0, 128 - phase / 32);
        const int gb = red * alpha / 128;
        // Four additive samples overlap at each spark. Share their intensity.
        const uint32_t colour = gsCol(red * 2, gb * 2, gb * 2, alpha / 2);
        for (int i = 0; i < 32; ++i) {
            const Vec3 a{random() - 1, random() - 1, random() + 5};
            const Vec3 b{-random(), random() + 0.8f, random() + 4.5f};
            if (!alpha) continue;
            for (int j = 0; j < 4; ++j) {
                const float t = std::sin((phase + i * 2 + j * 16) * (kPi / 8392.f));
                const Vec3 p = b + (a - b) * t;
                const float x = 320 + 2880 * p.x / p.z, y = 224 + 1472 * p.y / p.z;
                const float radius = (26.f - 0.26f * j) / p.z;
                drawSpr(r, m, Renderer::kSeqOverlay, Renderer::kBlendAdd,
                        x - radius, y - radius, 2 * radius, 2 * radius,
                        0.5f, 0.5f, 15, 15, 16, 16, colour);
            }
        }
    }
}

void drawLetterbox(Renderer& r, const ScreenMap& m) {
    const float fw = float(r.width()), fh = float(r.height());
    const float yTop = m.sy(46.f), yBot = m.sy(402.f);
    if (yTop > 0) r.rect(0, 0, fw, yTop, 0x000000ffu);
    if (yBot < fh) r.rect(0, yBot, fw, fh - yBot, 0x000000ffu);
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

CarLight openingCarLight() {
    CarLight l;
    l.to[0] = norm({0.4f, 0.7f, 0.5f});
    l.to[1] = norm({-0.6f, 0.3f, -0.5f});
    l.to[2] = norm({0.2f, -0.3f, 0.8f});
    l.colour[0] = {0.65f, 0.67f, 0.72f};
    l.colour[1] = {0.35f, 0.40f, 0.48f};
    l.colour[2] = {0.25f, 0.25f, 0.25f};
    l.ambient = {0.19f, 0.20f, 0.24f};
    return l;
}

void readLightParams(const Disc& disc, uint32_t va, Vec3 dirs[3], float ints[3], float& ambient) {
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
        dirs[i] = norm({v.x, -v.y, -v.z});
        // The pre-lit mesh currently carries a single intensity per vertex.
        const uint8_t* colour = p + 36 + i * 12;
        ints[i] = (f32(colour) + f32(colour + 4) + f32(colour + 8)) / 3.f;
    }
    ambient = (f32(p + 72) + f32(p + 76) + f32(p + 80)) / 3.f;
}

void readVisibility(const Disc& disc, uint32_t va, uint16_t hidden[44]) {
    std::memset(hidden, 0, 44 * sizeof(uint16_t));
    if (!va) return;
    if (const uint8_t* p = disc.table(va)) {
        for (int i = 0; i < 44; ++i) hidden[i] = u16(p + size_t(i) * 2);
    }
}

}  // namespace

OpeningSequence::~OpeningSequence() { prefetch_.finish(); }

// The chunk the script loads before its first cut.
int OpeningSequence::firstChunk() const {
    for (const auto& op : data_->script) {
        if (op.op == 2) return int(op.arg);
        if (op.op == 5 || op.op == 6) break;
    }
    return -1;
}

// Once a chunk's pictures are on the GPU only its shape is needed here.
void OpeningSequence::dropPixels(Course& c) {
    for (Page& p : c.textures.pages) std::vector<uint32_t>().swap(p.px);
    std::vector<uint32_t>().swap(c.mirrorTex.px);
}

bool OpeningSequence::prepare(Disc& disc, std::shared_ptr<OpeningData> data) {
    prepared_ = false;
    data_ = data ? std::move(data) : std::make_shared<OpeningData>();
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

    // Pack the 5 flare 64x64 pages into one 512x64 HUD sheet on kSeq1.
    flareAtlas_ = Page{512, 64, false, std::vector<uint32_t>(512 * 64, 0)};
    for (int f = 0; f < 5; ++f) {
        const Page& src = data_->flarePages[f];
        if (src.w != 64 || src.h != 64 || src.px.size() < 4096) continue;
        for (int y = 0; y < 64; ++y) {
            std::memcpy(&flareAtlas_.px[size_t(y) * 512 + size_t(f) * 64], &src.px[size_t(y) * 64], 64 * 4);
        }
    }

    // The first chunk of the city, so that the script finds it there.
    course_ = std::make_unique<Course>();
    activeChunk_ = -1;
    const int chunk = firstChunk();
    if (chunk >= 0 && data_->loadChunk(chunk, *course_)) activeChunk_ = chunk;
    disc_ = &disc;
    uploadStep_ = 0;
    prepared_ = true;
    return true;
}

bool OpeningSequence::upload(Renderer& r, bool logoGone) {
    if (!prepared_) return false;
    constexpr int kPagesACall = 2;
    for (;;) {
        switch (uploadStep_) {
        case 0: r.setCar(car1_, 0); break;
        case 1: r.setCar(car2_, 1); break;
        case 2: r.setAmbience(ambience_); break;
        case 3: r.setHudPage(Renderer::kSeq1, flareAtlas_); flareAtlas_ = Page{}; break;
        case 4:
            if (activeChunk_ < 0) { uploadStep_ = 6; continue; }
            r.setCourse(*course_, false);
            allBlocks_.resize(course_->blocks.size());
            for (size_t i = 0; i < course_->blocks.size(); ++i) allBlocks_[i] = uint16_t(i);
            break;
        case 5:
            uploaded_ = true;
            if (!r.addCoursePages(kPagesACall)) return false;
            dropPixels(*course_);
            break;
        case 6:
            // The logo's chrome is among these until it stops spinning.
            if (!logoGone) return false;
            r.setDynamicTextures(data_->dynPages);
            break;
        default: return true;
        }
        uploaded_ = true;
        ++uploadStep_;
        return uploadStep_ > 6;
    }
}

bool OpeningSequence::begin(Renderer& r, Music& music) {
    if (!prepared_) return false;
    while (!upload(r, true)) {}
    r.setHudPage(Renderer::kSeq0, data_->fmPage);
    r.setHudPage(Renderer::kSeqOverlay, data_->sparkPage);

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
    enterCut(currentCut_, r);
    return true;
}

bool OpeningSequence::start(Disc& disc, Renderer& r, Music& music,
                            std::shared_ptr<OpeningData> preloaded) {
    stop(r, music);
    if (!prepare(disc, std::move(preloaded))) return false;
    return begin(r, music);
}

void OpeningSequence::stop(Renderer& r, Music& music) {
    prefetch_.finish();
    next_.reset();
    nextChunk_ = -1;
    nextRead_ = nextStaged_ = false;
    if (uploaded_) {
        r.clearCourse();
        r.clearStagedCourse();
        r.clearCars(0);
        r.clearDynamicTextures();
        r.clearHudPage(Renderer::kSeq0);
        r.clearHudPage(Renderer::kSeq1);
        r.clearHudPage(Renderer::kSeq2);
        r.clearHudPage(Renderer::kSeqOverlay);
        uploaded_ = false;
    }
    uploadStep_ = 0;
    prepared_ = false;
    disc_ = nullptr;
    course_ = std::make_unique<Course>();
    allBlocks_.clear();
    activeChunk_ = -1;
    if (active_) music.play(-1, 0.f);
    active_ = false;
}

// The chunk the script loads next is decoded on a thread of its own, then sent to the GPU a
// picture a frame, while the one before is still shown.
void OpeningSequence::prefetchChunk(Renderer& r) {
    prefetch_.poll();
    if (nextChunk_ < 0) {
        for (size_t i = scriptCursor_; i < data_->script.size(); ++i) {
            const auto& op = data_->script[i];
            if (op.op == 6) break;
            if (op.op != 2 || int(op.arg) == activeChunk_) continue;
            nextChunk_ = int(op.arg);
            nextRead_ = nextStaged_ = false;
            next_ = std::make_unique<Course>();
            std::shared_ptr<OpeningData> data = data_;
            Course* c = next_.get();
            const int chunk = nextChunk_;
            prefetch_.add({[data, c, chunk] { return data->loadChunk(chunk, *c); }, [this] { nextRead_ = true; return true; }});
            prefetch_.poll();
            break;
        }
        return;
    }
    if (nextRead_ && !nextStaged_ && r.stageCourse(*next_, 1)) {
        nextStaged_ = true;
        dropPixels(*next_);
    }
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
            if (chunk == activeChunk_) continue;
            if (chunk == nextChunk_ && next_) {
                // Normally long since there; otherwise waited for here.
                if (!nextRead_) prefetch_.drain();
                if (nextRead_) {
                    r.stageCourse(*next_, int(next_->textures.pages.size()) + 1);  // what is not there yet
                    r.useStagedCourse();
                    dropPixels(*next_);
                    course_ = std::move(next_);
                    activeChunk_ = chunk;
                }
                next_.reset();
                nextChunk_ = -1;
                nextRead_ = nextStaged_ = false;
            }
            if (chunk != activeChunk_) {
                auto c = std::make_unique<Course>();
                if (data_->loadChunk(chunk, *c)) {
                    r.clearStagedCourse();
                    r.setCourse(*c);
                    course_ = std::move(c);
                    activeChunk_ = chunk;
                }
            }
            allBlocks_.resize(course_->blocks.size());
            for (size_t i = 0; i < course_->blocks.size(); ++i) allBlocks_[i] = uint16_t(i);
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
    effects_.clear();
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

    readVisibility(*disc_, cs.visVa, aiHidden_);
    if (showAi_) readLightParams(*disc_, cs.lightVa, aiLightDirs_, aiLightInt_, aiAmbient_);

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
        if (src.w > atlas.w || yCur + src.h > atlas.h) { activeInterIdx_ = -1; return; }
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
    activeIntertitle_.pages.clear();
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
    prefetchChunk(r);

    // Mid-cut visibility switches from F_235bf0
    if (currentCut_ == 2 && cutFrame_ == 55) readVisibility(*disc_, 0x2f7410, aiHidden_);
    if (currentCut_ == 4 && cutFrame_ == 49) readVisibility(*disc_, 0x2f74c0, aiHidden_);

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
        // F_235bf0 emits from the last car bone, opposite its motion.
        const bool emit = (currentCut_ == 13 && cutFrame_ >= 10) || (currentCut_ == 36 && cutFrame_ >= 30);
        auto contact = [&]() {
            const float* p = car1Skins_[9].m + 12;
            return Vec3{p[0], p[1], p[2]};
        };
        const bool sparks = emit && car1Skins_.size() > 9;
        const Vec3 previous = sparks ? contact() : Vec3{};
        data_->evalSkeleton(data_->carSkel, data_->carAnims[car1Anim_], cutFrame_, {}, {}, car1Skins_);
        if (sparks) effects_.stepOpeningSparks(contact(), previous);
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
    const float fovY = 2.f * std::atan(r.height() / (4.f * ScreenMap(r).scaleY * zoom * kOpeningZoom));
    const float aspect = float(r.width()) / float(std::max(1, r.height()));
    // The camera looking up at the boots is only 6 cm above the pavement.
    const float nearPlane = currentCut_ == 17 ? 0.04f : 0.25f;
    r.beginView(lookAt(eye, at, up), perspective(fovY, aspect, nearPlane, 4000.f), eye,
                totalFrame_, true, {}, 0.f, 0.f);

    if (!allBlocks_.empty() && activeChunk_ >= 0) r.drawCourse(allBlocks_);

    auto drawCar = [&](int slot, int animIndex, const std::vector<Mat4>& skins) {
        if (animIndex < 0 || skins.empty()) return;
        CarPose p;
        p.world = carPoseWorld(skins[0]);
        p.light = openingCarLight();
        // Start below the axle and let the course depth clip the shadow volume.
        p.shadowPlane.m[13] = -0.12f;
        p.shadowDepth = 3.f;
        p.reflection = {2, 0.7f, float(totalFrame_) * 0.5f, 0.f, 0.f, false};
        // The four wheel bones are right/left, front then rear. The renderer
        // uses the opposite side order and rolls around the negative X axis.
        const auto& anim = data_->carAnims[animIndex];
        if (anim.nFrames > 0 && anim.nBones >= 5 && anim.rots.size() / anim.nBones >= size_t(anim.nFrames)) {
            const size_t base = size_t(cutFrame_ % anim.nFrames) * anim.nBones;
            for (int i = 0; i < 4; ++i) p.spin[i] = -anim.rots[base + 1 + (i ^ 1)].x;
            if (anim.nBones >= 7) p.steer = anim.rots[base + 5].y;
        }
        r.drawCar(p, slot);
    };
    drawCar(0, car1Anim_, car1Skins_);
    drawCar(1, car2Anim_, car2Skins_);
    if (effects_.count.sparks) {
        effects_.drawSparks(r);
        r.endEffects();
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

        aiShadow_.clear();
        const int nSub = int(data_->aiModel.submeshes.size());
        for (int s = 0; s < nSub; ++s) {
            if (s < 44 && aiHidden_[s] != 0) continue;
            data_->buildAiSubmesh(s, aiSkins_, aiRootPos_, morphA, morphB, morphT, clothFz, cutFrame_,
                                  aiLightDirs_, aiLightInt_, aiAmbient_, aiMeshScratch_);
            if (!aiMeshScratch_.empty()) {
                // Gloss and lashes are separate alpha masks over the painted face.
                // Hair has opaque strands and soft edges. Keep the low-alpha clothing
                // in the depth-writing pass so the body cannot show through it.
                const bool mask = s == 11 || (s >= 29 && s <= 32);
                const bool hair = s >= 34;
                const int page = data_->aiModel.submeshes[size_t(s)].texPage;
                const auto* verts = aiMeshScratch_.data();
                const int count = int(aiMeshScratch_.size());
                if (!mask) r.drawDynamicMesh(page, verts, count, Renderer::kBlendAlpha,
                                             true, true, false, hair ? 120.f / 255.f : 1.f / 255.f);
                if (!mask && eye.y > aiRootPos_.y) {
                    for (const auto& v : aiMeshScratch_) aiShadow_.push_back({v.x, v.y, v.z});
                }
                if (mask || hair) {
                    const auto blend = s == 11 ? Renderer::kBlendAdd : Renderer::kBlendAlpha;
                    r.drawDynamicMesh(page, verts, count, blend, true, false, false);
                }
            }
        }
        if (!aiShadow_.empty()) r.drawProjectedShadow(aiShadow_, aiRootPos_.y, toView(aiLightDirs_[0]));
    }
}

void OpeningSequence::drawOverlayFx(Renderer& r) const {
    const ScreenMap m(r);
    if (cutFrame_ < blackFrames_) {
        r.rect(0, 0, float(r.width()), float(r.height()), 0x000000ffu);
        drawLetterbox(r, m);
        return;
    }

    // F_23bdf0 draws the entire 512x56 upload, including the tall chequered mark.
    // GS corners (0x7580,0x7f20)..(0x9580,0x80e0), UV (0,0)..(512,56).
    if (currentCut_ == 1 && cutFrame_ >= 120 && cutFrame_ < 480 && data_->fmPage.w) {
        const int fade = std::min({cutFrame_ - 120, 60, 480 - cutFrame_});
        drawSpr(r, m, Renderer::kSeq0, Renderer::kBlendAlpha, 152, 196, 512, 56,
                0, 0, 512, 56, data_->fmPage.w, data_->fmPage.h, gsCol(255, 255, 255, fade * 255 / 60));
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
            const float fScale = std::max(100.f, cf.zoom) * kOpeningZoom / 112.f;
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

    if (currentCut_ == 37 && cutFrame_ < 128 && data_->sparkPage.w) drawSparkTrails(r, m, cutFrame_);
    if (currentCut_ == 37 && cutFrame_ < 30) {
        const int alpha = int(255 * (1.f - std::sin(cutFrame_ * kPi / 60)));
        r.rect(0, 0, float(r.width()), float(r.height()), 0xffffff00u | uint32_t(alpha));
    } else if (currentCut_ == 38 && cutFrame_ < 15) {
        const int alpha = (15 - cutFrame_) * 255 / 15;
        r.rect(0, 0, float(r.width()), float(r.height()), 0xffffff00u | uint32_t(alpha));
    }

    drawLetterbox(r, m);
}

void OpeningSequence::drawIntertitle(Renderer& r) const {
    const ScreenMap m(r);
    const int idx = kCuts[currentCut_ - 1].interIdx;
    if (idx < 0 || idx >= 5 || activeInterIdx_ != idx) return;

    const auto& title = activeIntertitle_;
    if (title.dotIdx < 0 || title.wordCount < (idx == 4 ? 4 : 3)) return;
    const float f = float(cutFrame_);
    auto ramp = [f](float from, float to) { return clampf((f - from) / (to - from), 0.f, 1.f); };
    auto sprite = [&](int i, float sx, float sy, uint32_t colour, Renderer::HudBlend blend) {
        const auto& sp = title.sprites[size_t(i)];
        drawSpr(r, m, Renderer::kSeq2, blend, sp.scrX - sp.cx * sx, sp.scrY - sp.cy * sy,
                sp.w * sx, sp.h * sy, sp.u, sp.v, sp.w, sp.h, 1024, 512, colour);
    };
    const int first = title.wordFirst;
    const bool warm = idx == 1 || idx == 4;
    const uint32_t tint = warm ? gsCol(255, 145, 16, 220) : gsCol(30, 170, 255, 220);

    // The last card starts with NEW RIDGE RACER. Its three following sprites
    // are the hot logo, silver logo and radial flash, each with its own timing.
    if (idx == 4 && f >= 38) {
        const float scale = 1.f + (f - 48) / 800.f;
        const float collapse = 1.f - ramp(40, 68);
        if (collapse > 0) {
            sprite(first + 3, 14.f, 14.f * collapse * collapse, gsCol(255, 255, 255, 255), Renderer::kBlendAdd);
        }
        const float fade = 1.f - ramp(float(cutDuration_ - 8), float(cutDuration_));
        sprite(first + 2, scale, scale, gsCol(255, 255, 255, int(255 * fade)), Renderer::kBlendAlpha);
        if (f < 96) sprite(first + 1, scale, scale, gsCol(255, 255, 255, int(255 * (1 - ramp(48, 96)))), Renderer::kBlendAdd);
        return;
    }

    // Project the dot sheet in rows. The first and last cards look along
    // the grid, while the middle cards bank and scroll across it.
    const auto& dot = title.sprites[size_t(title.dotIdx)];
    const bool straight = idx == 0 || idx == 4;
    const float fadeIn = idx == 0 ? ramp(4, 38) : 1.f;
    const float zoom = idx == 0 ? 0.54f + f / 78.f : 1.f;
    const float scroll = std::fmod(f * 0.052f, 1.f);
    for (int row = -6; row < 24; ++row) {
        const float y = 44 + (row + scroll) * (straight ? 36 : 26) * zoom;
        const float t = clampf((y - 44) / 360, 0.f, 1.f);
        const float pitch = (straight ? 67.f : 55.f) * zoom * (0.92f + 0.25f * t);
        const float drift = std::fmod((straight ? 0.f : -f * 3.f) - (y - 224) * (straight ? 0.f : 0.75f), pitch);
        const float strength = (straight ? 1.f : 0.48f) * fadeIn * (1 - 0.32f * t);
        const uint32_t colour = warm ? gsCol(255, int(90 * t), 0, int(255 * strength))
                                     : gsCol(0, int(195 * t), 255, int(255 * strength));
        for (float x = 320 + drift - std::ceil(480.f / pitch) * pitch; x < 800; x += pitch) {
            const float h = (straight ? 55.f : 38.f) * zoom;
            const float slope = straight ? (x - 320) * 0.0012f : -0.35f;
            const float tilt = straight ? 0.f : 0.23f;
            const float top = y + tilt * (x - 320);
            if (top > 404 || top + h + pitch * tilt * 1.3f < 44) continue;
            drawSpr(r, m, Renderer::kSeq2, Renderer::kBlendAdd, x, top, pitch * 1.32f, h,
                    dot.u, dot.v, dot.w, dot.h, 1024, 512, colour, slope * h, pitch * 1.32f * tilt);
        }
    }
    // Layer the wash over the dots so their contrast falls off towards the bottom.
    auto wash = [&](float top, float bottom, uint32_t a, uint32_t b) {
        const Vec3 area[] = {{0, m.sy(top), 0}, {float(r.width()), m.sy(top), 0},
                             {float(r.width()), m.sy(bottom), 0}, {0, m.sy(bottom), 0}};
        const uint32_t gradient[] = {a, a, b, b};
        r.hudFan(area, gradient, 4, Renderer::kBlendAlpha);
    };
    const uint32_t mid = warm ? gsCol(214, 41, 0, 178) : gsCol(0, straight ? 126 : 85, 234, int((straight ? 132 : 175) * fadeIn));
    const uint32_t bottom = warm ? gsCol(255, 153, 0, 248) : gsCol(0, 208, 255, int((straight ? 220 : 248) * fadeIn));
    wash(44, 224, warm ? gsCol(0, 0, 0, 166) : 0, mid);
    wash(224, 404, mid, bottom);

    // Stretch the entering letters about their individual baselines. The thin
    // vertical streaks disappear as each letter settles into the word.
    for (int i = 0; i < title.dotIdx; ++i) {
        const auto& sp = title.sprites[size_t(i)];
        const float t = (f - sp.delay) / 21.f;
        if (t < 0 || t >= 1) continue;
        const float stretch = (1 - t) * (1 - t);
        const float sx = 1.f + 0.35f * stretch;
        const float sy = 1.f + 10.f * stretch;
        sprite(i, sx, sy, (tint & 0xffffff00u) | uint32_t(96 * t), Renderer::kBlendAdd);
        const float x = m.sx(sp.scrX);
        r.rect(x, m.sy(44), 1, m.scaleY * 360, (warm ? 0xffb03000u : 0x38cfff00u) | uint32_t(145 * stretch));
    }
    // The outlines, solid lettering and blurred halo are separate layers.
    const int solid = first + title.wordCount - 2;
    const int outlineEnd = idx == 4 ? first + 1 : solid;
    const float reveal = ramp(14, 30);
    const float scale = 1.f + (f - 40) * (idx == 0 ? 0.0025f : 0.005f);
    for (int i = first; i < outlineEnd; ++i) {
        const float strength = reveal * (idx == 4 ? 1.f : 1.f - ramp(32, 42));
        if (strength > 0) sprite(i, 1, 1, (tint & 0xffffff00u) | uint32_t(128 * strength), Renderer::kBlendAdd);
    }
    if (idx != 4 && f >= 34) {
        const float glow = 0.70f + 0.30f * (1 - ramp(39, 54));
        sprite(solid + 1, scale, scale, gsCol(255, 255, 255, int(255 * glow * ramp(34, 38))), Renderer::kBlendAdd);
        sprite(solid, scale, scale, gsCol(255, 255, 255, int(255 * ramp(35, 41))), Renderer::kBlendAlpha);
    }
}

void OpeningSequence::draw(Renderer& r) const {
    if (!active_ || finished_ || currentCut_ < 1 || currentCut_ > 39) return;
    if (kCuts[currentCut_ - 1].interIdx >= 0) {
        r.beginHud();
        r.rect(0, 0, float(r.width()), float(r.height()), 0x000000ffu);
        drawIntertitle(r);
        drawLetterbox(r, ScreenMap(r));
        r.endHud();
        return;
    }

    drawScene3d(r);
    r.beginHud();
    drawOverlayFx(r);
    r.endHud();
}

}  // namespace rrv
