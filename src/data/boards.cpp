#include "data/boards.h"

#include <algorithm>
#include <cmath>
#include <map>

#include "data/bytes.h"
#include "data/disc.h"
#include "data/gsmem.h"

namespace rrv {
namespace {

// The executable's: twenty bytes a place, and for each course its own, by number, up to -1.
constexpr uint32_t kPlaces = 0x2f2fe8, kLists = 0x2f3dd0;
constexpr int kFile = 495, kCourses = 7, kMostPlaces = 200;
// F_21ea80: the file of a course at a time of day.
constexpr int kFiles[kCourses * 3] = {0, 1, 2, 3, 4, -1, 5, 6, 7, 8, 9, -1, 10, -1, 11, -1, 12, 13, -1, 14, -1};

constexpr int kPageW = 512, kPageH = 512, kGutter = 2;

struct Rect { int x0 = 1 << 20, y0 = 1 << 20, x1 = 0, y1 = 0; };
struct Strip { uint64_t tex0; int type; uint32_t n; const uint8_t* p; };

// Words have a colour by corner; signals the colour their kind has in the frame.
constexpr int kColoured = 3;
int strideOf(int type) { return type == kColoured ? 14 : type >= 10 && type <= 12 ? 10 : 0; }
int uvOf(int type) { return type == kColoured ? 10 : 6; }

bool strips(const std::vector<uint8_t>& f, size_t o, std::vector<Strip>& out) {
    uint64_t tex0 = 0;
    for (;;) {
        if (o + 16 > f.size()) return false;
        const size_t end = o + size_t(f[o + 14]) * 16;
        if (end == o) return true;
        if (end > f.size()) return false;
        for (size_t c = o; c + 16 <= end;) {
            const uint16_t tag = u16(&f[c]);
            const int type = f[c + 15];
            const uint32_t n = tag & 0x7fff;
            c += 16;
            if (type == 0) {
                for (uint32_t i = 0; i < n && c + 16 <= end; ++i, c += 16)
                    if (f[c + 8] == 6 || f[c + 8] == 7) tex0 = u64(&f[c]);
            } else {
                const size_t bytes = size_t(strideOf(type)) * n;
                if (!bytes || c + bytes > end) return false;
                // The oval's file has empty ones without a picture for the signals it lacks.
                if (tex0) out.push_back({tex0, type, n, &f[c]});
                c = (c + bytes + 15) & ~size_t(15);
            }
            if (tag & 0x8000) break;
        }
        o = end;
    }
}

float texel(const uint8_t* uv, int log2) { return float(s16(uv)) * float(1 << log2) / 4096; }
int widthOf(uint64_t tex0) { return int(tex0 >> 26 & 15); }
int heightOf(uint64_t tex0) { return int(tex0 >> 30 & 15); }

// Puts pictures side by side in the page, in rows.
struct Shelf {
    Page& page;
    int x = 0, y = 0, row = 0;
    bool take(const Sampler& tex, Rect r, bool solid, int& atX, int& atY) {
        const int w = r.x1 - r.x0, h = r.y1 - r.y0;
        if (w <= 0 || h <= 0 || r.x0 < 0 || r.y0 < 0 || r.x1 > tex.w || r.y1 > tex.h) return false;
        if (x + w + 2 * kGutter > page.w) { x = 0; y += row; row = 0; }
        if (x + w + 2 * kGutter > page.w || y + h + 2 * kGutter > page.h) return false;
        for (int j = -kGutter; j < h + kGutter; ++j)
            for (int i = -kGutter; i < w + kGutter; ++i) {
                const uint32_t c = tex(uint32_t(r.x0 + std::min(std::max(i, 0), w - 1)), uint32_t(r.y0 + std::min(std::max(j, 0), h - 1)));
                page.px[size_t(y + kGutter + j) * size_t(page.w) + size_t(x + kGutter + i)] = solid ? c | 0xff000000u : c;
            }
        atX = x + kGutter;
        atY = y + kGutter;
        x += w + 2 * kGutter;
        row = std::max(row, h + 2 * kGutter);
        return true;
    }
};

// Where a part of the file sends its picture and that picture's palette.
struct Upload { uint32_t bp = 0, bw = 0, psm = 0, cbp = 0; int x = 0, y = 0, w = 0, h = 0; };
bool uploadOf(const uint8_t* p, size_t size, Upload& u) {
    int seen = 0;
    uint32_t bp = 0, bw = 0, psm = 0;
    int x = 0, y = 0;
    for (size_t o = 0; o + 16 <= size; o += 16) {
        if (u64(p + o + 8) < 0x50 || u64(p + o + 8) > 0x52) continue;
        const uint64_t v = u64(p + o);
        if (p[o + 8] == 0x50) { bp = v >> 32 & 0x3fff; bw = v >> 48 & 63; psm = v >> 56 & 63; }
        else if (p[o + 8] == 0x51) { x = int(v >> 32 & 0x7ff); y = int(v >> 48 & 0x7ff); }
        else if (seen++ == 0) { u = {bp, bw, psm, 0, x, y, int(v & 0xfff), int(v >> 32 & 0xfff)}; }
        else { u.cbp = bp; return true; }
    }
    return false;
}

// Strip corners to triangles, as they turn.
template <class V>
void triangles(const std::vector<V>& strip, std::vector<V>& out) {
    for (size_t i = 2; i < strip.size(); ++i) {
        out.push_back(strip[i - 2 + (i & 1)]);
        out.push_back(strip[i - 1 - (i & 1)]);
        out.push_back(strip[i]);
    }
}

}  // namespace

bool Boards::read(Disc& disc, int course, int time, Source& out) {
    out = Source{};
    if (course < 0 || course >= kCourses || time < 0 || time > 2 || kFiles[course * 3 + time] < 0) return false;
    const uint8_t* list = disc.table(kLists + uint32_t(course) * 4);
    if (!list || !disc.load(kFile + kFiles[course * 3 + time], out.file)) return false;
    for (uint32_t at = u32(list); int(out.places.size()) < kMostPlaces; at += 2) {
        const uint8_t* n = disc.table(at);
        if (!n || s16(n) < 0) break;
        const uint8_t* p = disc.table(kPlaces + uint32_t(s16(n)) * 20);
        if (!p) break;
        out.places.push_back({int(u32(p)), f32(p + 4), Vec3{f32(p + 8), -f32(p + 12), -f32(p + 16)} * (1 / 16.f)});
    }
    return !out.places.empty();
}

bool Boards::load(const Source& src, GsMem& gs) {
    *this = Boards{};
    const std::vector<uint8_t>& f = src.file;
    if (f.size() < 8) return false;
    // The last part is the models; before it, if the course has the big screen, its pictures.
    const uint32_t parts = u32(&f[0]);
    if (parts < 1 || parts > 64 || 4 + size_t(parts) * 4 > f.size()) return false;
    const size_t base = u32(&f[size_t(parts) * 4]);
    if (base + 4 > f.size()) return false;
    const uint32_t count = u32(&f[base]);
    if (count > 64 || base + 4 + size_t(count) * 8 > f.size()) return false;

    std::vector<std::vector<Strip>> models(count);
    std::map<uint64_t, Rect> used;
    for (uint32_t m = 0; m < count; ++m) {
        if (!strips(f, base + u32(&f[base + 4 + size_t(m) * 8]), models[m])) return false;
        for (const Strip& s : models[m]) {
            Rect& r = used[s.tex0];
            for (uint32_t i = 0; i < s.n; ++i) {
                const uint8_t* uv = s.p + i * uint32_t(strideOf(s.type)) + uvOf(s.type);
                const float u = texel(uv, widthOf(s.tex0)), v = texel(uv + 2, heightOf(s.tex0));
                r = {std::min(r.x0, int(std::floor(u))), std::min(r.y0, int(std::floor(v))), std::max(r.x1, int(std::ceil(u))), std::max(r.y1, int(std::ceil(v)))};
            }
        }
    }

    Page pg{kPageW, kPageH, false, std::vector<uint32_t>(size_t(kPageW) * kPageH, 0)};
    Shelf shelf{pg};
    std::map<uint64_t, Spot> at;  // of texel 0, 0
    for (const auto& [tex0, r] : used) {
        Spot s;
        if (!shelf.take(Sampler(gs, tex0), r, false, s.x, s.y)) return false;
        at[tex0] = {s.x - r.x0, s.y - r.y0};
    }
    std::vector<std::vector<Vertex>> made(count);
    for (uint32_t m = 0; m < count; ++m)
        for (const Strip& s : models[m]) {
            std::vector<Vertex> v;
            const Spot o = at[s.tex0];
            for (uint32_t i = 0; i < s.n; ++i) {
                const uint8_t* p = s.p + i * uint32_t(strideOf(s.type));
                const uint8_t* uv = p + uvOf(s.type);
                Vertex c{s16(p) / 256.f, -s16(p + 2) / 256.f, -s16(p + 4) / 256.f, (texel(uv, widthOf(s.tex0)) + float(o.x)) / kPageW,
                         (texel(uv + 2, heightOf(s.tex0)) + float(o.y)) / kPageH, 0x80, 0x80, 0x80, 0x80, 0};
                if (s.type == kColoured) { c.r = p[6]; c.g = p[7]; c.b = p[8]; c.a = p[9]; }
                v.push_back(c);
            }
            triangles(v, made[m]);
        }

    if (parts > uint32_t(kPictures)) {
        for (int k = 0; k < kPictures; ++k) {
            const size_t from = u32(&f[4 + size_t(k) * 4]), to = u32(&f[8 + size_t(k) * 4]);
            Upload u;
            if (from >= to || to > f.size() || !uploadOf(&f[from], to - from, u)) return false;
            gs.upload(&f[from], to - from);
            const uint64_t tex0 = u.bp | uint64_t(u.bw) << 14 | uint64_t(u.psm) << 20 | uint64_t(10) << 26 | uint64_t(10) << 30 | uint64_t(1) << 34 | uint64_t(u.cbp) << 37;
            Panel& p = panels_[k >= kScreen];
            if (!shelf.take(Sampler(gs, tex0), {u.x, u.y, u.x + u.w, u.y + u.h}, true, pictures_[k].x, pictures_[k].y)) return false;
            p.bp = u.bp; p.cbp = u.cbp; p.x = u.x; p.y = u.y;
        }
        panelCount_ = 2;
    }
    page = std::move(pg);
    models_ = std::move(made);
    places_ = src.places;
    return true;
}

int Boards::panel(uint64_t tex0) const {
    for (int i = 0; i < panelCount_; ++i)
        if ((tex0 & 0x3fff) == panels_[i].bp && (tex0 >> 37 & 0x3fff) == panels_[i].cbp) return i;
    return -1;
}

void Boards::addPanel(int panel, const std::vector<Vertex>& strip) {
    std::vector<Vertex> v = strip;
    for (Vertex& c : v) { c.u -= float(panels_[panel].x); c.v -= float(panels_[panel].y); }
    triangles(v, panels_[panel].triangles);
}

void Boards::build(const Show& show, Vec3 eye, std::vector<Vertex>& solid, std::vector<Vertex>& blended) const {
    solid.clear();
    blended.clear();
    for (int i = 0; i < panelCount_; ++i) {
        const bool song = show.song >= 0 && show.song < kPictures - kScreen - 1;
        if (i == 0 && !song) continue;  // the file's picture for no Pac-Man is wholly transparent
        const Spot o = pictures_[i ? kScreen + (song ? show.song + 1 : 0) : 1 + (show.frame >> 3 & 7)];
        for (Vertex v : panels_[i].triangles) {
            v.u = (v.u + float(o.x)) / kPageW;
            v.v = (v.v + float(o.y)) / kPageH;
            solid.push_back(v);
        }
    }
    for (const Source::Place& p : places_) {
        static const uint8_t kLight[kSignals] = {1, 0, 1, 0, 2, 1, 0};
        const bool signal = p.kind < kSignals;
        const uint8_t light = signal ? show.lights[kLight[p.kind]] : 0;
        const bool backwards = p.kind == kStartReverse || p.kind == kFinishReverse;
        int model = p.kind;
        if (signal) {
            if (!light) continue;
        } else if (p.kind == kStart || p.kind == kFinish || backwards) {
            if (backwards != show.reverse) continue;
            model = p.kind == kStart || p.kind == kStartReverse ? show.start : show.finish;
        }
        if (model < 0 || model >= int(models_.size())) continue;
        const float c = std::cos(p.angle), s = std::sin(p.angle);
        for (Vertex v : models_[size_t(model)]) {
            Vec3 at{c * v.x - s * v.z + p.at.x, v.y + p.at.y, s * v.x + c * v.z + p.at.z};
            // They lie 2 cm before what they are on: drawn a thousandth nearer along the line
            // of sight, they look the same and stay before it from afar.
            at = at + (eye - at) * 0.001f;
            v.x = at.x; v.y = at.y; v.z = at.z;
            if (signal) v.r = v.g = v.b = light;
            blended.push_back(v);
        }
    }
}

}  // namespace rrv
