#include "game/namcologo.h"

#include <algorithm>
#include <cmath>
#include <cstring>

#include "data/bytes.h"
#include "data/disc.h"
#include "data/gsmem.h"

namespace rrv {
namespace {

constexpr int kFileId = 1132;
constexpr float kZoom = 554.256287f;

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

void drawSolidRect(Renderer& r, float x, float y, float w, float h, uint32_t col) {
    const Vec3 at[4] = {{x, y, 0}, {x + w, y, 0}, {x + w, y + h, 0}, {x, y + h, 0}};
    const uint32_t cols[4] = {col, col, col, col};
    r.hudFan(at, cols, 4);
}

inline Vec3 toView(Vec3 p) { return {p.x, -p.y, -p.z}; }

}  // namespace

bool NamcoLogo::start(Disc& disc, Renderer& r) {
    stop(r);
    std::vector<uint8_t> raw;
    if (!disc.load(kFileId, raw) || raw.size() < 16) return false;
    const uint32_t nParts = u32(raw.data());
    if (nParts < 2) return false;
    const uint32_t off0 = u32(raw.data() + 4);
    const uint32_t off1 = u32(raw.data() + 8);
    if (off0 >= raw.size() || off1 >= raw.size() || off1 <= off0) return false;

    const uint8_t* p1 = raw.data() + off1;
    const size_t p1Size = raw.size() - off1;
    if (p1Size < 24 || u32(p1) < 5) return false;
    const uint32_t sub0 = u32(p1 + 4);
    const uint32_t sub1 = u32(p1 + 8);
    if (sub0 >= p1Size || sub1 <= sub0) return false;

    loadLetters(p1 + sub0, sub1 - sub0);
    loadPixels(raw.data() + off0, off1 - off0, r);
    loadTextures(disc, p1, p1Size, r);

    // F_2b7b30 per-letter init (style s7==2): centre-out delay -4*|k-2| so the middle 'm'
    // lands first, spin length c4 = 60 frames, start rotated -pi/2 about X (edge-on), glow 128.
    for (int k = 0; k < 5; ++k) {
        const int d = k - 2;
        letters_[k].delay = -4 * (d < 0 ? -d : d);
        letters_[k].spinFrames = 60;
        letters_[k].timer = letters_[k].delay;
        letters_[k].glowAlpha = 128;
        letters_[k].flags = 1;
        letters_[k].rx = -kPi * 0.5f;
    }

    phase_ = 0;
    phaseFrame_ = 0;
    totalFrame_ = 0;
    globalFade_ = 1.f;
    haveFeedback_ = false;
    r.feedbackClear();
    active_ = true;
    ownsDynamic_ = true;
    return true;
}

void NamcoLogo::stop(Renderer& r) {
    if (!active_) return;
    if (ownsDynamic_) r.clearDynamicTextures();
    r.feedbackClear();
    r.clearHudPage(Renderer::kSeq0);
    r.clearHudPage(Renderer::kSeqOverlay);
    dots_.clear();
    for (auto& l : letters_) l.strips.clear();
    active_ = false;
}

void NamcoLogo::loadLetters(const uint8_t* sub0, size_t size) {
    if (size < 4) return;
    const uint32_t n = std::min<uint32_t>(5, u32(sub0));
    for (uint32_t k = 0; k < n && 4 + 8 * (k + 1) <= size; ++k) {
        letters_[k].strips.clear();
        const uint32_t rel = u32(sub0 + 4 + 8 * k);
        const uint32_t fl = u32(sub0 + 8 + 8 * k);
        const size_t qwc = fl & 0x7fffffffu;
        size_t pos = rel;
        const size_t end = std::min(size, size_t(rel) + qwc * 16);
        while (pos + 16 <= end) {
            const uint64_t lo = u64(sub0 + pos), hi = u64(sub0 + pos + 8);
            const uint32_t nloop = uint32_t(lo & 0x7fffu);
            const uint32_t tag = uint32_t((hi >> 56) & 0xffu);
            pos += 16;
            if ((lo == 0 && hi == 0) || pos + size_t(nloop) * 16 > end) break;
            if (tag == 6 && nloop >= 3) {
                Strip st;
                st.v.reserve(nloop);
                for (uint32_t i = 0; i < nloop; ++i) {
                    const uint8_t* vp = sub0 + pos + size_t(i) * 16;
                    RawVert rv;
                    rv.p = {float(s16(vp + 0)) / 16.f, float(s16(vp + 2)) / 16.f, float(s16(vp + 4)) / 16.f};
                    rv.n = {float(s16(vp + 6)) / 4096.f, float(s16(vp + 8)) / 4096.f, float(s16(vp + 10)) / 4096.f};
                    rv.u = float(s16(vp + 12)) / 4096.f;
                    rv.v = float(s16(vp + 14)) / 4096.f;
                    st.v.push_back(rv);
                }
                letters_[k].strips.push_back(std::move(st));
            }
            pos += size_t(nloop) * 16;
        }
    }
}

void NamcoLogo::loadPixels(const uint8_t* part0, size_t size, Renderer& r) {
    dots_.clear();
    if (size < 4) return;
    const uint32_t count = u32(part0);
    // Bake part 0 crisp logo pixels onto a clean 256x64 page centered around x=204..460, y=200..264.
    constexpr int W = 256, H = 64, X0 = 200, Y0 = 200;
    Page page{W, H, false, std::vector<uint32_t>(size_t(W) * H, 0)};
    for (uint32_t i = 0; i < count && 4 + (i + 1) * 12 <= size; ++i) {
        const uint8_t* p = part0 + 4 + size_t(i) * 12;
        const int cr = p[0], cg = p[1], cb = p[2];
        const int32_t x16 = rd<int32_t>(p + 4), y16 = rd<int32_t>(p + 8);
        if (x16 == 0 && y16 == 0) continue;
        // F_2b6b74 adds +104 to y16; GS field (640x224) centered at (2048, 2048), scaled to 640x448 frame
        const float fx = float(x16) / 16.f - 2048.f + 320.f;
        const float fy = (float(y16 + 104) / 16.f - 2048.f) * 2.f + 228.f;
        const int bucket = x16 < 31632 ? 0 : x16 < 32320 ? 1 : x16 < 33247 ? 2 : x16 < 33887 ? 3 : x16 < 34591 ? 4 : 5;
        dots_.push_back({fx, fy, uint8_t(cr), uint8_t(cg), uint8_t(cb), bucket});
        const int px = int(std::lround(fx)) - X0;
        const int py = int(std::lround(fy)) - Y0;
        for (int dy = 0; dy < 2; ++dy) {
            if (px >= 0 && px < W && py + dy >= 0 && py + dy < H) {
                const uint32_t col = uint32_t(cr) | (uint32_t(cg) << 8) | (uint32_t(cb) << 16) | 0xff000000u;
                page.px[size_t(py + dy) * W + size_t(px)] = col;
            }
        }
    }
    r.setHudPage(Renderer::kSeq0, page);
}

void NamcoLogo::loadTextures(Disc& disc, const uint8_t* p1, size_t p1Size, Renderer& r) {
    const uint32_t offs[5] = {u32(p1 + 4), u32(p1 + 8), u32(p1 + 12), u32(p1 + 16), u32(p1 + 20)};
    // sub 2: 256x256 chrome sphere-map for 3D letters
    if (offs[3] > offs[2] && offs[3] <= p1Size) {
        GsMem gs;
        gs.upload(p1 + offs[2], offs[3] - offs[2]);
        const uint64_t t2 = 0x1a80ULL | (4ULL << 14) | (0x13ULL << 20) | (8ULL << 26) | (8ULL << 30) | (1ULL << 34) | (0x1b80ULL << 37);
        Sampler samp(gs, t2, false);
        Page env{256, 256, true, std::vector<uint32_t>(256 * 256)};
        for (int y = 0; y < 256; ++y)
            for (int x = 0; x < 256; ++x)
                env.px[size_t(y) * 256 + size_t(x)] = samp(uint32_t(x), uint32_t(y));
        r.setDynamicTextures({env});
    }

    // sub 4: 11 2D sprites in one 512x128 HUD atlas (premultiplied alpha to keep dark edges clean)
    if (offs[4] < p1Size) {
        GsMem gs;
        gs.upload(p1 + offs[4], p1Size - offs[4]);
        const uint8_t* sprTab = disc.table(0x313408);
        const uint8_t* posTab = disc.table(0x313570);
        Page atlas{atlasW_, atlasH_, true, std::vector<uint32_t>(size_t(atlasW_) * atlasH_, 0)};
        if (sprTab && posTab) {
            for (int i = 0; i < 11; ++i) {
                const uint64_t tex0 = u64(sprTab + i * 24);
                const float u = f32(sprTab + i * 24 + 8), v = f32(sprTab + i * 24 + 12);
                const float w = f32(sprTab + i * 24 + 16), h = f32(sprTab + i * 24 + 20);
                const int ox = i < 5 ? i * 64 : (i < 10 ? (i - 5) * 64 : 0);
                const int oy = i < 5 ? 0 : (i < 10 ? 32 : 64);
                Sampler samp(gs, tex0, false);
                for (int yy = 0; yy < int(h); ++yy) {
                    for (int xx = 0; xx < int(w); ++xx) {
                        const uint32_t px = samp(uint32_t(int(u) + xx), uint32_t(int(v) + yy));
                        const uint32_t cr = px & 0xffu, cg = (px >> 8) & 0xffu, cb = (px >> 16) & 0xffu, ca = (px >> 24) & 0xffu;
                        const uint32_t pr = (cr * ca + 127) / 255u;
                        const uint32_t pg = (cg * ca + 127) / 255u;
                        const uint32_t pb = (cb * ca + 127) / 255u;
                        atlas.px[size_t(oy + yy) * atlasW_ + size_t(ox + xx)] = pr | (pg << 8) | (pb << 16) | (ca << 24);
                    }
                }
                sprites_[i] = {float(ox), float(oy), float(ox), float(oy), w, h};
            }
            for (int i = 0; i < 10; ++i) {
                spritePos_[i][0] = s16(posTab + i * 4);
                spritePos_[i][1] = s16(posTab + i * 4 + 2);
            }
        }
        r.setHudPage(Renderer::kSeqOverlay, atlas);
    }
}

void NamcoLogo::stepPhase0() {
    for (int k = 0; k < 5; ++k) {
        Letter& l = letters_[k];
        if (l.flags & 1u) {
            if (l.timer < 0) {
                ++l.timer;
            } else {
                l.flags = (l.flags & ~1u) | 2u;
                ++l.timer;
            }
        } else if (l.flags & 2u) {
            l.rx = float(l.spinFrames - l.timer) * (-kPi * 0.5f) / float(l.spinFrames);
            if (l.timer >= l.spinFrames - 1) l.flags |= 0x10u;
            if (l.timer >= l.spinFrames) {
                l.rx = 0.f;
                l.flags = (l.flags & ~2u) | 0x0cu;
                l.timer = 0;
            } else {
                ++l.timer;
            }
        } else if (l.flags & 4u) {
            if (l.timer >= 60) l.flags &= ~4u;
            l.glowAlpha = ((60 - l.timer) << 7) / 60;
            ++l.timer;
        }
    }
}

void NamcoLogo::step() {
    if (!active_ || phase_ >= 3) return;
    if (phase_ == 0) {
        stepPhase0();
        ++phaseFrame_;
        if (phaseFrame_ >= 140) {
            phase_ = 1;
            phaseFrame_ = 0;
        }
    } else if (phase_ == 1) {
        ++phaseFrame_;
        if (phaseFrame_ >= 120) {
            phase_ = 2;
            phaseFrame_ = 0;
        }
    } else if (phase_ == 2) {
        globalFade_ = clampf(float(60 - phaseFrame_) / 60.f, 0.f, 1.f);
        ++phaseFrame_;
        if (phaseFrame_ >= 60) {
            globalFade_ = 0.f;
            phase_ = 3;
        }
    }
    ++totalFrame_;
}

void NamcoLogo::drawLetters3d(Renderer& r) const {
    const float fovY = 2.f * std::atan(112.f / (kZoom * 0.46f));
    const float aspect = float(r.width()) / float(std::max(1, r.height()));
    const Mat4 view = lookAt(toView({0, 0, -108.f}), toView({0, 0, 0}), toView({0, -1.f, 0}));
    const Mat4 proj = perspective(fovY, aspect, 1.f, 2000.f);
    r.beginView(view, proj, toView({0, 0, -108.f}), totalFrame_, false);

    // 3 directional lights from F_2b79d0 + ambient 0.25
    const Vec3 ldir[3] = {norm({25, 60, 0}), norm({-70, 12, 0}), norm({35, 0, -60})};
    const float lcol[3] = {0.5f, 0.3f, 0.2f};

    std::vector<Renderer::DynVertex> matte;
    std::vector<Renderer::DynVertex> chrome;
    for (int k = 0; k < 5; ++k) {
        const Letter& l = letters_[k];
        if (l.flags & 8u) continue;  // Once 2D crisp sprite snaps in, letter is pure 2D
        const float cx = std::cos(l.rx), sx = std::sin(l.rx);
        for (const Strip& st : l.strips) {
            for (size_t i = 2; i < st.v.size(); ++i) {
                const size_t idx[3] = {(i & 1u) ? i - 1 : i - 2, (i & 1u) ? i - 2 : i - 1, i};
                for (size_t t = 0; t < 3; ++t) {
                    const RawVert& rv = st.v[idx[t]];
                    // Rotate around X in PS2 coords, translate (0, +4, 0), then PS2->GL (x, -y, -z)
                    const Vec3 pPs2{rv.p.x, rv.p.y * cx - rv.p.z * sx + 4.f, rv.p.y * sx + rv.p.z * cx};
                    const Vec3 nPs2{rv.n.x, rv.n.y * cx - rv.n.z * sx, rv.n.y * sx + rv.n.z * cx};
                    const Vec3 pGl = toView(pPs2);
                    // F_2b79d0 lights: ambient 0.25 + 3 white directional lights (0.5/0.3/0.2).
                    // The diffuse (lambert) term is the silver base that reads grey edge-on and
                    // white face-on; the env-map adds the sweeping metallic highlights on top.
                    float lit = 0.25f;
                    for (int li = 0; li < 3; ++li) lit += lcol[li] * std::max(0.f, dot(ldir[li], nPs2));
                    const uint8_t c = uint8_t(clampf(lit, 0.f, 1.f) * 128.f);
                    const float eu = clampf(nPs2.x * 0.48f + 0.5f, 0.01f, 0.99f);
                    const float ev = clampf(nPs2.y * 0.48f + 0.5f, 0.01f, 0.99f);
                    matte.push_back({pGl.x, pGl.y, pGl.z, 0.5f, 0.5f, c, c, c, 0x80});
                    chrome.push_back({pGl.x, pGl.y, pGl.z, eu, ev, 0x80, 0x80, 0x80, 0x80});
                }
            }
        }
    }
    if (!matte.empty()) {
        r.drawDynamicMesh(-1, matte.data(), int(matte.size()), Renderer::kBlendAlpha, true, true, false);
        r.drawDynamicMesh(0, chrome.data(), int(chrome.size()), Renderer::kBlendAdd, true, false, false);
    }
}

void NamcoLogo::draw(Renderer& r) const {
    if (!active_) return;
    const ScreenMap m(r);
    const float w = float(r.width()), h = float(r.height());

    if (phase_ == 0) {
        const int cur = phaseFrame_ & 1;
        const int prev = 1 - cur;
        r.feedbackBegin(cur, true);
        drawLetters3d(r);

        r.beginHud();
        for (int k = 0; k < 5; ++k) {
            const Letter& l = letters_[k];
            if ((l.flags & 8u) && !(l.flags & 4u)) {
                const SpriteRect& sp = sprites_[k + 5];
                const float x = float(spritePos_[k][0]);
                const float y = 224.f + float(spritePos_[k][1] - 228);
                drawSpr(r, m, Renderer::kSeqOverlay, Renderer::kBlendAlpha, x, y, sp.w, sp.h * 2.f,
                        sp.u, sp.v, sp.w, sp.h, atlasW_, atlasH_, gsCol(128, 128, 128, 128));
            } else if (l.flags & 4u) {
                const SpriteRect& bg = sprites_[k];
                const float x = float(spritePos_[k][0]);
                const float y = 224.f + float(spritePos_[k][1] - 228);
                const int a = std::clamp(l.glowAlpha, 0, 128);
                drawSpr(r, m, Renderer::kSeqOverlay, Renderer::kBlendAdd, x, y, bg.w, bg.h * 2.f,
                        bg.u, bg.v, bg.w, bg.h, atlasW_, atlasH_, gsCol(128, 128, 128, a));
                const SpriteRect& sp = sprites_[k + 5];
                drawSpr(r, m, Renderer::kSeqOverlay, Renderer::kBlendAlpha, x, y, sp.w, sp.h * 2.f,
                        sp.u, sp.v, sp.w, sp.h, atlasW_, atlasH_, gsCol(128, 128, 128, 128));
            }
        }
        // Subtle glow flashes from recently landed letters over the horizontal strip
        if (haveFeedback_) {
            const int fbAlpha = std::max(0, letters_[4].glowAlpha) >> 2;
            const float a = clampf(float(fbAlpha) / 128.f, 0.f, 0.30f);
            if (a > 0.005f) {
                r.endHud();
                for (int dx = -1; dx <= 1; ++dx)
                    for (int dy = -1; dy <= 1; ++dy)
                        r.feedbackBlit(prev, float(dx) * m.scaleX, float(dy) * 2.f * m.scaleY,
                                       1.f, 1.f, 1.f, a, Renderer::kBlendAlpha);
                r.beginHud();
            }
        }
        // PRODUCED BY fade in (frames 130..139) + initial 20-frame fade-in from black
        if (phaseFrame_ >= 130) {
            const int a = std::min(128, ((phaseFrame_ - 130) << 7) / 10);
            const SpriteRect& pb = sprites_[10];
            drawSpr(r, m, Renderer::kSeqOverlay, Renderer::kBlendAlpha, 240.f, 224.f + float(192 - 228),
                    pb.w, pb.h, pb.u, pb.v, pb.w, pb.h, atlasW_, atlasH_, gsCol(128, 128, 128, a));
        }
        if (phaseFrame_ < 21) {
            const int fade = (20 - phaseFrame_) * 5;
            const int a = (fade << 7) / 100;
            drawSolidRect(r, 0, 0, w, h, gsCol(0, 0, 0, a));
        }
        r.endHud();
        r.feedbackEnd();

        r.beginView(Mat4{}, Mat4{}, {}, totalFrame_, true);
        r.feedbackBlit(cur, 0, 0, 1.f, 1.f, 1.f, 1.f, Renderer::kBlendAlpha);
        haveFeedback_ = true;
        return;
    }

    // Phase 1 & 2: crisp part 0 namco + PRODUCED BY over black
    r.beginView(Mat4{}, Mat4{}, {}, totalFrame_, true);
    r.beginHud();
    const int alpha = int(std::lround(128.f * globalFade_));
    if (alpha > 0) {
        drawSpr(r, m, Renderer::kSeq0, Renderer::kBlendAlpha, 200.f, 200.f, 256.f, 64.f,
                0.f, 0.f, 256.f, 64.f, 256, 64, gsCol(128, 128, 128, alpha));
        const SpriteRect& pb = sprites_[10];
        drawSpr(r, m, Renderer::kSeqOverlay, Renderer::kBlendAlpha, 240.f, 224.f + float(192 - 228),
                pb.w, pb.h, pb.u, pb.v, pb.w, pb.h, atlasW_, atlasH_, gsCol(128, 128, 128, alpha));
    }
    r.endHud();
}

}  // namespace rrv
