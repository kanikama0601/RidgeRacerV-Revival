#include "data/showroom.h"

#include <algorithm>
#include <memory>

#include "data/bytes.h"
#include "data/disc.h"
#include "data/gsmem.h"

namespace rrv {
namespace {

constexpr int kPaletteFile = 510, kCarEnvFile = 744, kEngineEnvFile = 745, kAwardEnvFile = 748, kShadeFile = 747, kSpotlightFile = 756, kArchFile = 763;
constexpr uint64_t kEnvTex0 = 0x2003d00621311a80ULL;       // 256x256 PSMT8, cbp=0x1e80
constexpr uint64_t kShadeTex0 = 0x2003da0665321a80ULL;     // 512x512 PSMT8, cbp=0x1ed0 (F_27e238, F_27e3c0)
constexpr uint64_t kSpotlightTex0 = 0x2003da0621411a80ULL; // 64x64 PSMT4 inside 256x256, cbp=0x1ed0

bool loadPage(Disc& disc, int file, uint64_t tex0, int w, int h, Page& out) {
    std::vector<uint8_t> d;
    if (!disc.load(file, d)) return false;
    auto gs = std::make_unique<GsMem>();
    gs->upload(d.data(), d.size());
    const Sampler s(*gs, tex0);
    if (w > s.w || h > s.h) return false;
    out = {w, h, false, std::vector<uint32_t>(size_t(w) * size_t(h))};
    for (int y = 0; y < h; ++y)
        for (int x = 0; x < w; ++x) out.px[size_t(y) * size_t(w) + size_t(x)] = s(uint32_t(x), uint32_t(y));
    return true;
}

}  // namespace

bool ShowroomArt::loadMirror(Disc& disc, int file, Page& out) { return loadPage(disc, file, kEnvTex0, 256, 256, out); }

bool ShowroomArt::load(Disc& disc) {
    arches.clear();
    if (!loadPage(disc, kCarEnvFile, kEnvTex0, 256, 256, carEnv)) return false;
    if (!loadPage(disc, kEngineEnvFile, kEnvTex0, 256, 256, engineEnv)) return false;
    if (!loadPage(disc, kAwardEnvFile, kEnvTex0, 256, 256, awardEnv)) return false;
    if (!loadPage(disc, kSpotlightFile, kSpotlightTex0, 64, 64, spotlight)) return false;

    if (!loadPage(disc, kShadeFile, kShadeTex0, 512, 512, shade)) return false;

    std::vector<uint8_t> pal, arch;
    if (!disc.load(kPaletteFile, pal) || pal.size() < 32 + 256 * 4) return false;
    if (!disc.load(kArchFile, arch) || arch.size() < 16) return false;
    const uint32_t nsec = u32(arch.data());
    if (nsec < 2 || 4 + 4 * size_t(nsec) > arch.size()) return false;

    auto vert = [&](const uint8_t* v) -> ArchVertex {
        const float x = float(s16(v)) / 16.f, y = -float(s16(v + 2)) / 16.f, z = -float(s16(v + 4)) / 16.f;
        const uint16_t ci = u16(v + 6);
        const uint8_t* c = ci < 256 ? &pal[32 + size_t(ci) * 4] : &pal[32];
        return {x, y, z, c[0], c[1], c[2], c[3]};
    };
    // Parts 0 (overhead arch) and 1 (floor reflection); the strip count sits in the first two bytes.
    for (uint32_t p = 0; p < 2; ++p) {
        const size_t from = u32(&arch[4 + 4 * p]);
        const size_t to = p + 1 < nsec ? u32(&arch[8 + 4 * p]) : arch.size();
        if (from + 4 > to || to > arch.size()) return false;
        const uint32_t nstrips = u16(&arch[from]);
        size_t pos = from + 4;
        for (uint32_t s = 0; s < nstrips && pos + 4 <= to; ++s) {
            const uint32_t nv = u32(&arch[pos]);
            pos += 4;
            if (pos + size_t(nv) * 8 > to) return false;
            ArchVertex prev[2]{};
            for (uint32_t i = 0; i < nv; ++i, pos += 8) {
                const ArchVertex cur = vert(&arch[pos]);
                if (i >= 2) {
                    if (i & 1) arches.insert(arches.end(), {prev[1], prev[0], cur});
                    else arches.insert(arches.end(), {prev[0], prev[1], cur});
                }
                prev[0] = prev[1];
                prev[1] = cur;
            }
        }
    }
    return !arches.empty();
}

}  // namespace rrv
