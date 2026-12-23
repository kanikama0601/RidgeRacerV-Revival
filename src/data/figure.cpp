#include "data/figure.h"

#include <algorithm>
#include <cmath>
#include <map>

#include "data/bytes.h"
#include "data/disc.h"
#include "data/gsmem.h"

namespace rrv {
namespace {
constexpr int kFile = 808;
// Its parts: the meshes, their two pictures, the bones (parents, places, places when bound),
// five motions' turns, the same five's shifts, and the camera.
constexpr int kMeshes = 0, kPictures = 1, kParents = 2, kRest = 3, kBound = 4, kTurns = 5, kShifts = 10, kCamera = 15, kParts = 16;
constexpr int kHead = 3;  // the bone the unweighted meshes, the hair, hang on (F_2369e0)
constexpr int kGap = 2;

// Where each motion stands and its colour, both before the original's own scaling: 1.6 twice
// over for the place, by half for the colour.
struct Stand { float x, z; int r, g, b; };
constexpr Stand kStands[Figure::kMotions] = {
    {-0.6f, -1.5f, 274, 84, 100}, {-1.f, 1.4f, 114, 136, 306}, {-0.7f, -1.f, 0, 268, 182}, {-1.f, 2.7f, 186, 66, 212}, {-0.5f, -3.5f, 142, 142, 160}};
constexpr float kScale = 1.6f * 1.6f;
// Of the zoom, across and down a field, which has half the lines (F_22cbd0).
constexpr float kAcross = 0.8f, kDown = 0.368f * 2;
}  // namespace

int Figure::fade(int frame, int frames) {
    const int next = frame + 1 < frames ? frame + 1 : 0;
    if (next < kFadeFrames) return next;
    return std::min(kFadeFrames, std::max(0, frames - next - 1));
}

uint32_t Figure::colour(int motion) {
    const Stand& s = kStands[motion];
    return uint32_t(s.r / 2) << 16 | uint32_t(s.g / 2) << 8 | uint32_t(s.b / 2);
}

bool Figure::load(Disc& disc) {
    index.clear();
    std::vector<uint8_t> d;
    if (!disc.load(kFile, d) || d.size() < 4 + 4 * kParts || u32(&d[0]) < uint32_t(kParts)) return false;
    size_t sizes[kParts];
    const uint8_t* parts[kParts];
    for (int i = 0; i < kParts; ++i) {
        const size_t from = u32(&d[4 + 4 * size_t(i)]), to = i + 1 < kParts ? u32(&d[8 + 4 * size_t(i)]) : d.size();
        if (from >= to || to > d.size()) return false;
        parts[i] = &d[from];
        sizes[i] = to - from;
    }
    if (!OpeningData::readSkeleton(parts[kParents], sizes[kParents], parts[kRest], sizes[kRest], parts[kBound], sizes[kBound], skeleton_)) return false;
    for (int i = 0; i < kMotions; ++i)
        if (!OpeningData::readAnim(parts[kTurns + i], sizes[kTurns + i], parts[kShifts + i], sizes[kShifts + i], motions_[i])) return false;
    // The camera's ten frames are all alike, and it looks straight along z.
    if (sizes[kCamera] < 32) return false;
    eye_ = {f32(parts[kCamera] + 16), f32(parts[kCamera] + 20), f32(parts[kCamera] + 24)};
    zoom_ = f32(parts[kCamera] + 28);

    const uint8_t* p = parts[kMeshes];
    const size_t size = sizes[kMeshes];
    const size_t meshes = u16(p + 2);
    const float scale = f32(p + 8);
    if (16 + meshes * 48 > size) return false;

    GsMem gs;
    if (!gs.upload(parts[kPictures], sizes[kPictures])) return false;
    // The pictures side by side.
    struct Picture { uint64_t tex0; int x, w, h; };
    std::vector<Picture> pictures;
    int wide = 0, high = 0;
    for (size_t m = 0; m < meshes; ++m) {
        const uint64_t tex0 = u64(p + 16 + m * 48 + 40);
        if (std::any_of(pictures.begin(), pictures.end(), [&](const Picture& k) { return k.tex0 == tex0; })) continue;
        const int w = 1 << (tex0 >> 26 & 15), h = 1 << (tex0 >> 30 & 15);
        if (w > 512 || h > 512) return false;
        pictures.push_back({tex0, wide, w, h});
        wide += w + kGap;
        high = std::max(high, h);
    }
    int pw = 1, ph = 1;
    while (pw < wide) pw *= 2;
    while (ph < high) ph *= 2;
    page = {pw, ph, false, std::vector<uint32_t>(size_t(pw) * size_t(ph))};
    for (const Picture& k : pictures) {
        const Sampler from(gs, k.tex0, false);
        for (int y = 0; y < k.h; ++y)
            for (int x = 0; x < k.w; ++x) page.px[size_t(y) * size_t(pw) + size_t(k.x + x)] = from(uint32_t(x), uint32_t(y));
    }

    points_.clear();
    bones_.clear();
    corners_.clear();
    std::vector<uint16_t> tris;
    for (size_t m = 0; m < meshes; ++m) {
        const uint8_t* e = p + 16 + m * 48;
        const bool weighted = u16(e) == 1;
        const size_t strips = u16(e + 4), uvs = u16(e + 8), chunks = weighted ? u16(e + 10) : 0, count = u16(e + 12);
        const size_t oStrips = u32(e + 16), oUv = u32(e + 20), oPos = u32(e + 24), oChunks = u32(e + 32);
        const uint64_t tex0 = u64(e + 40);
        const Picture& pic = *std::find_if(pictures.begin(), pictures.end(), [&](const Picture& k) { return k.tex0 == tex0; });
        const size_t first = points_.size();
        auto point = [&](size_t at, const Bones& b) {
            points_.push_back({float(s16(p + at)) * scale, float(s16(p + at + 2)) * scale, float(s16(p + at + 4)) * scale});
            bones_.push_back(b);
        };
        if (weighted) {
            if (oChunks + chunks * 32 > size) return false;
            for (size_t c = 0; c < chunks; ++c) {
                const uint8_t* k = p + oChunks + c * 32;
                const size_t n = u16(k + 8), at = oPos + u32(k + 16), weights = u32(k + 20);
                if (at + n * 6 > size || weights + n * 4 > size) return false;
                for (size_t i = 0; i < n; ++i) {
                    Bones b;
                    for (int j = 0; j < 4; ++j) {
                        b.bone[j] = s16(k + j * 2);
                        b.weight[j] = b.bone[j] >= 0 && b.bone[j] < skeleton_.nBones ? p[weights + i * 4 + size_t(j)] : 0;
                    }
                    point(at + i * 6, b);
                }
            }
        } else {
            if (oPos + count * 6 > size) return false;
            for (size_t i = 0; i < count; ++i) point(oPos + i * 6, {{kHead, -1, -1, -1}, {255, 0, 0, 0}});
        }
        if (oUv + uvs * 8 > size) return false;

        std::map<uint32_t, uint16_t> known;  // (point, place in the picture) to corner
        size_t at = oStrips;
        for (size_t s = 0; s < strips; ++s) {
            const int n = at + 2 <= size ? s16(p + at) : 0;
            if (n < 3 || at + size_t(n) * 8 > size) return false;
            uint16_t last[2] = {};
            for (int i = 0; i < n; ++i) {
                const uint16_t v = u16(p + at + size_t(i) * 8 + 2), t = u16(p + at + size_t(i) * 8 + 6);
                if (first + v >= points_.size() || t >= uvs) return false;
                auto it = known.find(uint32_t(v) << 16 | t);
                if (it == known.end()) {
                    if (corners_.size() > 0xffff) return false;
                    const uint8_t* uv = p + oUv + size_t(t) * 8;
                    corners_.push_back({uint16_t(first + v), (float(pic.x) + float(s16(uv)) / 16) / float(pw), float(s16(uv + 4)) / 16 / float(ph)});
                    it = known.emplace(uint32_t(v) << 16 | t, uint16_t(corners_.size() - 1)).first;
                }
                if (i >= 2) tris.insert(tris.end(), {last[0], last[1], it->second});
                last[0] = last[1];
                last[1] = it->second;
            }
            at += size_t(n) * 8;
        }
    }
    index = std::move(tris);
    return ready();
}

void Figure::pose(int motion, int frame, std::vector<Point>& out) const {
    out.clear();
    if (!ready()) return;
    const Stand& s = kStands[motion];
    std::vector<Mat4> skins;
    OpeningData::evalSkeleton(skeleton_, motions_[motion], frame, {s.x * kScale, 0, s.z * kScale}, {}, skins);
    std::vector<Vec3> at(points_.size());
    for (size_t i = 0; i < points_.size(); ++i) {
        const Vec3 p = points_[i];
        Vec3 q{-eye_.x, -eye_.y, -eye_.z};
        for (int j = 0; j < 4; ++j) {
            if (!bones_[i].weight[j]) continue;
            const float* m = skins[size_t(bones_[i].bone[j])].m;
            const float w = float(bones_[i].weight[j]) / 255;
            q.x += (m[0] * p.x + m[4] * p.y + m[8] * p.z + m[12]) * w;
            q.y += (m[1] * p.x + m[5] * p.y + m[9] * p.z + m[13]) * w;
            q.z += (m[2] * p.x + m[6] * p.y + m[10] * p.z + m[14]) * w;
        }
        const float k = zoom_ / q.z;
        at[i] = {320 + q.x * k * kAcross, 224 + q.y * k * kDown, 0};
    }
    out.reserve(corners_.size());
    for (const Corner& c : corners_) out.push_back({at[c.at].x, at[c.at].y, c.u, c.v});
}

}  // namespace rrv
