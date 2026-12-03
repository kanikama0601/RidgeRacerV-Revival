// The PS2's 4 MB texture memory, as far as needed to turn the game's upload
// packets and TEX0 values into plain RGBA images. Load-time only.
#pragma once
#include <cstddef>
#include <cstdint>
#include <vector>

namespace rrv {

class GsMem;

// One TEX0 bound to its palette. Texels come out as R | G<<8 | B<<16 | A<<24
// with alpha scaled to 0..255, or with `raw` as it is stored. Coordinates must lie inside w x h.
struct Sampler {
    Sampler(const GsMem& gs, uint64_t tex0, bool raw = false);
    uint32_t operator()(uint32_t x, uint32_t y) const;
    int w, h;

private:
    const GsMem& gs_;
    int psm_, bits_;
    uint32_t bp_, bw_, clut_[256];
    bool tcc_, raw_;
};

class GsMem {
public:
    GsMem() : mem_(kSize, 0) {}

    // Runs a DMA chain (cnt/end tags) of GIF uploads starting at `data`.
    // Returns the number of image transfers performed.
    // With `palette`, the chain may also refer to the 256-colour upload stored there, and
    // to the units and tens of a number plate, 800 bytes each.
    int upload(const uint8_t* data, size_t size, const uint8_t* palette = nullptr, const uint8_t* const* plate = nullptr);

    uint32_t read(int psm, uint32_t bp, uint32_t bw, uint32_t x, uint32_t y) const;
    void write(int psm, uint32_t bp, uint32_t bw, uint32_t x, uint32_t y, uint32_t v);

private:
    static constexpr size_t kSize = 4u << 20;
    std::vector<uint8_t> mem_;
};

}  // namespace rrv
