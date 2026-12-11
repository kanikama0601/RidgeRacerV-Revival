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

constexpr uint32_t kVaTexPacket = 0x321cb0u;  // the pictures, sent each frame by F_24a240
constexpr size_t kTexPacketBytes = 16u + 0x762u * 16u;  // one cnt DMA tag and its 1890 qwords
constexpr uint32_t kVaSprites = 0x3292f0u;     // 4 sprites of 24 bytes: TEX0, UV, XYZ, UV, XYZ
constexpr uint32_t kVaStartFrames = 0x332550u; // the frame (from 30) at which each starts to show
constexpr int kFileVab = 909;
constexpr int kTimeoutFrames = 900;

// The original's 640 x 448 frame (the GS draws a 224-line field, so its y are doubled here),
// as tall as the screen and centred; what lies past its sides shows on a wider screen.
struct ScreenMap {
    float s = 1, x0 = 0;
    explicit ScreenMap(const Renderer& r) : s(float(r.height()) / 448.f), x0((float(r.width()) - 640.f * s) * 0.5f) {}
    float x(float v) const { return x0 + v * s; }
    float y(float v) const { return v * s; }
    float left() const { return -x0 / s; }
    float right(const Renderer& r) const { return (float(r.width()) - x0) / s; }
};

constexpr float kOpen[4] = {-1e9f, -1e9f, 1e9f, 1e9f};

void quad(Renderer& r, const ScreenMap& m, Renderer::HudPage page, Renderer::HudBlend blend,
          float x0, float y0, float x1, float y1, float u0, float v0, float u1, float v1,
          const float in[4], uint32_t col) {
    const Renderer::HudCorner a{m.x(x0), m.y(y0), u0, v0, col, {in[0], in[1], in[2], in[3]}};
    const Renderer::HudCorner b{m.x(x1), m.y(y0), u1, v0, col, {in[0], in[1], in[2], in[3]}};
    const Renderer::HudCorner c{m.x(x0), m.y(y1), u0, v1, col, {in[0], in[1], in[2], in[3]}};
    const Renderer::HudCorner d{m.x(x1), m.y(y1), u1, v1, col, {in[0], in[1], in[2], in[3]}};
    const Renderer::HudCorner tri[6] = {a, b, c, c, b, d};
    r.hudTriangles(page, blend, tri, 6);
}

// Black from `aTop` to `aBottom` (0x80 = opaque), from y0 to y1 of the frame, across the screen.
void band(Renderer& r, const ScreenMap& m, float y0, float y1, int aTop, int aBottom) {
    const float l = m.left(), rt = m.right(r);
    const Vec3 at[4] = {{m.x(l), m.y(y0), 0}, {m.x(rt), m.y(y0), 0}, {m.x(rt), m.y(y1), 0}, {m.x(l), m.y(y1), 0}};
    const uint32_t ct = uint32_t(aTop), cb = uint32_t(aBottom);
    const uint32_t cols[4] = {ct, ct, cb, cb};
    r.hudFan(at, cols, 4);
}

// F_242f88: each byte from a to b by f, clamped and cut toward zero.
uint32_t mixBytes(uint32_t a, uint32_t b, float f) {
    uint32_t out = 0;
    for (int i = 0; i < 4; ++i) {
        const float x = float((a >> (i * 8)) & 255), y = float((b >> (i * 8)) & 255);
        const float v = std::min(255.f, std::max(0.f, (y - x) * f + x));
        out |= uint32_t(int(v)) << (i * 8);
    }
    return out;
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

// F_249c48's first pass: a 16x16 picture of alpha 0xb0 crossed every 4 texels by lines of 0x68.
int gridTexel(int x, int y) { return ((x & 3) == 0 || (y & 3) == 0) ? 0x68 : 0xb0; }

// The glows' and grid's pages: logo atlas kSeq0, the two 16x16 dots side by side kSeq1, grid kSeq2.
constexpr int kAtlasW = 512, kAtlasH = 128;

}  // namespace

bool TitleScreen::start(Disc& disc, Renderer& r) {
    const uint8_t* texData = disc.table(kVaTexPacket);
    const uint8_t* sprData = disc.table(kVaSprites);
    const uint8_t* sfData = disc.table(kVaStartFrames);
    if (!texData || !sprData || !sfData) return false;

    GsMem gs;
    gs.upload(texData, kTexPacketBytes);

    // The four sprites, packed into one atlas with their alpha multiplied in.
    const int atlasOy[4] = {0, 68, 52, 90};
    Page atlas{kAtlasW, kAtlasH, false, std::vector<uint32_t>(size_t(kAtlasW) * kAtlasH, 0)};
    for (int i = 0; i < 4; ++i) {
        const uint8_t* sp = sprData + size_t(i) * 24;
        const uint64_t tex0 = u64(sp + 0);
        Sprite& s = sprites_[i];
        s.u0 = float(u16(sp + 8)) / 16.f;
        s.v0 = float(u16(sp + 10)) / 16.f;
        s.x0 = float(u16(sp + 12)) / 16.f - 1728.f;
        s.y0 = (float(u16(sp + 14)) / 16.f - 1936.f) * 2.f;
        s.u1 = float(u16(sp + 16)) / 16.f;
        s.v1 = float(u16(sp + 18)) / 16.f;
        s.x1 = float(u16(sp + 20)) / 16.f - 1728.f;
        s.y1 = (float(u16(sp + 22)) / 16.f - 1936.f) * 2.f;
        s.start = s16(sfData + size_t(i) * 2);

        const int rw = std::max(1, int(std::lround(s.u1 - s.u0)));
        const int rh = std::max(1, int(std::lround(s.v1 - s.v0)));
        const int iu = int(s.u0), iv = int(s.v0), oy = atlasOy[i];
        Sampler samp(gs, tex0, false);
        for (int yy = 0; yy < rh && oy + yy < kAtlasH; ++yy) {
            for (int xx = 0; xx < rw && xx < kAtlasW; ++xx) {
                const uint32_t c = samp(uint32_t(iu + xx), uint32_t(iv + yy));
                const uint32_t ca = (c >> 24) & 0xffu;
                const uint32_t cr = ((c & 0xffu) * ca + 127u) / 255u;
                const uint32_t cg = (((c >> 8) & 0xffu) * ca + 127u) / 255u;
                const uint32_t cb = (((c >> 16) & 0xffu) * ca + 127u) / 255u;
                atlas.px[size_t(oy + yy) * kAtlasW + size_t(xx)] = cr | (cg << 8) | (cb << 16) | (ca << 24);
            }
        }
        // Atlas coordinates, the sprite's half-texel start kept.
        s.u1 = s.u1 - float(iu);
        s.u0 = s.u0 - float(iu);
        s.v1 = s.v1 - float(iv) + float(oy);
        s.v0 = s.v0 - float(iv) + float(oy);
    }
    r.setHudPage(Renderer::kSeq0, atlas);

    // The dots of the glows: blue at block 0x1c00, red at 0x1c04, both PSMCT24 and 16x16 used.
    Page dots{32, 16, false, std::vector<uint32_t>(32 * 16, 0)};
    const uint32_t bases[2] = {0x1c00, 0x1c04};
    for (int k = 0; k < 2; ++k) {
        for (int y = 0; y < 16; ++y) {
            for (int x = 0; x < 16; ++x) {
                dots.px[size_t(y) * 32 + size_t(k * 16 + x)] = gs.read(1, bases[k], 1, uint32_t(x), uint32_t(y)) | 0xff000000u;
            }
        }
    }
    r.setHudPage(Renderer::kSeq1, dots);

    grid_ = Page{64, 64, true, std::vector<uint32_t>(64 * 64, 0)};
    r.setHudPage(Renderer::kSeq2, grid_);
    gridReady_ = false;

    vabBank_ = loadTitleVab(disc);
    chime_ = {};
    counter_ = 0;
    fade_ = 0;
    state_ = kShowing;
    timedOut_ = false;
    active_ = true;
    return true;
}

void TitleScreen::stop(Renderer& r, Mixer& mixer) {
    if (!active_) return;
    mixer.release(chime_);
    r.clearHudPage(Renderer::kSeq0);
    r.clearHudPage(Renderer::kSeq1);
    r.clearHudPage(Renderer::kSeq2);
    vabBank_.reset();
    active_ = false;
}

// F_24efc0, state 1. F_25a210 is the fade out: 4 more each frame, done at 128.
void TitleScreen::step(bool startPressed, Mixer& mixer) {
    if (!active_ || state_ == kDone) return;
    auto fadeOut = [&] {
        fade_ += 4;
        return fade_ == 128;  // the original then sets it back to 0; kept here for the last picture
    };
    if (state_ == kTimeOut || (state_ == kShowing && counter_ >= kTimeoutFrames)) {
        if (fadeOut()) { state_ = kDone; timedOut_ = true; return; }
        state_ = kTimeOut;
    }
    ++counter_;
    if (state_ == kLeaving || (state_ == kShowing && startPressed)) {
        if (fadeOut()) { state_ = kDone; timedOut_ = false; return; }
        state_ = kLeaving;  // the caller plays sound 2 (decide) on the first frame
    }
    // Sound 97, the title's own bank (file 909), at frame 200.
    if (counter_ == 200 && vabBank_ && !vabBank_->waves.empty()) {
        const Wave& w = vabBank_->waves[0];
        mixer.release(chime_);
        chime_ = mixer.play(vabBank_, 0, w.note, w.volume << 7, 64, true);
    }
    gridReady_ = false;
}

// F_2498c8: four nested rings of four quarter sprites, each a quarter of the dot magnified, added.
void TitleScreen::drawGlow(Renderer& r, bool red, int s2, int s0) const {
    const uint32_t full = 0x30808080u, none = 0x30000000u;
    uint32_t col;
    if (!red) {
        if (s2 >= 885) return;
        if (s2 < 60) col = mixBytes(none, full, float(s2) * 0.0166666675f);
        else if (s2 - 885 < -29) col = full;
        else col = mixBytes(full, none, float(s2 - 855) * 0.0333333351f);
    } else {
        const int v = s2 - 870;
        if (v <= 0) return;
        if (v < 30) col = mixBytes(none, full, float(v) * 0.0333333351f);
        else if (s2 < 1741) col = full;
        else col = mixBytes(full, none, float(s2 - 1740) * 0.0166666675f);
    }
    // GS colour is R | G << 8 | B << 16 | A << 24; the HUD's is 0xRRGGBBAA.
    const uint32_t hud = ((col & 0xff) << 24) | (((col >> 8) & 0xff) << 16) | (((col >> 16) & 0xff) << 8) | (col >> 24);
    const ScreenMap m(r);
    const int half = s0 / 2;  // cut toward zero, as (a + (a >> 31)) >> 1
    const int cx = (red ? 0x9180 : 0x7880) - half, cy = red ? 0x7c20 : 0x83f0;
    // Its scissor: the field's lines 23 to 204, across the screen.
    const float top = 46.f, bottom = 410.f;
    const float u0 = red ? 16.f : 0.f;
    const float in[4] = {(u0 + 0.5f) / 32.f, 0.5f / 16.f, (u0 + 15.5f) / 32.f, 15.5f / 16.f};
    int rx = 0x2440, ry = 0xb40;
    for (int ring = 0; ring < 4; ++ring) {
        for (int k = 0; k < 4; ++k) {
            const int x = (k & 1) ? cx + rx : cx - rx, y = (k & 2) ? cy + ry : cy - ry;
            // From the centre (UV 15.5) out to the corner (UV 0).
            float xa = float(cx) / 16.f - 1728.f, xb = float(x) / 16.f - 1728.f;
            float ya = (float(cy) / 16.f - 1936.f) * 2.f, yb = (float(y) / 16.f - 1936.f) * 2.f;
            float ua = 15.5f, ub = 0.f, va = 15.5f, vb = 0.f;
            if (xa > xb) { std::swap(xa, xb); std::swap(ua, ub); }
            if (ya > yb) { std::swap(ya, yb); std::swap(va, vb); }
            // Clip to the scissor, keeping the texture where it was.
            if (yb <= top || ya >= bottom) continue;
            if (ya < top) { va += (vb - va) * (top - ya) / (yb - ya); ya = top; }
            if (yb > bottom) { vb = va + (vb - va) * (bottom - ya) / (yb - ya); yb = bottom; }
            quad(r, m, Renderer::kSeq1, Renderer::kBlendAdd, xa, ya, xb, yb, (u0 + ua) / 32.f, va / 16.f,
                 (u0 + ub) / 32.f, vb / 16.f, in, hud);
        }
        rx = int(float(rx) - 1856.f);
        ry = int(float(ry) - 576.f);
    }
}

// F_249f28: the grid on a floor, ST/Q, multiplying what is under it by the grid's alpha
// (ALPHA 0x89: Cd * As). Q changes with the line only, so each line of the field is affine.
void TitleScreen::drawFloor(Renderer& r, int s0) const {
    const ScreenMap m(r);
    const float cx = float(0x8000 - s0) / 16.f - 1728.f;
    const float xl = cx - 820.f, xr = cx + 820.f;
    const float yt = 23.f, yb = 203.f;  // field lines
    const int lines = 90;
    for (int i = 0; i < lines; ++i) {
        const float f0 = float(i) / lines, f1 = float(i + 1) / lines;
        const float q0 = 0.36f + (0.6f - 0.36f) * f0, q1 = 0.36f + (0.6f - 0.36f) * f1;
        const float t0 = 0.49f + (4.99f - 0.49f) * f0, t1 = 0.49f + (4.99f - 0.49f) * f1;
        const float y0 = (yt + (yb - yt) * f0) * 2.f, y1 = (yt + (yb - yt) * f1) * 2.f;
        const float uL0 = -5.f / q0, uR0 = 5.f / q0, uL1 = -5.f / q1, uR1 = 5.f / q1;
        const float v0 = t0 / q0, v1 = t1 / q1;
        const uint32_t white = 0x80808080u;
        const Renderer::HudCorner a{m.x(xl), m.y(y0), uL0, v0, white, {kOpen[0], kOpen[1], kOpen[2], kOpen[3]}};
        const Renderer::HudCorner b{m.x(xr), m.y(y0), uR0, v0, white, {kOpen[0], kOpen[1], kOpen[2], kOpen[3]}};
        const Renderer::HudCorner c{m.x(xl), m.y(y1), uL1, v1, white, {kOpen[0], kOpen[1], kOpen[2], kOpen[3]}};
        const Renderer::HudCorner d{m.x(xr), m.y(y1), uR1, v1, white, {kOpen[0], kOpen[1], kOpen[2], kOpen[3]}};
        const Renderer::HudCorner tri[6] = {a, b, c, c, b, d};
        r.hudTriangles(Renderer::kSeq2, Renderer::kBlendMul, tri, 6);
    }
}

void TitleScreen::draw(Renderer& r) const {
    if (!active_) return;
    const ScreenMap m(r);
    const float fw = float(r.width()), fh = float(r.height());
    const int s3 = counter_ - 30;
    r.beginHud();
    if (s3 < 0) {
        r.rect(0, 0, fw, fh, 0x000000ffu);
        r.endHud();
        return;
    }
    const int s2 = (s3 + 570) % 1800;
    const int s0 = 12800 - s2 * 9600 / 900;

    // F_249c48's second pass: the 16x16 grid magnified to 64x64, scrolled by s2 * 192 / 30
    // sixteenths of a texel, filtered as the GS does (4-bit fractions). The floor uses its alpha.
    if (!gridReady_) {
        const int lo = s2 * 192 / 30;
        const int u0 = (~lo) & 255;  // sixteenths
        Page& g = const_cast<Page&>(grid_);
        for (int py = 0; py < 64; ++py) {
            for (int px = 0; px < 64; ++px) {
                const int uu = u0 + px * 4 - 8, vv = 8 + py * 4 - 8;  // u - 0.5 in sixteenths
                const int x0 = uu >> 4, y0 = vv >> 4, fx = uu & 15, fy = vv & 15;
                const int a = gridTexel(x0 & 15, y0 & 15), b = gridTexel((x0 + 1) & 15, y0 & 15);
                const int c = gridTexel(x0 & 15, (y0 + 1) & 15), d = gridTexel((x0 + 1) & 15, (y0 + 1) & 15);
                const int al = ((a * (16 - fx) + b * fx) * (16 - fy) + (c * (16 - fx) + d * fx) * fy) >> 8;
                // Stored for a blend of dst * (rgb + a): what is past 1 goes into the colour.
                const uint32_t over = uint32_t(std::max(0, al - 128) * 255 / 128);
                const uint32_t under = uint32_t(std::min(al, 128) * 255 / 128);
                g.px[size_t(py) * 64 + size_t(px)] = over | (over << 8) | (over << 16) | (under << 24);
            }
        }
        r.updateHudPage(Renderer::kSeq2, g);
        gridReady_ = true;
    }

    r.rect(0, 0, fw, fh, 0x000000ffu);
    drawGlow(r, false, s2, s0);
    drawGlow(r, true, s2, s0);
    drawFloor(r, s0);

    // F_2496e0: each sprite fades in over 30 frames from its start; PRESS START BUTTON then
    // blinks on a period of 80.
    for (int i = 0; i < 4; ++i) {
        const Sprite& sp = sprites_[i];
        int a = s3 - sp.start;
        if (a <= 0) continue;
        if (i == 3) {
            a %= 80;
            if (a >= 41) a = 80 - a;
        }
        const int alpha = a < 30 ? (a << 7) / 30 : 0x80;
        const float in[4] = {sp.u0 / kAtlasW, sp.v0 / kAtlasH, sp.u1 / kAtlasW, sp.v1 / kAtlasH};
        quad(r, m, Renderer::kSeq0, Renderer::kBlendAlpha, sp.x0, sp.y0, sp.x1, sp.y1,
             sp.u0 / kAtlasW, sp.v0 / kAtlasH, sp.u1 / kAtlasW, sp.v1 / kAtlasH, in,
             0x80808000u | uint32_t(alpha));
    }

    // F_24a058: black bands, each with 6 lines of the field fading out toward the middle.
    band(r, m, 0, 46, 0x80, 0x80);
    band(r, m, 46, 58, 0x80, 0);
    band(r, m, 406, 448, 0x80, 0x80);
    band(r, m, 394, 406, 0, 0x80);
    band(r, m, 448, fh / m.s, 0x80, 0x80);

    // F_21e9b0: the first 180 frames fade in from black.
    if (s3 < 180) band(r, m, 0, fh / m.s, 128 - (s3 << 7) / 180, 128 - (s3 << 7) / 180);
    // F_25a210: the fade out, drawn after the rest.
    if (fade_ > 0) band(r, m, 0, fh / m.s, fade_, fade_);
    r.endHud();
}

}  // namespace rrv
