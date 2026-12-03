// Geometry as the renderer consumes it: one vertex layout, texture pages, and
// index ranges per page.
//
// Space: metres, x right, y up, z towards the viewer. The game stores y down
// and z forward; both are negated on load, which keeps handedness.
#pragma once
#include <cstdint>
#include <map>
#include <utility>
#include <vector>

#include "data/gsmem.h"
#include "math3.h"

namespace rrv {

struct Vertex {
    float x, y, z;
    float u, v;
    uint8_t r, g, b, a;  // 0x80 is 1.0, as on the GS
    float side;          // billboards: offset along the camera's right axis
};
static_assert(sizeof(Vertex) == 28, "vertex layout is shared with the GPU");

// kMirror: walls whose windows reflect the sky; kSoft: partly see-through; kGlow: added
// to the picture.
enum Layer : uint8_t { kMirror, kOpaque, kCutout, kSoft, kGlow, kLayers };

struct Page {
    int w = 0, h = 0;
    bool repeat = false;
    std::vector<uint32_t> px;  // RGBA
};

// Gathers the texels that are really used. A picture used within one period of
// its tiling goes into a shared atlas page; one that tiles keeps its own
// repeating page. Feed every strip to add(), call build(), then map().
class TexturePool {
public:
    // The GS texture state a strip is drawn with: TEX0 and CLAMP, and kSharp if its
    // texels are not to be blended.
    using Key = std::pair<uint64_t, uint64_t>;
    static constexpr uint64_t kSharp = 1ull << 63;
    struct Bounds { float x0, y0, x1, y1; };  // texels
    struct Place {
        int page = -1;
        float sx = 0, sy = 0, ox = 0, oy = 0;  // u = x * sx + ox
        Layer layer = kOpaque;  // or kCutout or kSoft, by its texels
    };

    void add(Key k, Bounds b);
    void build(const GsMem& gs);
    Place place(Key k, Bounds b) const;

    std::vector<Page> pages;  // page 0 is always an atlas with a white corner
    static constexpr float kWhiteTexel = 1.5f;  // at (kWhiteTexel, kWhiteTexel) of page 0

private:
    static constexpr int kAtlas = 2048;
    struct Rect { int x0, y0, x1, y1; };
    struct Coverage {
        int clear = 0, between = 0, full = 0;
        void count(uint32_t texel);
        Layer layer() const;
    };
    struct Slot { Rect r; int zoom = 1, page = 0, x = 0, y = 0; Coverage seen; };
    struct Tile { int page = -1; Coverage seen; };
    struct Use { std::vector<Slot> slots; bool tiled = false; Tile tile; };
    struct Period { int w, h; };  // 0 = does not repeat on that axis

    static Period period(Key k);
    static int zoom(Key k) { return k.second & kSharp ? 8 : 1; }  // the GPU blends them all, so sharp ones are kept enlarged
    static bool fit(Key k, Bounds b, Rect& r, float& dx, float& dy);  // false: tiles
    std::map<Key, Use> uses_;
};

}  // namespace rrv
