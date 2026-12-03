#include "data/gsmem.h"

#include "data/bytes.h"

namespace rrv {
namespace {

enum { CT32 = 0, CT24 = 1, CT16 = 2, CT16S = 10, T8 = 0x13, T4 = 0x14, T8H = 0x1b, T4HL = 0x24, T4HH = 0x2c };

const uint8_t kBlock32[4][8] = {{0, 1, 4, 5, 16, 17, 20, 21}, {2, 3, 6, 7, 18, 19, 22, 23},
                                {8, 9, 12, 13, 24, 25, 28, 29}, {10, 11, 14, 15, 26, 27, 30, 31}};
const uint8_t kBlock16[8][4] = {{0, 2, 8, 10}, {1, 3, 9, 11}, {4, 6, 12, 14}, {5, 7, 13, 15},
                                {16, 18, 24, 26}, {17, 19, 25, 27}, {20, 22, 28, 30}, {21, 23, 29, 31}};
const uint8_t kBlock16S[8][4] = {{0, 2, 16, 18}, {1, 3, 17, 19}, {8, 10, 24, 26}, {9, 11, 25, 27},
                                 {4, 6, 20, 22}, {5, 7, 21, 23}, {12, 14, 28, 30}, {13, 15, 29, 31}};
const uint8_t kCol32[2][8] = {{0, 1, 4, 5, 8, 9, 12, 13}, {2, 3, 6, 7, 10, 11, 14, 15}};
const uint8_t kCol16[2][16] = {{0, 2, 8, 10, 16, 18, 24, 26, 1, 3, 9, 11, 17, 19, 25, 27},
                               {4, 6, 12, 14, 20, 22, 28, 30, 5, 7, 13, 15, 21, 23, 29, 31}};
// One 16x8 half of an 8-bit block; the lower half is +128.
const uint8_t kCol8[8][16] = {{0, 4, 16, 20, 32, 36, 48, 52, 2, 6, 18, 22, 34, 38, 50, 54},
                              {8, 12, 24, 28, 40, 44, 56, 60, 10, 14, 26, 30, 42, 46, 58, 62},
                              {33, 37, 49, 53, 1, 5, 17, 21, 35, 39, 51, 55, 3, 7, 19, 23},
                              {41, 45, 57, 61, 9, 13, 25, 29, 43, 47, 59, 63, 11, 15, 27, 31},
                              {96, 100, 112, 116, 64, 68, 80, 84, 98, 102, 114, 118, 66, 70, 82, 86},
                              {104, 108, 120, 124, 72, 76, 88, 92, 106, 110, 122, 126, 74, 78, 90, 94},
                              {65, 69, 81, 85, 97, 101, 113, 117, 67, 71, 83, 87, 99, 103, 115, 119},
                              {73, 77, 89, 93, 105, 109, 121, 125, 75, 79, 91, 95, 107, 111, 123, 127}};
// First 8 nibbles of each row of a 4-bit block half; the next groups are +2, +4, +6.
const uint8_t kCol4[8][8] = {{0, 8, 32, 40, 64, 72, 96, 104},      {16, 24, 48, 56, 80, 88, 112, 120},
                             {65, 73, 97, 105, 1, 9, 33, 41},      {81, 89, 113, 121, 17, 25, 49, 57},
                             {192, 200, 224, 232, 128, 136, 160, 168}, {208, 216, 240, 248, 144, 152, 176, 184},
                             {129, 137, 161, 169, 193, 201, 225, 233}, {145, 153, 177, 185, 209, 217, 241, 249}};

// Byte address of a 32-bit word / halfword / byte, nibble address for 4 bits.
uint32_t addr32(uint32_t bp, uint32_t bw, uint32_t x, uint32_t y) {
    const uint32_t page = (y >> 5) * bw + (x >> 6);
    const uint32_t blk = bp + page * 32 + kBlock32[(y >> 3) & 3][(x >> 3) & 7];
    return blk * 256 + (kCol32[y & 1][x & 7] + ((y & 7) >> 1) * 16) * 4;
}
uint32_t addr16(uint32_t bp, uint32_t bw, uint32_t x, uint32_t y, bool s) {
    const uint32_t page = (y >> 6) * bw + (x >> 6);
    const uint32_t blk = bp + page * 32 + (s ? kBlock16S : kBlock16)[(y >> 3) & 7][(x >> 4) & 3];
    return blk * 256 + (kCol16[y & 1][x & 15] + ((y & 7) >> 1) * 32) * 2;
}
uint32_t addr8(uint32_t bp, uint32_t bw, uint32_t x, uint32_t y) {
    const uint32_t page = (y >> 6) * (bw >> 1) + (x >> 7);
    const uint32_t blk = bp + page * 32 + kBlock32[(y >> 4) & 3][(x >> 4) & 7];
    return blk * 256 + kCol8[y & 7][x & 15] + ((y & 8) << 4);
}
uint32_t addr4(uint32_t bp, uint32_t bw, uint32_t x, uint32_t y) {
    const uint32_t page = (y >> 7) * (bw >> 1) + (x >> 7);
    const uint32_t blk = bp + page * 32 + kBlock16[(y >> 4) & 7][(x >> 5) & 3];
    return blk * 512 + kCol4[y & 7][x & 7] + ((x >> 3) & 3) * 2 + ((y & 8) << 5);
}

uint32_t from16(uint32_t c) {
    const uint32_t r = (c & 31) << 3, g = ((c >> 5) & 31) << 3, b = ((c >> 10) & 31) << 3;
    return r | g << 8 | b << 16 | ((c & 0x8000) ? 0x80000000u : 0u);
}

int bitsOf(int psm) {
    switch (psm) {
        case CT32: return 32;
        case CT24: return 24;
        case CT16: case CT16S: return 16;
        case T8: case T8H: return 8;
        case T4: case T4HL: case T4HH: return 4;
        default: return 0;
    }
}

constexpr size_t kPaletteQwc = 0x44;

}  // namespace

uint32_t GsMem::read(int psm, uint32_t bp, uint32_t bw, uint32_t x, uint32_t y) const {
    const uint32_t m = kSize - 1;
    switch (psm) {
        case CT32: return u32(&mem_[addr32(bp, bw, x, y) & m]);
        case CT24: return u32(&mem_[addr32(bp, bw, x, y) & m]) & 0xffffff;
        case CT16: return u16(&mem_[addr16(bp, bw, x, y, false) & m]);
        case CT16S: return u16(&mem_[addr16(bp, bw, x, y, true) & m]);
        case T8: return mem_[addr8(bp, bw, x, y) & m];
        case T4: { const uint32_t a = addr4(bp, bw, x, y); return (mem_[(a >> 1) & m] >> ((a & 1) * 4)) & 15; }
        case T8H: return mem_[(addr32(bp, bw, x, y) + 3) & m];
        case T4HL: return mem_[(addr32(bp, bw, x, y) + 3) & m] & 15;
        case T4HH: return mem_[(addr32(bp, bw, x, y) + 3) & m] >> 4;
    }
    return 0;
}

void GsMem::write(int psm, uint32_t bp, uint32_t bw, uint32_t x, uint32_t y, uint32_t v) {
    const uint32_t m = kSize - 1;
    auto nib = [](uint8_t& b, bool hi, uint32_t n) { b = hi ? uint8_t((b & 15) | n << 4) : uint8_t((b & 0xf0) | (n & 15)); };
    switch (psm) {
        case CT32: std::memcpy(&mem_[addr32(bp, bw, x, y) & m], &v, 4); break;
        case CT24: std::memcpy(&mem_[addr32(bp, bw, x, y) & m], &v, 3); break;
        case CT16: std::memcpy(&mem_[addr16(bp, bw, x, y, false) & m], &v, 2); break;
        case CT16S: std::memcpy(&mem_[addr16(bp, bw, x, y, true) & m], &v, 2); break;
        case T8: mem_[addr8(bp, bw, x, y) & m] = uint8_t(v); break;
        case T4: { const uint32_t a = addr4(bp, bw, x, y); nib(mem_[(a >> 1) & m], a & 1, v); break; }
        case T8H: mem_[(addr32(bp, bw, x, y) + 3) & m] = uint8_t(v); break;
        case T4HL: nib(mem_[(addr32(bp, bw, x, y) + 3) & m], false, v); break;
        case T4HH: nib(mem_[(addr32(bp, bw, x, y) + 3) & m], true, v); break;
    }
}

int GsMem::upload(const uint8_t* data, size_t size, const uint8_t* palette, const uint8_t* const* plate) {
    // Gather the DMA chain into one GIF stream: uploads straddle tag boundaries.
    std::vector<uint8_t> gif;
    size_t figures = 0;
    for (size_t o = 0; o + 16 <= size;) {
        const uint32_t tag = u32(data + o);
        const uint32_t id = (tag >> 28) & 7;
        if (id == 3 && palette && (tag & 0xffff) == kPaletteQwc) {
            gif.insert(gif.end(), palette, palette + kPaletteQwc * 16);
            o += 16;
            continue;
        }
        if (id == 3 && palette) {  // a figure of the number plate
            const size_t n = size_t(tag & 0xffff) * 16;
            const uint8_t* p = plate && n == 800 ? plate[figures++ & 1] : nullptr;
            if (p) gif.insert(gif.end(), p, p + n);
            else gif.insert(gif.end(), n, uint8_t(0));
            o += 16;
            continue;
        }
        if (id != 1 && id != 7) break;
        const size_t n = size_t(tag & 0xffff) * 16;
        o += 16;
        if (o + n > size) break;
        gif.insert(gif.end(), data + o, data + o + n);
        o += n;
        if (id == 7) break;
    }

    uint64_t bitblt = 0, pos = 0, reg = 0;
    uint64_t frame = 0, rgba = 0, xyz[2] = {};
    int kicked = 0;
    // Car textures paint their flat areas with untextured sprites in context 2.
    auto drawReg = [&](uint32_t r, uint64_t v) {
        if (r == 0x4d) frame = v;
        else if (r == 0x00) kicked = 0;
        else if (r == 0x01) rgba = v;
        else if (r == 0x05) {
            xyz[kicked] = v;
            if (++kicked < 2) return;
            kicked = 0;
            const uint32_t x0 = (xyz[0] & 0xffff) >> 4, y0 = ((xyz[0] >> 16) & 0xffff) >> 4;
            const uint32_t x1 = (xyz[1] & 0xffff) >> 4, y1 = ((xyz[1] >> 16) & 0xffff) >> 4;
            const uint32_t fbp = (frame & 0x1ff) * 32, fbw = (frame >> 16) & 63;
            for (uint32_t y = y0; y < y1; ++y)
                for (uint32_t x = x0; x < x1; ++x) write(CT32, fbp, fbw, x, y, uint32_t(rgba));
        }
    };
    uint32_t tx = 0, ty = 0;
    int transfers = 0;
    for (size_t o = 0; o + 16 <= gif.size();) {
        const uint64_t lo = u64(&gif[o]), regs = u64(&gif[o + 8]);
        o += 16;
        const uint32_t nloop = lo & 0x7fff, flg = (lo >> 58) & 3;
        uint32_t nreg = (lo >> 60) & 15;
        if (!nreg) nreg = 16;
        if (flg == 0) {
            for (uint32_t i = 0; i < nloop * nreg && o + 16 <= gif.size(); ++i, o += 16) {
                if (((regs >> ((i % nreg) * 4)) & 15) != 14) continue;
                const uint64_t v = u64(&gif[o]);
                switch (gif[o + 8]) {
                    case 0x50: bitblt = v; break;
                    case 0x51: pos = v; break;
                    case 0x52: reg = v; break;
                    case 0x53: tx = ty = 0; ++transfers; break;
                    default: drawReg(gif[o + 8], v); break;
                }
            }
        } else if (flg >= 2) {
            const size_t n = size_t(nloop) * 16;
            if (o + n > gif.size()) break;
            const int psm = (bitblt >> 56) & 63, bits = bitsOf(psm);
            const uint32_t bp = (bitblt >> 32) & 0x3fff, bw = (bitblt >> 48) & 63;
            const uint32_t dx = (pos >> 32) & 0x7ff, dy = (pos >> 48) & 0x7ff;
            const uint32_t w = reg & 0xfff, h = (reg >> 32) & 0xfff;
            if (bits && w) {
                for (size_t bit = 0; bit + bits <= n * 8 && ty < h; bit += bits) {
                    const uint8_t* p = &gif[o + bit / 8];
                    uint32_t v = bits == 4 ? (*p >> (bit & 4)) & 15 : bits == 8 ? *p : bits == 16 ? u16(p)
                                 : bits == 24 ? uint32_t(p[0] | p[1] << 8 | p[2] << 16) : u32(p);
                    write(psm, bp, bw, dx + tx, dy + ty, v);
                    if (++tx == w) { tx = 0; ++ty; }
                }
            }
            o += n;
        } else {  // REGLIST
            for (uint32_t i = 0; i < nloop * nreg && o + 8 <= gif.size(); ++i, o += 8)
                drawReg((regs >> ((i % nreg) * 4)) & 15, u64(&gif[o]));
            o = (o + 15) & ~size_t(15);
        }
    }
    return transfers;
}

static uint32_t finish(uint32_t c, bool tcc, bool raw) {
    if (raw) return c;
    uint32_t a = tcc ? c >> 24 : 0x80;
    a = a >= 0x80 ? 255 : a * 2;
    return (c & 0xffffff) | a << 24;
}

Sampler::Sampler(const GsMem& gs, uint64_t t, bool raw)
    : w(1 << ((t >> 26) & 15)), h(1 << ((t >> 30) & 15)), gs_(gs), psm_((t >> 20) & 63), bits_(bitsOf(psm_)),
      bp_(t & 0x3fff), bw_((t >> 14) & 63), tcc_((t >> 34) & 1), raw_(raw) {
    const uint32_t cbp = (t >> 37) & 0x3fff, cpsm = (t >> 51) & 15;
    const bool csm2 = (t >> 55) & 1;
    const int n = bits_ == 4 ? 16 : bits_ == 8 ? 256 : 0;
    for (int i = 0; i < n; ++i) {
        uint32_t x, y;
        if (csm2) { x = i; y = 0; }
        else if (bits_ == 4) { x = i & 7; y = i >> 3; }
        else { x = (i & 7) | ((i >> 1) & 8); y = ((i >> 4) & 14) | ((i >> 3) & 1); }
        const uint32_t v = gs.read(cpsm, cbp, 1, x, y);
        clut_[i] = finish(cpsm == CT32 ? v : from16(v), tcc_, raw);
    }
}

uint32_t Sampler::operator()(uint32_t x, uint32_t y) const {
    const uint32_t v = gs_.read(psm_, bp_, bw_, x, y);
    if (bits_ <= 8) return clut_[v];
    return finish(bits_ == 16 ? from16(v) : bits_ == 24 ? v | 0x80000000u : v, tcc_, raw_);
}

}  // namespace rrv
