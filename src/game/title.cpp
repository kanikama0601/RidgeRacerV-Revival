#include "game/title.h"

#include <algorithm>
#include <cmath>
#include <cstring>
#include <vector>

#include "data/bytes.h"
#include "data/disc.h"
#include "data/gsmem.h"
#include "data/mesh.h"
#include "math3.h"

namespace rrv {
namespace {

constexpr uint32_t kVaTexPacket = 0x321cb0u;
constexpr size_t kTexPacketBytes = 30240u;
constexpr uint32_t kVaSprites = 0x3292f0u;
constexpr uint32_t kVaStartFrames = 0x332550u;
constexpr int kFileVab = 909;
constexpr int kTimeoutFrames = 900;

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

std::shared_ptr<Bank> loadTitleVab(Disc& disc) {
    std::vector<uint8_t> raw;
    if (!disc.load(kFileVab, raw) || raw.size() < 16 || u32(raw.data()) < 2) return nullptr;
    const uint32_t vh = u32(raw.data() + 4), vb = u32(raw.data() + 8);
    if (vh >= vb || vb >= raw.size() || vb - vh < 0x820 || std::memcmp(&raw[vh], "pBAV", 4) != 0) {
        return nullptr;
    }

    auto bank = std::make_shared<Bank>();
    Wave w;
    const uint8_t* q = &raw[vh + 32 + 2048];
    w.reverb = q[1] != 0;
    w.volume = q[2];
    const int shift = int8_t(q[5]);
    w.note = shift < 0 ? (q[4] << 8) | (shift + 256) : ((q[4] + 1) << 8) | shift;
    w.adsr[0] = u16(q + 16);
    w.adsr[1] = u16(q + 18);

    int a = 0, b = 0;
    for (size_t o = vb; o + 16 <= raw.size(); o += 16) {
        const uint8_t flags = raw[o + 1];
        w.pcm.resize(w.pcm.size() + 28);
        decodeAdpcm(&raw[o], &w.pcm[w.pcm.size() - 28], a, b);
        if (flags & 1) break;
    }
    w.length = int(w.pcm.size());
    for (int i = 0; i < 3; ++i) w.pcm.push_back(0);
    bank->waves.push_back(std::move(w));
    return bank;
}

}  // namespace

bool TitleScreen::start(Disc& disc, Renderer& r) {
    // Release any previous resources cleanly without needing Mixer yet.
    if (active_) {
        r.clearDynamicTextures();
        r.clearHudPage(Renderer::kSeq0);
    }

    const uint8_t* texData = disc.table(kVaTexPacket);
    const uint8_t* sprData = disc.table(kVaSprites);
    const uint8_t* sfData = disc.table(kVaStartFrames);
    if (!texData || !sprData) return false;

    GsMem gs;
    gs.upload(texData, kTexPacketBytes);

    // Pack the 4 Title sprites cleanly into a 512x128 premultiplied HUD atlas on kSeq0:
    // y=0: RIDGE RACER V (448x49), y=52: copyright (288x13), y=68: namco (152x19), y=90: PRESS START (220x11)
    const int atlasOy[4] = {0, 68, 52, 90};
    Page atlas{atlasW_, atlasH_, false, std::vector<uint32_t>(size_t(atlasW_) * atlasH_, 0)};
    for (int i = 0; i < 4; ++i) {
        const uint8_t* sp = sprData + size_t(i) * 24;
        const uint64_t tex0 = u64(sp + 0);
        const float u0 = float(u16(sp + 8)) / 16.f;
        const float v0 = float(u16(sp + 10)) / 16.f;
        const float x0 = float(u16(sp + 12)) / 16.f;
        const float y0 = float(u16(sp + 14)) / 16.f;
        const float u1 = float(u16(sp + 16)) / 16.f;
        const float v1 = float(u16(sp + 18)) / 16.f;
        const float x1 = float(u16(sp + 20)) / 16.f;
        const float y1 = float(u16(sp + 22)) / 16.f;

        const int rw = std::max(1, int(std::lround(u1 - u0)));
        const int rh = std::max(1, int(std::lround(v1 - v0)));
        const int iu = int(u0), iv = int(v0);
        const int oy = atlasOy[i];

        Sampler samp(gs, tex0, false);
        for (int yy = 0; yy < rh && oy + yy < atlasH_; ++yy) {
            for (int xx = 0; xx < rw && xx < atlasW_; ++xx) {
                const uint32_t c = samp(uint32_t(iu + xx), uint32_t(iv + yy));
                const uint32_t ca = (c >> 24) & 0xffu;
                const uint32_t cr = ((c & 0xffu) * ca + 127u) / 255u;
                const uint32_t cg = (((c >> 8) & 0xffu) * ca + 127u) / 255u;
                const uint32_t cb = (((c >> 16) & 0xffu) * ca + 127u) / 255u;
                atlas.px[size_t(oy + yy) * atlasW_ + size_t(xx)] = cr | (cg << 8) | (cb << 16) | (ca << 24);
            }
        }

        sprites_[i].x = x0;
        sprites_[i].y = y0;
        sprites_[i].w = x1 - x0;
        sprites_[i].h = y1 - y0;
        sprites_[i].u = 0.f;
        sprites_[i].v = float(oy);
        sprites_[i].startFrame = sfData ? int(u16(sfData + size_t(i) * 2)) : (180 + i * 30);
    }
    r.setHudPage(Renderer::kSeq0, atlas);

    // Decode blue dot (0x1c00, dsa=0,0, 16x16, psm=1 PSMCT24) & red dot (dsa=16,0)
    // as repeating dynamic textures for the 3D perspective dot plane.
    const uint64_t dotTex0 = 0x1c00ULL | (1ULL << 14) | (1ULL << 20) | (5ULL << 26) | (4ULL << 30) | (1ULL << 34);
    Sampler dotSamp(gs, dotTex0, false);
    Page blueDot{16, 16, true, std::vector<uint32_t>(256, 0)};
    Page redDot{16, 16, true, std::vector<uint32_t>(256, 0)};
    for (int y = 0; y < 16; ++y) {
        for (int x = 0; x < 16; ++x) {
            auto packTile = [&](int ox) -> uint32_t {
                const uint32_t c = dotSamp(uint32_t(ox + x), uint32_t(y));
                // Force radial soft alpha from luminance since PSMCT24 has alpha=0x80 constant
                const int lum = int(std::max({c & 0xffu, (c >> 8) & 0xffu, (c >> 16) & 0xffu}));
                return (c & 0x00ffffffu) | (uint32_t(lum) << 24);
            };
            blueDot.px[size_t(y) * 16 + size_t(x)] = packTile(0);
            redDot.px[size_t(y) * 16 + size_t(x)] = packTile(16);
        }
    }
    r.setDynamicTextures({blueDot, redDot});

    vabBank_ = loadTitleVab(disc);
    chime_ = {};
    frame_ = 0;
    accepted_ = false;
    timedOut_ = false;
    playedChime_ = false;
    active_ = true;
    return true;
}

void TitleScreen::stop(Renderer& r, Mixer& mixer) {
    if (!active_) return;
    mixer.release(chime_);
    r.clearDynamicTextures();
    r.clearHudPage(Renderer::kSeq0);
    vabBank_.reset();
    active_ = false;
}

void TitleScreen::step(bool acceptOrStartPressed, Mixer& mixer) {
    if (!active_ || accepted_ || timedOut_) return;

    if (acceptOrStartPressed && frame_ >= 15) {
        accepted_ = true;
        return;
    }

    if (frame_ == 200 && !playedChime_ && vabBank_ && !vabBank_->waves.empty()) {
        const Wave& w = vabBank_->waves[0];
        chime_ = mixer.play(vabBank_, 0, w.note, w.volume << 7, 64, true);
        playedChime_ = true;
    }

    ++frame_;
    if (frame_ >= kTimeoutFrames) {
        timedOut_ = true;
    }
}

void TitleScreen::drawDotGrid(Renderer& r, int s3) const {
    const int s2 = (s3 + 570) % 1800;
    const float blueFade = s2 < 60 ? float(s2) / 60.f
                           : s2 < 855 ? 1.f
                           : s2 < 885 ? float(885 - s2) / 30.f : 0.f;
    const float redFade = (s2 > 870 && s2 < 900) ? float(s2 - 870) / 30.f
                          : (s2 >= 900 && s2 < 1740) ? 1.f
                          : s2 >= 1740 ? float(1800 - s2) / 60.f : 0.f;

    const float fovY = 0.72f;
    const float aspect = float(r.width()) / float(std::max(1, r.height()));
    const Vec3 eye{0.f, 7.5f, 16.f};
    const Vec3 at{1.5f, 1.f, -24.f};
    r.beginView(lookAt(eye, at, {0, 1, 0}), perspective(fovY, aspect, 0.5f, 300.f),
                eye, frame_, true, {}, 0.f, 0.f);

    auto drawLayer = [&](int texIdx, float fade, float scrollShift,
                         uint8_t brR, uint8_t brG, uint8_t brB) {
        if (fade <= 0.005f) return;
        const float pan = (12800.f - float(s2) * (9600.f / 900.f)) * 0.004f + scrollShift;
        const float u0 = pan, u1 = pan + 28.f;
        const float v0 = pan * 0.35f, v1 = pan * 0.35f + 28.f;
        const float W = 44.f, D0 = -60.f, D1 = 14.f;

        // Bottom-left is bright, top-right fades smoothly into black per F_2498c8 & boot2.png.
        auto makeCol = [&](float k) -> uint8_t { return uint8_t(clampf(k * fade, 0.f, 1.f) * 128.f); };
        const uint8_t cBL = makeCol(1.0f), cBR = makeCol(0.35f), cTL = makeCol(0.22f), cTR = makeCol(0.03f);
        auto vert = [&](float x, float z, float u, float v, uint8_t c) -> Renderer::DynVertex {
            const uint8_t cr = uint8_t(int(brR) * c / 128);
            const uint8_t cg = uint8_t(int(brG) * c / 128);
            const uint8_t cb = uint8_t(int(brB) * c / 128);
            return {x, 0.f, z, u, v, cr, cg, cb, 0x80};
        };
        const Renderer::DynVertex tris[6] = {
            vert(-W, D0, u0, v0, cTL), vert(W, D0, u1, v0, cTR), vert(-W, D1, u0, v1, cBL),
            vert(-W, D1, u0, v1, cBL), vert(W, D0, u1, v0, cTR), vert(W, D1, u1, v1, cBR),
        };
        r.drawDynamicMesh(texIdx, tris, 6, Renderer::kBlendAdd, false, false, false);
    };

    drawLayer(0, blueFade, 0.f, 48, 175, 255);
    drawLayer(1, redFade, 1.3f, 255, 64, 48);
}

void TitleScreen::draw(Renderer& r) const {
    if (!active_) return;
    const ScreenMap m(r);
    const int s3 = frame_ - 30;

    if (s3 >= 0) {
        drawDotGrid(r, s3);
    } else {
        r.beginView(lookAt({0, 0, 1}, {0, 0, 0}, {0, 1, 0}),
                    perspective(0.75f, float(r.width()) / float(std::max(1, r.height())), 0.5f, 100.f),
                    {0, 0, 1}, frame_, true, {}, 0.f, 0.f);
    }

    r.beginHud();
    if (s3 < 0) {
        r.rect(0, 0, float(r.width()), float(r.height()), 0x000000ffu);
        r.endHud();
        return;
    }

    // Top/bottom letterbox bars matching PS2 F_24a058
    const float fw = float(r.width()), fh = float(r.height());
    r.rect(0, 0, fw, m.sy(46.f), 0x000000ffu);
    r.rect(0, m.sy(402.f), fw, fh - m.sy(402.f), 0x000000ffu);

    // Logo, namco, copyright, blinking PRESS START BUTTON (F_2496e0)
    for (int i = 0; i < 4; ++i) {
        const SpriteRect& sp = sprites_[i];
        const int elapsed = s3 - sp.startFrame;
        if (elapsed < 0) continue;
        float a = clampf(float(elapsed) / 30.f, 0.f, 1.f);
        if (i == 3 && elapsed >= 30) {
            const float blink = 0.5f + 0.5f * std::cos(float((elapsed - 30) % 80) * (2.f * kPi / 80.f));
            a *= 0.25f + 0.75f * blink;
        }
        drawSpr(r, m, Renderer::kSeq0, Renderer::kBlendAlpha,
                sp.x, sp.y, sp.w, sp.h, sp.u, sp.v, sp.w, sp.h,
                atlasW_, atlasH_, gsCol(255, 255, 255, int(a * 255.f)));
    }

    // Initial black fade-in (F_24a240: 180 frames)
    if (s3 < 180) {
        const int ba = (180 - s3) * 255 / 180;
        r.rect(0, 0, fw, fh, uint32_t(ba));
    }
    r.endHud();
}

}  // namespace rrv
