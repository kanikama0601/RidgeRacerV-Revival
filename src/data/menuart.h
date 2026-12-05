// The pictures and letters of the original's menus, gathered in one page.
#pragma once
#include <cstdint>
#include <vector>

#include "data/disc.h"
#include "data/mesh.h"

namespace rrv {

struct MenuArt {
    // `x`, `y`: added to where it is drawn, on the original's 640 by 448 screen; `u`, `v`:
    // its place in the page.
    struct Sprite { int x = 0, y = 0, w = 0, h = 0, u = 0, v = 0; };
    struct Font { int w = 0, h = 0, columns = 0, u = 0, v = 0; const int8_t* advance = nullptr; };  // pictures from ' ' on
    static constexpr int kW = 1024, kH = 1024;
    // The information panel and its buttons; the plates; the tiles behind the choice of mode;
    // the main menu's discs, words and maker's mark.
    static constexpr int kSprites[] = {27, 71, 72, 75, 77, 79, 83, 85, 87, 89, 116, 117, 118, 119,
                                       151, 152, 153, 154, 155, 157, 158, 159, 160, 161, 162, 163, 164, 165};
    static constexpr int kFonts[] = {1, 2, 5, 6, 7, 15};
    // The information's letters (file 525): 16 by 16, 32 to a row.
    static constexpr int kGlyph = 16, kGlyphColumns = 32;

    bool load(Disc& disc, Page& page);
    bool ready() const { return ready_; }
    const Sprite& sprite(int id) const;  // one of kSprites
    const Font& font(int id) const;      // one of kFonts
    float width(int font, const char* s) const;
    int glyphU = 0, glyphV = 0, glyphRows = 0;  // where those letters are
    float whiteU = 0, whiteV = 0;               // a plain place, for what has no picture

private:
    Sprite sprites_[sizeof kSprites / sizeof kSprites[0]];
    Font fonts_[sizeof kFonts / sizeof kFonts[0]];
    bool ready_ = false;
};

}  // namespace rrv
