#include "game/sequence.h"

#include <algorithm>
#include <cmath>
#include <cstring>

#include "data/bytes.h"

namespace rrv {
namespace {

float clamp01(float v) { return v < 0.f ? 0.f : v > 1.f ? 1.f : v; }
uint8_t clampByte(int v) { return uint8_t(v < 0 ? 0 : v > 255 ? 255 : v); }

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

uint32_t gsTexCol(int r, int g, int b, int a) {
    return (uint32_t(clampByte(r)) << 24) | (uint32_t(clampByte(g)) << 16) | (uint32_t(clampByte(b)) << 8) | uint32_t(clampByte(a));
}

// PS2 untextured primitives supply 0..255 RGB directly; Renderer multiplies kArt (1.0) by colour*2.
uint32_t gsSolidCol(int r, int g, int b, int a) {
    return gsTexCol(std::min(128, (r + 1) >> 1), std::min(128, (g + 1) >> 1), std::min(128, (b + 1) >> 1), std::min(128, a));
}

void drawSolidRect(Renderer& r, const ScreenMap& m, float x0, float y0, float x1, float y1,
                   uint32_t c00, uint32_t c10, uint32_t c11, uint32_t c01,
                   Renderer::HudBlend blend = Renderer::kBlendAlpha) {
    const Vec3 at[4] = {{m.sx(x0), m.sy(y0), 0}, {m.sx(x1), m.sy(y0), 0}, {m.sx(x1), m.sy(y1), 0}, {m.sx(x0), m.sy(y1), 0}};
    const uint32_t cols[4] = {c00, c10, c11, c01};
    r.hudFan(at, cols, 4, blend);
}

void drawSolidRect(Renderer& r, const ScreenMap& m, float x0, float y0, float x1, float y1, uint32_t c,
                   Renderer::HudBlend blend = Renderer::kBlendAlpha) {
    drawSolidRect(r, m, x0, y0, x1, y1, c, c, c, c, blend);
}

void drawTexturedQuad(Renderer& r, const ScreenMap& m, Renderer::HudPage page, Renderer::HudBlend blend,
                      float x0, float y0, float x1, float y1,
                      float u0, float v0, float u1, float v1,
                      float c0, float r0, float c1, float r1, float pw, float ph, uint32_t colour) {
    const float sx0 = m.sx(x0), sy0 = m.sy(y0), sx1 = m.sx(x1), sy1 = m.sy(y1);
    const float in[4] = {c0 / pw, r0 / ph, c1 / pw, r1 / ph};
    auto corner = [&](bool right, bool low) {
        return Renderer::HudCorner{right ? sx1 : sx0, low ? sy1 : sy0, (right ? u1 : u0) / pw, (low ? v1 : v0) / ph, colour, {in[0], in[1], in[2], in[3]}};
    };
    const Renderer::HudCorner a = corner(false, false), b = corner(true, false), c = corner(false, true), d = corner(true, true);
    const Renderer::HudCorner tri[6] = {a, b, c, c, b, d};
    r.hudTriangles(page, blend, tri, 6);
}

void drawRegion(Renderer& r, const ScreenMap& m, Renderer::HudPage page, Renderer::HudBlend blend,
                const SeqRegion& reg, int pw, int ph, float x0, float y0, float x1, float y1, uint32_t colour) {
    const float u0 = float(reg.x), v0 = float(reg.y), u1 = float(reg.x + reg.w), v1 = float(reg.y + reg.h);
    const float mx = reg.w > 1 ? 0.5f : 0.f;
    const float my = reg.h > 1 ? 0.5f : 0.f;
    drawTexturedQuad(r, m, page, blend, x0, y0, x1, y1, u0, v0, u1, v1, u0 + mx, v0 + my, u1 - mx, v1 - my, float(pw), float(ph), colour);
}

// GS 1/16x, 1/8y origin -> screen 640x448 coords.
float gsToScreenX(int32_t gsX16) { return float(gsX16 - 27648) / 16.f; }
float gsToScreenY(int32_t gsY8) { return float(gsY8 - 30976) / 8.f; }

// F_242f88 linear RGBA lerp on PS2 components (0..128 per channel).
uint32_t lerpGsCol(uint32_t a, uint32_t b, float t) {
    auto ch = [&](int s) {
        const int ca = int((a >> s) & 0xffu);
        const int cb = int((b >> s) & 0xffu);
        return clampByte(int(std::floor(float(ca) + float(cb - ca) * t)));
    };
    return (uint32_t(ch(24)) << 24) | (uint32_t(ch(16)) << 16) | (uint32_t(ch(8)) << 8) | uint32_t(ch(0));
}

int fontAdvance(const SeqFont& f, char ch) {
    const int idx = int(uint8_t(ch)) - 32;
    if (idx < 0 || idx >= 96) return 0;
    return f.advance[idx];
}

int measureSeqText(const SeqFont& f, const char* s) {
    int w = 0;
    bool cells = false;
    for (; *s; ++s) {
        if (*s == '\x07') cells = !cells;
        else if (cells) w += f.cellW - 4;
        else w += fontAdvance(f, *s);
    }
    return w;
}

void drawSeqText(Renderer& r, const ScreenMap& m, Renderer::HudPage page, Renderer::HudBlend blend,
                 const SeqFont& f, int pw, int ph, float x, float y, const char* s, uint32_t colour,
                 float& outEndX, float& outEndY, int subBottomRow = 0, float lineStepY = 0.f) {
    bool cells = false;
    float cx = x, cy = y;
    for (const char* p = s; *p; ++p) {
        const uint8_t u = uint8_t(*p);
        if (u == 7) { cells = !cells; continue; }
        if (u == '\n') {
            cx = 100.f;  // F_250858: li t2, 29248 -> (29248-27648)/16 = 100
            cy += lineStepY > 0.f ? lineStepY : float(f.cellH);
            continue;
        }
        const int g = int(u) - 32;
        if (g < 0 || g >= 96) continue;
        const int adv = f.advance[g];
        if (g != 0) {
            const float gx = cells ? cx + float(f.cellW - adv) * 0.5f : cx;
            const int col = g % f.columns;
            const int row = g / f.columns;
            const float u0 = float(f.sheet.x + col * f.cellW);
            const float v0 = float(f.sheet.y + row * f.cellH);
            const float u1 = u0 + float(f.cellW);
            const float v1 = v0 + float(f.cellH - subBottomRow);
            drawTexturedQuad(r, m, page, blend, gx, cy, gx + float(f.cellW), cy + float(f.cellH),
                             u0 + 0.5f, v0 + 0.5f, u1, v1 + 0.5f, u0 + 0.5f, v0 + 0.5f, u1 - 0.5f, v1 - 0.5f,
                             float(pw), float(ph), colour);
        }
        cx += cells ? float(f.cellW - 4) : float(adv);
    }
    outEndX = cx;
    outEndY = cy;
}

}  // namespace

void SeqSlidePlayer::reset() {
    for (Slot& s : slots_) s = {};
    timelineAt_ = 0;
    nextSlot_ = 0;
}

void SeqSlidePlayer::update(int frame, const std::vector<SeqSlideEntry>& timeline, const SequenceBundle& bundle, Renderer& r, bool& finished) {
    if (timelineAt_ < timeline.size() && frame == timeline[timelineAt_].startFrame) {
        const SeqSlideEntry& e = timeline[timelineAt_++];
        if (e.inFrames < 0) {
            finished = true;
            return;
        }
        Page page;
        if (bundle.decodeSlide(e.part, e.tex0, e.w, e.h, page)) {
            r.setHudPage(Renderer::HudPage(Renderer::kSeq0 + nextSlot_), page);
        }
        const int total = std::max(1, e.inFrames + e.holdFrames + e.outFrames);
        Slot& s = slots_[nextSlot_];
        s = {true, e.inFrames, std::max(1, e.inFrames), e.holdFrames, e.outFrames, std::max(1, e.outFrames),
             e.w, e.h, e.x0, e.y0, (e.x1 - e.x0) / float(total), (e.y1 - e.y0) / float(total), 0.f};
        nextSlot_ = (nextSlot_ + 1) % 3;
    }

    float sum = 0.f;
    for (Slot& s : slots_) {
        if (!s.active) { s.alpha = 0.f; continue; }
        if (s.inRem > 0) {
            s.alpha = float(s.inTot - s.inRem) / float(s.inTot);
            --s.inRem;
        } else if (s.holdRem > 0) {
            s.alpha = 1.f;
            --s.holdRem;
        } else if (s.outRem > 0) {
            s.alpha = float(s.outRem) / float(s.outTot);
            --s.outRem;
        } else {
            s.active = false;
            s.alpha = 0.f;
        }
        sum += s.alpha;
    }
    if (sum > 1.f) {
        for (Slot& s : slots_) s.alpha /= sum;
    }
    for (Slot& s : slots_) {
        if (!s.active) continue;
        s.x += s.dx;
        s.y += s.dy;
    }
}

void SeqSlidePlayer::draw(Renderer& r, float masterAlpha, float zoom) const {
    const ScreenMap m(r);
    for (int i = 0; i < 3; ++i) {
        const Slot& s = slots_[i];
        if (!s.active || s.alpha <= 0.f || masterAlpha <= 0.f) continue;
        const int a = std::min(128, int(clamp01(s.alpha * masterAlpha) * 128.f));
        if (a <= 0) continue;
        // Intro uses (x0, y0) where y0 in table was in 1/8 GS units (2*y0 pixels).
        const float cx = 320.f + s.x;
        const float cy = 224.f + s.y;
        const float hw = float(s.w) * 0.5f * zoom;
        const float hh = float(s.h) * 0.5f * zoom;
        const SeqRegion reg{0, 0, s.w, s.h};
        drawRegion(r, m, Renderer::HudPage(Renderer::kSeq0 + i), Renderer::kBlendAdd, reg, s.w, s.h,
                   cx - hw, cy - hh, cx + hw, cy + hh, gsTexCol(128, 128, 128, a));
    }
}

bool IntroSequence::start(Disc& disc, Renderer& r) {
    stop(r);
    frame_ = 0;
    finished_ = false;
    if (!bundle_.load(disc, 908)) return false;
    Page overlayPage;
    if (!bundle_.buildIntroAtlas(disc, overlayPage, atlas_)) { bundle_.clear(); return false; }
    r.setHudPage(Renderer::kSeqOverlay, overlayPage);

    timeline_.clear();
    const uint32_t* ptrs = reinterpret_cast<const uint32_t*>(disc.table(0x301fe8));
    if (!ptrs) return false;
    for (int i = 0; i < 16; ++i) {
        const uint8_t* p = disc.table(ptrs[i]);
        if (!p) return false;
        SeqSlideEntry e;
        e.startFrame = int32_t(u64(p));
        e.inFrames = int32_t(u64(p + 8));
        e.holdFrames = int32_t(u64(p + 16));
        e.outFrames = int32_t(u64(p + 24));
        if (e.inFrames >= 0) {
            e.part = int(u64(p + 32));
            e.tex0 = u64(p + 40);
            e.w = int(u64(p + 48));
            e.h = int(u64(p + 56));
            e.x0 = float(int64_t(u64(p + 64)));
            e.x1 = float(int64_t(u64(p + 72)));
            // F_23f92c..23fd78 shifts y by 4 -> divided by 8 -> 2 * y_table pixels.
            e.y0 = float(int64_t(u64(p + 80))) * 2.f;
            e.y1 = float(int64_t(u64(p + 88))) * 2.f;
        }
        timeline_.push_back(e);
        if (e.inFrames < 0) break;
    }

    p3_.resize(18);
    const uint8_t* p3t = disc.table(0x303308);
    if (!p3t) return false;
    for (int i = 0; i < 18; ++i) {
        const uint8_t* e = p3t + size_t(i) * 48;
        p3_[i] = {u32(e + 8), u32(e + 12), u16(e + 16), u16(e + 18), u16(e + 20), u16(e + 22),
                  u32(e + 32), u32(e + 36), u32(e + 40), u32(e + 44)};
    }

    p4Phase1_.resize(8);
    const uint8_t* p4a = disc.table(0x303668);
    if (!p4a) return false;
    for (int i = 0; i < 8; ++i) {
        const uint8_t* e = p4a + size_t(i) * 24;
        p4Phase1_[i] = {u32(e + 16), u32(e + 20)};
    }
    const uint8_t* p4p1 = disc.table(0x329850);
    const uint8_t* p4p2 = disc.table(0x329880);
    const uint8_t* p4p3 = disc.table(0x329890);
    const uint8_t* p4p4 = disc.table(0x3298a0);
    const uint8_t* p4ed = disc.table(0x3298b0);
    if (!p4p1 || !p4p2 || !p4p3 || !p4p4 || !p4ed) return false;
    std::memcpy(p4Pos1_, p4p1, sizeof p4Pos1_);
    std::memcpy(p4Pos2_, p4p2, sizeof p4Pos2_);
    std::memcpy(p4Pos3_, p4p3, sizeof p4Pos3_);
    std::memcpy(p4Pos4_, p4p4, sizeof p4Pos4_);
    std::memcpy(p4End_, p4ed, sizeof p4End_);

    p5_.resize(6);
    const uint8_t* p5t = disc.table(0x303788);
    const uint8_t* p5st = disc.table(0x3298c0);
    if (!p5t || !p5st) return false;
    for (int i = 0; i < 6; ++i) {
        const uint8_t* e = p5t + size_t(i) * 32;
        auto s32 = [&](int off) { return int32_t(u32(e + off)); };
        p5_[i] = {s32(16), s32(20), s32(24), s32(28), s32(16), s32(20), s32(24), s32(28)};
        // Fields +16,+20 are at 1/16x? No, 303788: +16=hw, +20=hh, +24=cx, +28=cy? Let us check disassembly!
        p5_[i] = {s32(16), s32(20), 0, 0, s32(24), s32(28), 0, 0};
    }
    std::memcpy(p5Starts_, p5st, sizeof p5Starts_);

    const uint8_t* p6 = disc.table(0x3298d8);
    if (!p6) return false;
    p6Coords_[0] = gsToScreenX(int32_t(u16(p6 + 16)));
    p6Coords_[1] = gsToScreenY(int32_t(u16(p6 + 18)));
    p6Coords_[2] = gsToScreenX(int32_t(u16(p6 + 20)));
    p6Coords_[3] = gsToScreenY(int32_t(u16(p6 + 22)));

    nowTuning_ = disc.text(0x329770);
    okText_ = disc.text(0x332558);

    djLines_.clear();
    const uint8_t* djt = disc.table(0x303298);
    if (!djt) return false;
    for (int i = 0; i < 9; ++i) {
        const uint8_t* e = djt + size_t(i) * 12;
        const char* p = reinterpret_cast<const char*>(disc.table(u32(e + 8)));
        djLines_.push_back({int(u32(e)), int(u32(e + 4)), p ? std::string(p) : std::string()});
    }

    jpSubs_.clear();
    const uint8_t* jpt = disc.table(0x329780);
    if (!jpt) return false;
    for (int i = 0; i < 26; ++i) {
        const uint8_t* e = jpt + size_t(i) * 8;
        const int yRaw = int(u16(e + 6));
        jpSubs_.push_back({int(u32(e)), int(int16_t(u16(e + 4))), float(yRaw - 30976) / 8.f, float(yRaw + 136 - 30976) / 8.f});
    }

    slides_.reset();
    return true;
}

void IntroSequence::stop(Renderer& r) {
    bundle_.clear();
    for (int i = Renderer::kSeq0; i <= Renderer::kSeqFont; ++i) r.clearHudPage(Renderer::HudPage(i));
    finished_ = false;
}

void IntroSequence::step(Renderer& r) {
    if (finished_) return;
    slides_.update(frame_, timeline_, bundle_, r, finished_);
    ++frame_;
}

void IntroSequence::draw(Renderer& r) const {
    if (!bundle_.ready()) return;
    const ScreenMap m(r);
    const int f = frame_;

    // Pass 1 (bucket f00040): 3-slot crossfading slides (already single-pass progressive).
    slides_.draw(r, 1.f, 1.f);

    // Pass 2 (bucket f00100): animated overlays clipped inside y = 96..352 by the letterbox bars.
    auto drawRg = [&](const SeqRegion& reg, float x0, float y0, float x1, float y1, uint32_t col, Renderer::HudBlend b = Renderer::kBlendAlpha) {
        drawRegion(r, m, Renderer::HudPage::kSeqOverlay, b, reg, atlas_.pageW, atlas_.pageH, x0, y0, x1, y1, col);
    };

    // Part 3 (F_24b5d0): frames [834, 1440)
    if (f >= 834 && f < 1440) {
        const int t = f - 834;
        for (int i = 0; i < 18; ++i) {
            const int s0 = t - 6 * i;
            if (t < 152 && s0 >= 0) {
                const P3Item& e = p3_[i];
                if (s0 < 30) {
                    const float sc = float(30 - s0) * 0.06666667f + 1.f;
                    const float cx = gsToScreenX(int32_t(e.cx0)), cy = gsToScreenY(int32_t(e.cy0));
                    const float hw = float(e.hw0) * sc / 16.f, hh = float(e.hh0) * sc / 8.f;
                    drawRg(atlas_.p3A[i], cx - hw, cy - hh, cx + hw, cy + hh, gsTexCol(128, 128, 128, s0 * 128 / 30));
                } else {
                    const int s = s0 - 30;
                    if (s < 20) {
                        const float cx = gsToScreenX(int32_t(e.cx0)), cy = gsToScreenY(int32_t(e.cy0));
                        const float hw = float(e.hw0) / 16.f, hh = float(e.hh0) / 8.f;
                        drawRg(atlas_.p3A[i], cx - hw, cy - hh, cx + hw, cy + hh, gsTexCol(128, 128, 128, (20 - s) * 128 / 20));
                    }
                    const int bAlpha = s0 == 30 ? 0 : (s0 < 50 ? (s0 - 30) * 128 / 20 : 128);
                    if (s0 >= 31 && bAlpha > 0) {
                        const float x0 = gsToScreenX(int32_t(e.xy0b & 0xffffu)), y0 = gsToScreenY(int32_t(e.xy0b >> 16));
                        const float x1 = gsToScreenX(int32_t(e.xy1b & 0xffffu)), y1 = gsToScreenY(int32_t(e.xy1b >> 16));
                        drawRg(atlas_.p3B[i], x0, y0, x1, y1, gsTexCol(128, 128, 128, bAlpha));
                    }
                }
            } else if (t >= 152) {
                int a = 128;
                const int d = t - 176;
                if (d > 0) a = std::max(0, 128 - d * 128 / 120);
                if (a > 0) {
                    const P3Item& e = p3_[i];
                    const float x0 = gsToScreenX(int32_t(e.xy0b & 0xffffu)), y0 = gsToScreenY(int32_t(e.xy0b >> 16));
                    const float x1 = gsToScreenX(int32_t(e.xy1b & 0xffffu)), y1 = gsToScreenY(int32_t(e.xy1b >> 16));
                    drawRg(atlas_.p3B[i], x0, y0, x1, y1, gsTexCol(128, 128, 128, a));
                }
            }
        }
    }

    // Part 4 (F_24bf78 / F_24ba30): frames [3000, 3720)
    if (f >= 3000 && f < 3720) {
        const int t = f - 3000;
        int sidx = 0;
        for (int k = 0; k < 3; ++k) {
            const int start = p4Pos1_[k * 4 + 0];
            const int inD = p4Pos1_[k * 4 + 1];
            const int outD = p4Pos1_[k * 4 + 2];
            const int dur = p4Pos1_[k * 4 + 3];
            const int cnt = p4Pos2_[k];
            const int dt = t - start;
            if (dt > 0 && dt < dur) {
                int a = 128;
                if (dt < inD) a = dt * 128 / std::max(1, inD);
                else if (dt > dur - outD) a = std::max(0, (dur - dt) * 128 / std::max(1, outD));
                const uint32_t col = gsTexCol(128, 128, 128, a);
                for (int n = 0; n < cnt && sidx + n < 8; ++n) {
                    const P4Item& it = p4Phase1_[sidx + n];
                    drawRg(atlas_.p4Phase1[sidx + n],
                           gsToScreenX(int32_t(it.xy0 & 0xffffu)), gsToScreenY(int32_t(it.xy0 >> 16)),
                           gsToScreenX(int32_t(it.xy1 & 0xffffu)), gsToScreenY(int32_t(it.xy1 >> 16)), col);
                }
            }
            sidx += cnt;
        }
        const int a3 = t - 420;
        const float wInterp = a3 <= 0 ? 0.f : a3 >= 100 ? 1.f : (std::sin(float(a3) * 0.0314159282f - 1.57079637f) + 1.f) * 0.5f;
        auto xCol = [&](int k) {
            return (float(p4Pos3_[k]) + float(p4Pos4_[k] - p4Pos3_[k]) * wInterp) / 16.f;
        };
        if (t < 520) {
            const float x0 = xCol(0);
            if (t > 60) {
                const int a = t < 120 ? (t - 60) * 128 / 60 : (t >= 420 ? (520 - t) * 128 / 100 : 128);
                if (a > 0) drawRg(atlas_.p4Phase2[0], x0, 118.f, x0 + 95.f, 270.f, gsTexCol(128, 128, 128, a));
            }
            if (t <= 120) {
                const int a = t < 60 ? t * 128 / 60 : 128;
                if (a > 0) drawRg(atlas_.p4Phase2[1], x0, 118.f, x0 + 95.f, 270.f, gsTexCol(128, 128, 128, a));
            }
        }
        if (t >= 421) {
            const int outB = t - 660;
            for (int k = 0; k < 4; ++k) {
                const int st = p4End_[k];
                if (t < st) continue;
                int a = outB >= 0 ? std::max(0, (720 - t) * 128 / 60) : 128;
                if (outB < 0 && t < 520) a = std::min(128, (t - st) * 128 / std::max(1, 520 - st));
                if (a <= 0) continue;
                const float x0 = xCol(k);
                const uint32_t col = gsTexCol(128, 128, 128, a);
                drawRg(atlas_.p4Phase2[0], x0, 118.f, x0 + 95.f, 270.f, col);
                drawRg(atlas_.p4Phase2[2], x0, 118.f, x0 + 95.f, 270.f, col);
            }
        }
    }

    // Part 5 (F_24c390 / F_24c008): frames [3720, 5400)
    if (f >= 3720 && f < 5400) {
        const int t = f - 3720;
        if (t < 960) {
            for (int s3 = 0; s3 < 5; ++s3) {
                const int dt = t - p5Starts_[s3];
                if (dt < 0) continue;
                int alpha = dt < 120 ? dt * 128 / 120 : 128;
                if (s3 < 2 && dt > 240) {
                    const int k = s3 == 0 ? 26 : 64;
                    alpha = alpha + (k - alpha) * std::min(120, dt - 240) / 120;
                }
                if (s3 < 4 && t > 720) alpha = std::max(0, alpha - alpha * (t - 720) / 120);
                if (alpha <= 0) continue;
                const SeqRegion& reg = atlas_.p5[s3];
                float x0 = 0.f, y0 = 0.f;
                if (s3 == 0) { x0 = 174.f; y0 = 172.f; }
                else if (s3 == 1) { x0 = 0.f; y0 = 90.f; }
                else if (s3 == 2) { x0 = 0.f; y0 = 208.f; }
                else if (s3 == 3) { x0 = 238.f; y0 = 133.f; }
                else { x0 = 238.f; y0 = 133.f; }
                // Apply slide-in on s3 < 2 during dt < 240 (`24c178`).
                if (s3 < 2 && dt < 240) {
                    if (s3 == 0) y0 = 172.f + (240 - dt) * 110.f / 240.f;
                    else y0 = 90.f + (240 - dt) * 82.f / 240.f;
                }
                drawRg(reg, x0, y0, x0 + float(reg.w), y0 + float(reg.h), gsTexCol(128, 128, 128, alpha));
            }
        } else if (t < 1080) {
            const int s0 = t - 960;
            const int alpha = std::max(0, 128 - s0 * 128 / 120);
            const float sc = 0.5f + float(s0) * 0.0125f;
            const SeqRegion& reg = atlas_.p5[5];
            const float cx = 320.f, cy = (1992.f - float(s0) * 88.f / 120.f) / 8.f;
            const float hw = float(reg.w) * 0.5f * sc, hh = float(reg.h) * 0.5f * sc;
            if (alpha > 0) drawRg(reg, cx - hw, cy - hh, cx + hw, cy + hh, gsTexCol(128, 128, 128, alpha));
        }
    }

    // Part 6 (F_24c4c0 / F_24c420): frames [5400, 5880) ("The city is yours.")
    if (f >= 5400 && f < 5880) {
        const int s = f - 5400;
        if (s < 420) {
            const int alpha = s <= 300 ? 128 : (420 - s) * 128 / 120;
            if (alpha > 0) {
                drawRg(atlas_.p6, p6Coords_[0], p6Coords_[1], p6Coords_[2], p6Coords_[3], gsTexCol(128, 128, 128, alpha));
            }
        }
    }

    // Pass 3 (bucket f00110) in hardware LIFO execution order:
    // 1) F_243328(52, 0): subtle black dim 0x00000034 across screen
    drawSolidRect(r, m, 0.f, 0.f, 640.f, 448.f, gsSolidCol(0, 0, 0, 0x34));

    // 2) F_24a598: flash (5340..5460) and DJ English typewriter text + cursor (frame <= 5460)
    if (f <= 5460) {
        int masterTextAlpha = 112;
        if (f > 5340) {
            const int s2 = f < 5401 ? f - 5340 : 120 - (f - 5340);
            const int fA = clampByte(s2 * 255 / 60);
            // F_24a4e8: y = 96..352 band flash
            drawSolidRect(r, m, 0.f, 96.f, 640.f, 352.f, gsTexCol(128, 128, 128, fA / 2));
            masterTextAlpha = (60 - s2) * 128 / 60;
        }
        int endX = 13, endY = 99;
        bool typingPartial = false;
        auto drawBlock = [&](int x, int y, const std::string& txt, int rgbMain, int rgbShad, int a) {
            float ex = float(x), ey = float(y);
            drawSeqText(r, m, Renderer::kSeqOverlay, Renderer::kBlendAlpha, atlas_.font10, atlas_.pageW, atlas_.pageH,
                        float(x + 1), float(y + 1), txt.c_str(), gsTexCol(rgbShad, rgbShad, rgbShad, a), ex, ey, 0, 11.f);
            drawSeqText(r, m, Renderer::kSeqOverlay, Renderer::kBlendAlpha, atlas_.font10, atlas_.pageW, atlas_.pageH,
                        float(x), float(y), txt.c_str(), gsTexCol(rgbMain, rgbMain, rgbMain, a), ex, ey, 0, 11.f);
            return std::pair<int, int>{int(ex), int(ey)};
        };

        if (f < 360) {
            const int subLen = std::max(0, std::min(int(nowTuning_.size()), (f % 40 + 3) / 4));
            std::string sub = nowTuning_.substr(0, size_t(subLen));
            if (subLen < 10) typingPartial = true;
            drawBlock(13, 99, sub, 0x70, 0x18, 0x60);
            endX = 13 + measureSeqText(atlas_.font10, sub.c_str());
            endY = 99;
        } else if (f >= 600 && f < 690) {
            const int s0 = f - 600;
            const int prefixW = measureSeqText(atlas_.font10, nowTuning_.c_str());
            std::string sub = s0 < 12 ? okText_.substr(0, size_t(std::max(0, (f - 597) / 4))) : okText_;
            if (s0 < 12) typingPartial = true;
            drawBlock(13 + prefixW, 99, sub, 0x70, 0x18, 0x60);
            endX = 13 + prefixW + measureSeqText(atlas_.font10, sub.c_str());
        } else {
            for (const DjLine& d : djLines_) {
                if (f >= d.start && f < d.end) {
                    const int dt = f - d.start;
                    const int dur = d.end - d.start;
                    const int a = dt > dur - 30 ? masterTextAlpha * (dur - dt) / 30 : masterTextAlpha;
                    const size_t chars = size_t(std::max(0, dt / 2));
                    std::string vis = chars < d.text.size() ? d.text.substr(0, chars) : d.text;
                    if (chars < d.text.size()) typingPartial = true;
                    int ly = 99;
                    size_t pos = 0;
                    for (;;) {
                        const size_t nl = vis.find('\n', pos);
                        std::string seg = nl == std::string::npos ? vis.substr(pos) : vis.substr(pos, nl - pos);
                        auto p = drawBlock(13, ly, seg, 0x70, 0x18, a);
                        endX = p.first;
                        endY = p.second;
                        if (nl == std::string::npos) break;
                        pos = nl + 1;
                        ly += 11;
                        if (pos == vis.size()) { endX = 13; endY = ly; break; }
                    }
                    break;
                }
            }
        }
        int curA = 0;
        if (typingPartial) curA = (f & 1) ? 0 : 128;
        else if ((f % 40) < 20) curA = masterTextAlpha;
        if (f < 5400 && curA > 0) {
            drawSolidRect(r, m, float(endX), float(endY), float(endX + 8), float(endY + 10), gsSolidCol(0x30, 0x30, 0x30, curA));
            drawSolidRect(r, m, float(endX - 1), float(endY - 1), float(endX + 7), float(endY + 9), gsSolidCol(0xe0, 0xe0, 0xe0, curA));
        }
    }

    // 3) F_24af60: 64 green horizontal scanlines across y = 96..348 step 4
    int barA = 8;
    if (f < 120) barA = f / 15;
    else if (f > 5760) barA = std::max(0, (5880 - f) / 15);
    if (barA > 0) {
        const uint32_t lc = gsSolidCol(0x3d, 0xa9, 0x55, barA);
        for (int y = 96; y <= 348; y += 4) drawSolidRect(r, m, 0.f, float(y), 640.f, float(y) + 1.f, lc);
    }

    // 4) F_24ab68: black top and bottom letterbox bars (y = 0..96 and 352..448)
    drawSolidRect(r, m, 0.f, 0.f, 640.f, 96.f, gsSolidCol(0, 0, 0, 128));
    drawSolidRect(r, m, 0.f, 352.f, 640.f, 448.f, gsSolidCol(0, 0, 0, 128));

    // 5) F_24abe0: top-right introduction / DJ. >> Ken AYUGAI logo (frame > 480)
    if (f > 480 && f < 5880) {
        const int t = f - 480;
        const int a = t < 90 ? t * 128 / 90 : (t > 5280 ? std::max(0, (5400 - t) * 128 / 120) : 128);
        if (a > 0) drawRg(atlas_.logo, 336.f, 32.f, 632.f, 88.f, gsTexCol(128, 128, 128, a));
    }

    // 6) F_24ace0: 26 Japanese subtitle lines on bottom letterbox
    for (size_t i = 0; i < jpSubs_.size(); ++i) {
        const JpSub& s = jpSubs_[i];
        const int dt = f - s.start;
        if (dt < 0 || dt >= s.dur) continue;
        int a = 128;
        if (dt < 30) a = dt * 128 / 30;
        else if (s.dur - 30 < dt) a = std::max(0, (s.dur - dt) * 128 / 30);
        if (a > 0) drawRg(atlas_.jpSub[i], 160.f, s.y0, 480.f, s.y1, gsTexCol(128, 128, 128, a));
    }

    // Mask 16:9 widescreen sidebars cleanly outside the 4:3 frame.
    const uint32_t pillar = gsSolidCol(0, 0, 0, 128);
    drawSolidRect(r, m, -320.f, 0.f, 0.f, 448.f, pillar);
    drawSolidRect(r, m, 640.f, 0.f, 960.f, 448.f, pillar);
}

bool EndingSequence::start(Disc& disc, Renderer& r) {
    stop(r);
    frame_ = 0;
    finished_ = false;
    fadeEnv_ = {};
    fadeAt_ = zoomAt_ = 0;
    zoomActive_ = false;
    masterAlpha_ = 1.f;
    zoom_ = 1.f;

    if (!bundle_.load(disc, 900)) return false;
    Page ovPage, fontPage;
    if (!bundle_.buildEndingAtlases(disc, ovPage, fontPage, atlas_)) { bundle_.clear(); return false; }
    r.setHudPage(Renderer::kSeqOverlay, ovPage);
    r.setHudPage(Renderer::kSeqFont, fontPage);

    timeline_.clear();
    const uint32_t* ptrs = reinterpret_cast<const uint32_t*>(disc.table(0x2fb4a8));
    if (!ptrs) return false;
    for (int i = 0; i < 128; ++i) {
        const uint8_t* p = disc.table(ptrs[i]);
        if (!p) return false;
        SeqSlideEntry e;
        e.startFrame = int32_t(u64(p));
        e.inFrames = int32_t(u64(p + 8));
        e.holdFrames = int32_t(u64(p + 16));
        e.outFrames = int32_t(u64(p + 24));
        if (e.inFrames >= 0) {
            e.part = int(u64(p + 32));
            e.tex0 = u64(p + 40);
            e.w = int(u64(p + 48));
            e.h = int(u64(p + 56));
        }
        timeline_.push_back(e);
        if (e.inFrames < 0) break;
    }

    fadeKeys_.clear();
    const uint32_t* fptrs = reinterpret_cast<const uint32_t*>(disc.table(0x2fb650));
    if (!fptrs) return false;
    for (int i = 0; i < 6; ++i) {
        const uint8_t* p = disc.table(fptrs[i]);
        if (!p) break;
        fadeKeys_.push_back({int(int64_t(u64(p))), int(int64_t(u64(p + 8))), int(int64_t(u64(p + 16))), int(int64_t(u64(p + 24)))});
    }

    zoomKeys_.clear();
    const uint32_t* zptrs = reinterpret_cast<const uint32_t*>(disc.table(0x2fb670));
    if (!zptrs) return false;
    for (int i = 0; i < 4; ++i) {
        const uint8_t* p = disc.table(zptrs[i]);
        if (!p) break;
        const int dur = int(int64_t(u64(p + 8)));
        if (dur < 0) break;
        zoomKeys_.push_back({int(int64_t(u64(p))), dur, int(int64_t(u64(p + 16))), int(int64_t(u64(p + 24)))});
    }

    const uint8_t* e1c0 = disc.table(0x3201c0);
    const uint8_t* e1e0 = disc.table(0x3201e0);
    const uint8_t* e200 = disc.table(0x320200);
    const uint8_t* e3018 = disc.table(0x303018);
    const uint8_t* loff = disc.table(0x320248);
    const uint8_t* st = disc.table(0x320258);
    if (!e1c0 || !e1e0 || !e200 || !e3018 || !loff || !st) return false;

    c1c0_w_ = float(int32_t(u32(e1c0 + 16))) / 16.f;
    c1c0_h_ = float(int32_t(u32(e1c0 + 20))) / 8.f;
    c1e0_hw_ = float(int32_t(u32(e1e0 + 16))) / 16.f;
    c1e0_hh_ = float(int32_t(u32(e1e0 + 20))) / 8.f;
    c1e0_cx_ = float(int32_t(u32(e1e0 + 24))) / 16.f;
    c1e0_cy_ = float(int32_t(u32(e1e0 + 28))) / 8.f;

    for (int i = 0; i < 3; ++i) {
        const uint8_t* r = e200 + size_t(i) * 20;
        auto s16 = [&](int off) { return float(int16_t(u16(r + off))); };
        c200_[i] = {s16(8), s16(10), s16(12), s16(14), s16(16), s16(18)};
    }

    timed56_.resize(16);
    for (int i = 0; i < 16; ++i) {
        const uint8_t* r = e3018 + size_t(i) * 40;
        timed56_[i] = {int(u32(r)), int(u32(r + 4)),
                       float(int16_t(u16(r + 24))), float(int16_t(u16(r + 26))),
                       float(int16_t(u16(r + 28))), float(int16_t(u16(r + 30))),
                       float(int16_t(u16(r + 32))), float(int16_t(u16(r + 34))),
                       float(int16_t(u16(r + 36))), float(int16_t(u16(r + 38)))};
    }

    for (int i = 0; i < 8; ++i) lineOffsets_[i] = int(int16_t(u16(loff + size_t(i) * 2)));

    staff_.resize(198);
    for (int i = 0; i < 198; ++i) {
        const uint8_t* r = st + size_t(i) * 12;
        staff_[i] = {int(int16_t(u16(r))), int(int16_t(u16(r + 2))), int(int32_t(u32(r + 4))), disc.text(u32(r + 8))};
    }

    slides_.reset();
    return true;
}

void EndingSequence::stop(Renderer& r) {
    bundle_.clear();
    for (int i = Renderer::kSeq0; i <= Renderer::kSeqFont; ++i) r.clearHudPage(Renderer::HudPage(i));
    finished_ = false;
}

void EndingSequence::step(Renderer& r) {
    if (finished_) return;
    if (fadeAt_ < fadeKeys_.size() && frame_ == fadeKeys_[fadeAt_].start) {
        const EnvKey& k = fadeKeys_[fadeAt_++];
        fadeEnv_ = {true, k.dur, std::max(1, k.dur), k.hold, k.out, std::max(1, k.out), 0.f};
    }
    if (fadeEnv_.active) {
        if (fadeEnv_.inRem > 0) { fadeEnv_.val = float(fadeEnv_.inTot - fadeEnv_.inRem) / float(fadeEnv_.inTot); --fadeEnv_.inRem; }
        else if (fadeEnv_.holdRem > 0) { fadeEnv_.val = 1.f; --fadeEnv_.holdRem; }
        else if (fadeEnv_.outRem > 0) { fadeEnv_.val = float(fadeEnv_.outRem) / float(fadeEnv_.outTot); --fadeEnv_.outRem; }
        else { fadeEnv_.active = false; fadeEnv_.val = 1.f; }
    }
    masterAlpha_ = fadeEnv_.active ? fadeEnv_.val : 1.f;

    zoom_ = 1.f;
    if (zoomAt_ < zoomKeys_.size() && frame_ == zoomKeys_[zoomAt_].start) {
        const ZoomKey& k = zoomKeys_[zoomAt_++];
        zoomActive_ = true;
        zoomRem_ = k.dur;
        zoomTot_ = std::max(1, k.dur);
        zoomFrom_ = k.from;
        zoomTo_ = k.to;
    }
    if (zoomActive_) {
        const int elapsed = zoomTot_ - zoomRem_;
        zoom_ = (float(zoomFrom_ * zoomTot_) + float((zoomTo_ - zoomFrom_) * elapsed)) / float(zoomTot_ * 100);
        if (--zoomRem_ == 0) zoomActive_ = false;
    }

    slides_.update(frame_, timeline_, bundle_, r, finished_);
    ++frame_;
}

void EndingSequence::draw(Renderer& r) const {
    if (!bundle_.ready()) return;
    const ScreenMap m(r);
    const int f = frame_;

    // Pass 1 (bucket f00040): crossfading slides with master alpha + zoom.
    slides_.draw(r, masterAlpha_, zoom_);

    // Pass 2 (bucket f00100): part 56 overlays (`F_247318`).
    auto drawOv = [&](const SeqRegion& reg, float x0, float y0, float x1, float y1, uint32_t col, Renderer::HudBlend b) {
        drawRegion(r, m, Renderer::kSeqOverlay, b, reg, atlas_.overlayW, atlas_.overlayH, x0, y0, x1, y1, col);
    };

    auto drawGridMul = [&]() {
        // F_246810: tex0 510006000 (16x32) tiled across (0,0)-(640,448) using uv (0..249.6, 0..189.4).
        // Cell pitch = 640 / (249.6 / 16) = 41.0256 px wide; 448 / (189.4 / 32) = 75.69 px tall.
        const float tileW = 640.f / (249.6f / 16.f);
        const float tileH = 448.f / (189.4f / 32.f);
        const float gx0 = float(atlas_.grid.x), gy0 = float(atlas_.grid.y);
        for (int ty = 0; ty < 6; ++ty) {
            const float y0 = float(ty) * tileH;
            const float y1 = std::min(448.f, y0 + tileH);
            const float vh = (y1 - y0) / tileH * 32.f;
            for (int tx = 0; tx < 16; ++tx) {
                const float x0 = float(tx) * tileW;
                const float x1 = std::min(640.f, x0 + tileW);
                const float uw = (x1 - x0) / tileW * 16.f;
                drawTexturedQuad(r, m, Renderer::kSeqOverlay, Renderer::kBlendMul, x0, y0, x1, y1,
                                 gx0, gy0, gx0 + uw, gy0 + vh, gx0, gy0, gx0 + 16.f, gy0 + 32.f,
                                 float(atlas_.overlayW), float(atlas_.overlayH), 0x80808080u);
            }
        }
    };

    auto draw6c70 = [&](int t, int dur, int idx) {
        const Timed56& e = timed56_[idx];
        const SeqRegion& reg = atlas_.p56_timed[idx];
        const float k = dur <= 1 ? 0.f : float(t) / float(dur);
        const float cx = 320.f + (e.cx0 + e.hw0 * k) / 16.f;
        const float cy = 224.f + (e.cy0 + e.hh0 * k) / 8.f;
        const float hw = (e.cx1 + e.hw1 * k) / 16.f;
        const float hh = (e.cy1 + e.hh1 * k) / 8.f;
        const uint32_t col = gsTexCol(0x2a, 0x2a, 0x2a, 0x80);
        drawOv(reg, cx - hw, cy - hh, cx + hw, cy + hh, col, Renderer::kBlendAdd);
        drawOv(reg, cx - hw * 0.9f, cy - hh * 0.9f, cx + hw * 0.9f, cy + hh * 0.9f, col, Renderer::kBlendAdd);
    };

    // [60, 1181): F_246ea0 scrolling horizontal band
    if (f >= 60 && f < 1181) {
        const int t = f - 60;
        const int a = t < 120 ? t * 128 / 120 : 128;
        const int uRaw = int(double(t) * 11.292238596491227) & 0x1fff;
        const float uOff = float(uRaw) / 16.f;
        const float u0 = float(atlas_.band.x) + uOff, u1 = u0 + 481.25f;
        const float v0 = float(atlas_.band.y) + 0.5f, v1 = v0 + 16.f;
        drawTexturedQuad(r, m, Renderer::kSeqOverlay, Renderer::kBlendAdd, 100.f, 216.f, 540.f, 232.f,
                         u0, v0, u1, v1, float(atlas_.band.x), v0, float(atlas_.band.x + atlas_.band.w), v1,
                         float(atlas_.overlayW), float(atlas_.overlayH), gsTexCol(128, 128, 128, a));
    }

    // [1192, 1613): F_247088
    if (f >= 1192 && f < 1613) {
        const int t = f - 1192;
        if (t > 16) {
            const int m2 = (t - 16) % 56;
            const int a2 = ((m2 < 29 ? m2 : 56 - m2) * 128) / 28;
            drawOv(atlas_.p56_1c0, 144.f, 200.f, 144.f + c1c0_w_, 200.f + c1c0_h_, gsTexCol(128, 128, 128, a2), Renderer::kBlendAdd);
        }
        float sW = 1.f, sH = 1.f;
        int a1 = 128;
        if (t < 10) { sH = float(t) * -0.009f + 0.01f; sW = float(t) * -0.4f + 5.f; a1 = t * 6; }
        else if (t < 12) { sH = float(t - 10) * 0.55f + 0.1f; sW = float(t - 10) * -0.1f + 1.f; a1 = t * 6; }
        else if (t < 16) { sH = float(t - 12) * -0.05f + 1.2f; sW = float(t - 12) * 0.05f + 0.8f; a1 = t * 6; }
        const float cx1 = 330.f, cy1 = 224.f;
        const float hw1 = c1e0_hw_ * sW, hh1 = c1e0_hh_ * sH;
        if (a1 > 0) drawOv(atlas_.p56_1e0, cx1 - hw1, cy1 - hh1, cx1 + hw1, cy1 + hh1, gsTexCol(128, 128, 128, a1), Renderer::kBlendAdd);
        if (t > 360) drawSolidRect(r, m, 0.f, 0.f, 640.f, 448.f, gsSolidCol(0, 0, 0, (t - 360) * 128 / 60));
    }

    // [1786, 2327): F_247120
    if (f >= 1786 && f < 2327) {
        const int t = f - 1786;
        draw6c70(t, 540, 15);
        drawGridMul();
        const uint32_t textCol = gsTexCol(128, 128, 128, 128);
        const float scale2 = float(t) * 0.000740740739f + 0.6f;
        for (int i = 0; i < 3; ++i) {
            const P200Item& c = c200_[i];
            const float x0 = (c.x0 + c.vx * float(t) / 540.f) / 16.f;
            const float y1 = (c.y0 + c.vy * float(t) / 540.f) / 8.f;
            const float x1 = x0 + (c.w * scale2) / 16.f;
            const float y0 = y1 - (c.h * scale2) / 8.f;
            drawOv(atlas_.p56_200[i], x0, y0, x1, y1, textCol, Renderer::kBlendAdd);
        }
        const int lc = std::min(t, 360);
        const float lcx = (float(t * 1920 / 540) + 2960.f) / 16.f;
        const float lcy = (float(t * -224 / 540) + 2104.f) / 8.f;
        const float lhw = float(t * 5376 / 540) / 16.f;
        const uint32_t lineCol = lerpGsCol(0x80404040u, 0x80808080u, float(lc) / 360.f);
        drawSolidRect(r, m, lcx - lhw, lcy, lcx + lhw, lcy + 1.f,
                      gsSolidCol(((lineCol >> 16) & 255) * 2, ((lineCol >> 8) & 255) * 2, (lineCol & 255) * 2, int(lineCol >> 24)));
        if (t < 180) drawSolidRect(r, m, 0.f, 0.f, 640.f, 448.f, gsSolidCol(0, 0, 0, 128 - t * 128 / 180));
        else if (t >= 537) drawSolidRect(r, m, 0.f, 0.f, 640.f, 448.f, gsSolidCol(0, 0, 0, (t - 536) * 32));
    }

    // 15 timed entries at 0x303018 (F_247208)
    for (int i = 0; i < 15; ++i) {
        const Timed56& e = timed56_[i];
        const int dt = f - e.start;
        if (dt < 0 || dt >= e.dur) continue;
        draw6c70(dt, e.dur, i);
        drawGridMul();
        if (dt < 60) drawSolidRect(r, m, 0.f, 0.f, 640.f, 448.f, gsSolidCol(0, 0, 0, 128 - dt * 128 / 60));
        else if (dt + 60 > e.dur) drawSolidRect(r, m, 0.f, 0.f, 640.f, 448.f, gsSolidCol(0, 0, 0, (dt + 60 - e.dur) * 128 / 60));
    }

    // Pass 3 (bucket f00110):
    // 1) F_2478a8: vertical divider line (`F_2473f0`) + 198-line staff roll (`F_247778`), frames [2284, 14074)
    if (f >= 2284 && f < 14074) {
        const int s3 = f - 2284;
        if (s3 < 60) {
            const int rem = 60 - s3;
            const uint32_t col = gsSolidCol(255, 255, 255, s3 * 128 / 60);
            for (int k = 0; k < 8; ++k) {
                const float lx = float((lineOffsets_[k] * rem / 60 + 28576) - 27648) / 16.f;
                drawSolidRect(r, m, lx, 0.f, lx + 1.f, 448.f, col, Renderer::kBlendAdd);
            }
        } else if (s3 < 11731) {
            drawSolidRect(r, m, 58.f, 0.f, 59.f, 448.f, gsSolidCol(255, 255, 255, 128), Renderer::kBlendAdd);
        } else {
            const int dt = s3 - 11730;
            const uint32_t cBase = lerpGsCol(0x80808080u, 0x00808080u, clamp01(float(dt) / 60.f));
            const int a = int(cBase >> 24);
            if (a > 0) {
                const uint32_t col = gsSolidCol(255, 255, 255, a);
                for (int k = 0; k < 8; ++k) {
                    const float lx = float((lineOffsets_[k] * dt / 60 + 28576) - 27648) / 16.f;
                    drawSolidRect(r, m, lx, 0.f, lx + 1.f, 448.f, col, Renderer::kBlendAdd);
                }
            }
        }

        if (f >= 2404) {
            const int el = f - 2404;
            const int yBase = 3248 - int((int64_t(el) * 64824LL) / 11550LL);
            for (const StaffLine& sl : staff_) {
                const int sy8 = yBase + sl.y * 8;
                if (sy8 < 0 || sy8 >= 3249) continue;
                const SeqFont& fn = sl.font == 118 ? atlas_.font18 : sl.font == 119 ? atlas_.font19 : atlas_.font21;
                const float sx = 58.f + float(sl.x);
                const float sy = float(sy8) / 8.f;
                const int dy[4] = {0, 1, 2, 3};
                const int shade[4] = {0x10, 0x30, 0x30, 0x10};
                float ex = 0.f, ey = 0.f;
                for (int p = 0; p < 4; ++p) {
                    drawSeqText(r, m, Renderer::kSeqFont, Renderer::kBlendAdd, fn, atlas_.fontW, atlas_.fontH,
                                sx, sy + float(dy[p]), sl.text.c_str(), gsTexCol(shade[p], shade[p], shade[p], 128), ex, ey, 1);
                }
            }
        }
    }

    // 2) F_2389e8: top/bottom 44px solid black bars + 20px smooth alpha gradient fade bands
    const uint32_t blk = gsSolidCol(0, 0, 0, 128);
    const uint32_t blk0 = gsSolidCol(0, 0, 0, 0);
    drawSolidRect(r, m, 0.f, 0.f, 640.f, 44.f, blk);
    drawSolidRect(r, m, 0.f, 44.f, 640.f, 64.f, blk, blk, blk0, blk0);
    drawSolidRect(r, m, 0.f, 384.f, 640.f, 404.f, blk0, blk0, blk, blk);
    drawSolidRect(r, m, 0.f, 404.f, 640.f, 448.f, blk);

    // 3) F_238e90: narrower opening letterbox during frames [0, 1195)
    if (f < 1195) {
        drawSolidRect(r, m, 0.f, 0.f, 640.f, 128.f, blk);
        drawSolidRect(r, m, 0.f, 128.f, 640.f, 148.f, blk, blk, blk0, blk0);
        drawSolidRect(r, m, 0.f, 300.f, 640.f, 320.f, blk0, blk0, blk, blk);
        drawSolidRect(r, m, 0.f, 320.f, 640.f, 448.f, blk);
    }

    // Mask 16:9 widescreen sidebars cleanly outside the 4:3 frame.
    drawSolidRect(r, m, -320.f, 0.f, 0.f, 448.f, blk);
    drawSolidRect(r, m, 640.f, 0.f, 960.f, 448.f, blk);
}

}  // namespace rrv
