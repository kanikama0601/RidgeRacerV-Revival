// The pictures, letters and numbers of the original's race display.
#pragma once
#include <cstdint>
#include <string>
#include <vector>

#include "data/disc.h"
#include "data/mesh.h"
#include "math3.h"

namespace rrv {

struct HudArt {
    // A picture's place on the original's 640 by 448 screen, and in a page here.
    struct Sprite { int x, y, u, v, w, h; };
    struct Font { int w = 0, h = 0, columns = 0, u = 0, v = 0; const int8_t* advance = nullptr; };  // pictures from ' ' on
    struct Triangle { Vec3 p[3]; int colour; };
    using Shape = std::vector<Triangle>;

    static constexpr int kW = 1024, kH = 1024, kMeterW = 512, kMeterH = 1024;
    enum { kPanel, kDisc, kReplay, kPauseWords, kDots, kMap, kWhite, kSpots };

    bool loadCourse(Disc& disc, int course, Page& art);  // and all that is always the same
    bool loadMeter(Disc& disc, int type, Page& meter, Page& bar);  // by day above, by night below

    Sprite sprite(int id) const;
    // The bar of a car's rev counter: after the dial sprites, the cars with a bar in turn.
    static int barSprite(int type) { return 225 + (type == 19 ? 6 : type >= 22 ? type - 15 : type - 6); }
    uint32_t colour(int i) const { return palette_[size_t(i & 255)]; }
    float letterWidth(char c) const;
    // The section display's own digits (sprite 273): how far each moves on. 0 to 9, then
    // ' " + -, and a blank that stands first when the minutes are one digit.
    int gapAdvance(int glyph) const;
    // The section display's words, as the executable spells them.
    enum Words { kSectionWords, kRaceWords, kQualifyWords, kRankWords, kWarningWords, kCountdownWords };
    std::string words(Words w) const;
    const Shape& letter(char c) const { return letters_[c < 33 || c > 126 ? 0 : size_t(c - 32)]; }

    struct Spot { int u, v, w, h; };
    static const Spot spots[kSpots];
    Font fonts[5];  // the original's 14 to 18
    Shape needle;
    float needleX = 0, needleY = 0, needleScale = 0, needleFrom = 0, needleTo = 0, needleRate[3] = {};  // above, between, below
    int record[3][7] = {}, sector[3][7][3] = {};  // milliseconds, by class and course
    bool bar = false;
    bool ready() const { return tables_ && !needleMissing_; }

private:
    static void readShape(const uint8_t* p, const uint8_t* end, Shape& out);
    const uint8_t* tables_ = nullptr;  // the disc's
    bool needleMissing_ = true;
    std::vector<uint32_t> palette_ = std::vector<uint32_t>(256);
    std::vector<Shape> letters_ = std::vector<Shape>(95);
};

}  // namespace rrv
