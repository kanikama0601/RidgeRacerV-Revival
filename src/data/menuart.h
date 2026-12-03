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
    static constexpr int kW = 512, kH = 512;
    // The plates, the main menu's discs, words and maker's mark; three of the fonts.
    static constexpr int kSprites[] = {83, 85, 87, 89, 151, 152, 153, 154, 155, 157, 158, 159, 160, 161, 162, 163, 164, 165};
    static constexpr int kFonts[] = {2, 5, 6};

    bool load(Disc& disc, Page& page);
    bool ready() const { return ready_; }
    const Sprite& sprite(int id) const;  // one of kSprites
    const Font& font(int id) const;      // one of kFonts
    float width(int font, const char* s) const;

private:
    Sprite sprites_[sizeof kSprites / sizeof kSprites[0]];
    Font fonts_[sizeof kFonts / sizeof kFonts[0]];
    bool ready_ = false;
};

}  // namespace rrv
