// Sequence bundles (0908 Intro, 0900 Ending): LZSS-packed slides and GS overlay/font sheets.
#pragma once
#include <cstddef>
#include <cstdint>
#include <vector>

#include "data/disc.h"
#include "data/mesh.h"

namespace rrv {

struct SeqRegion {
    int x = 0, y = 0, w = 0, h = 0;
};

struct SeqFont {
    int cellW = 0, cellH = 0, columns = 0;
    SeqRegion sheet;
    const int8_t* advance = nullptr;
};

struct IntroAtlas {
    SeqRegion p3A[18];
    SeqRegion p3B[18];
    SeqRegion p4Phase1[8];
    SeqRegion p4Phase2[3];
    SeqRegion p5[6];
    SeqRegion p6;
    SeqRegion logo;
    SeqRegion jpSub[26];
    SeqFont font10;
    int pageW = 0, pageH = 0;
};

struct EndingAtlas {
    SeqRegion band;       // 512x16 duplicated to 1024x16 so horizontal scroll wraps without GL_REPEAT
    SeqRegion p56_1c0;
    SeqRegion p56_1e0;
    SeqRegion p56_200[3];
    SeqRegion p56_timed[16];
    SeqRegion grid;       // 16x32 tile for F_246810 (dst * (rgb + a))
    int overlayW = 0, overlayH = 0;

    SeqFont font18, font19, font21;
    int fontW = 0, fontH = 0;
};

class SequenceBundle {
public:
    bool load(Disc& disc, int file);
    void clear();
    bool ready() const { return !offsets_.empty(); }
    int partCount() const { return int(offsets_.size()); }

    bool decodeSlide(int part, uint64_t tex0, int w, int h, Page& out) const;
    bool buildIntroAtlas(Disc& disc, Page& overlayPage, IntroAtlas& atlas) const;
    bool buildEndingAtlases(const Disc& disc, Page& overlayPage, Page& fontPage, EndingAtlas& atlas) const;

private:
    bool partSlice(int idx, const uint8_t*& ptr, size_t& size) const;
    std::vector<uint8_t> raw_;
    std::vector<uint32_t> offsets_;
};

}  // namespace rrv
