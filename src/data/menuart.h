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
    // How much of the texture past a sprite's own the page keeps, for those the original draws
    // from further along: "Round" and its four numbers after it, each a step of the sprite's
    // width on; the courses' seven names and the classes' three, each a row of its height down,
    // with the one more row the original reaches.
    static void extent(int id, int& w, int& h) {
        if (id == 30) w *= 9;
        else if (id == 31) h = 7 * h + 1;
        else if (id == 32) h = 3 * h + 1;
    }
    struct Font { int w = 0, h = 0, columns = 0, u = 0, v = 0; const int8_t* advance = nullptr; };  // pictures from ' ' on
    static constexpr int kW = 2048, kH = 2048;  // wide enough for NEW ENTRY's pictures too
    // The maker emblems and class cars (file 760), the information panel and its buttons, the car selection's
    // stat labels and box (29, 110); SELECT GRAND PRIX's letters of "Round 1234", the courses'
    // names and the classes' (rows of each), its bar and its end; SELECT Time of Day's words (44..46);
    // SELECT COURSE's arrows, mark of a rival's record, plates and marks of a course run backwards; the plates;
    // SELECT Car Class's dot (95) and car illustrations (96..98); the marks behind
    // SELECT GRAND PRIX and SELECT T.A. CLASS; the tiles behind the choice of mode; the main menu's discs, words and
    // maker's mark; the marks of EXTRA's four series.
    // DESIGN's frames of its colours and its pencil (90 to 92); the menu after a race's plate, its
    // end and mark (166, 168, 170); and, of a second table (`kSecond` on), what is written over the
    // trophies and medals won.
    static constexpr int kSecond = 1000;
    static constexpr int kSprites[] = {17, 18, 19, 20, 21, 22, 23, 24, 27, 29, 30, 31, 32, 44, 45, 46, 57, 58, 59, 70, 71, 72, 73, 74, 75, 77, 79,
                                       82, 83, 84, 85, 86, 87, 88, 89, 93, 94, 95, 96, 97, 98, 99, 100, 101, 102, 103, 104, 105, 106, 108, 109, 110, 111, 112, 113, 114, 115, 116, 117, 118, 119, 120, 121, 122, 123, 124, 125, 126, 127,
                                       151, 152, 153, 154, 155, 157, 158, 159, 160, 161, 162, 163, 164, 165, 218, 219, 220, 221, 222,
                                       90, 91, 92, 166, 168, 170, kSecond + 267, kSecond + 268,
                                       // OPTION's (file 799) and RIDGE CITY FM's (521)
                                       49, 50, 51, 52, 53, 135, 136, kSecond + 280, kSecond + 281, kSecond + 282, kSecond + 283, kSecond + 284, kSecond + 285,
                                       kSecond + 286, kSecond + 287, kSecond + 288, kSecond + 289};
    static constexpr int kFonts[] = {0, 1, 2, 5, 6, 7, 8, 11, 13, 15, 17};
    // The information's letters (file 525): 16 by 16, 32 to a row.
    static constexpr int kGlyph = 16, kGlyphColumns = 32;

    bool load(Disc& disc, Page& page);
    // Part `part` of a bundle of GS uploads, sent to the GS, then `w` by `h` of what `tex0`
    // sees from `u`, `v` put into `to` at `x`, `y`. False if the part is not there.
    static bool copyPart(const std::vector<uint8_t>& bundle, int part, uint64_t tex0, int u, int v, int w, int h, Page& to, int x, int y);
    bool ready() const { return ready_; }
    const Sprite& sprite(int id) const;  // one of kSprites
    const Font& font(int id) const;      // one of kFonts
    float width(int font, const char* s) const;
    int glyphU = 0, glyphV = 0, glyphRows = 0;  // where those letters are
    // The dot of the pattern behind the main menu, and how much of the texture it repeats.
    static constexpr float kDotW = 128, kDotH = 153.6f;
    int dotU = 0, dotV = 0;
    float whiteU = 0, whiteV = 0;               // a plain place, for what has no picture

private:
    Sprite sprites_[sizeof kSprites / sizeof kSprites[0]];
    Font fonts_[sizeof kFonts / sizeof kFonts[0]];
    bool ready_ = false;
};

}  // namespace rrv
