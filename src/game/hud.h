// The original's race display, laid out for a wide screen: what stood at an edge of the
// original's picture stands at the same edge here.
#pragma once
#include <string>

#include "data/hudart.h"
#include "render/renderer.h"

namespace rrv {

class Pause;

class Hud {
public:
    explicit Hud(Renderer& r) : r_(r) {}
    // False: this disc's race display is not where it is expected.
    bool loadCourse(Disc& disc, int course);
    bool loadMeter(Disc& disc, int type);
    // The same in two parts, for loading on another thread: what is read from the disc (the
    // display is not ready meanwhile), then, on the main thread, what goes to the GPU.
    bool readCourse(Disc& disc, int course, Page& art);
    void useCourse(int course, const Page& art);
    bool readMeter(Disc& disc, int type, Page& meter, Page& bar);
    void useMeter(int type, const Page& meter, const Page& bar);
    bool ready() const { return course_ >= 0 && art_.ready(); }
    const HudArt& art() const { return art_; }

    struct Meter { float rpm = 0; int gear = 0, kmh = 0; bool manual = false, lit = false; };
    struct Times {
        int lap = 1, laps = 3;
        int lapTime[3] = {-1, -1, -1}, total = -1, record = -1;  // milliseconds; negative: none
        int place = 0, cars = 0;  // with rivals: the place in place of the lap
        int left = -1;            // 99 Trial: the time left, milliseconds; negative: none
    };
    // gap: `time` is how far behind the leader (or, leading, ahead of the second), and
    // there is no fastest.
    struct Sector { int number = 0, time = 0, fastest = 0; bool gap = false; };
    struct Place { Vec3 at; float yaw = 0; };  // on the disc's axes

    void meter(const Meter& m);
    void times(const Times& t);
    // `other`: a second car, in yellow (in a race, the leader, or the second when leading).
    void map(const Place& p, const Place* other = nullptr);
    // In a Grand Prix, the section display: the gap at the last section line (behind, to the
    // car that passed it before; leading, to the next car), the player's name, and which. As
    // the original plays it over 0..kSectorFrames: the heading flares in, then on the panel
    // Pac-Man chases a frightened ghost (behind) or runs ahead of the pack (leading).
    void section(int ms, const std::string& name, bool leading, int frame);
    // In a Grand Prix, as the player first crosses the line, in the section display's place:
    // the place the race must be finished in to go on.
    void raceInfo(int qualify, int frame);
    void sector(const Sector& s, int frame);          // 0 to kSectorFrames
    void wrongWay(int frame);                         // 0 to kWrongWayFrames
    void timeUp(int frame);
    // In the section display's place, under a minute left (F_254c68 kind 2): `ms` left, `frame`
    // 0 to 240.
    void gameOver(int ms, int frame);                           // from 0, as the time runs out (F_256900)
    void gpOver(int count, bool grows = false);       // F_25c998; `grows`: its bars, over the result (F_26bf20)
    void cover(uint32_t colour);                      // the whole screen (F_21e9b0)
    void countdown(int frame);                        // 1 to kCountdownFrames - 1 (original's F_256f68)
    void pause(const Pause& p);  // all of the original's pause: menu, retire, the card, the end
    void replay(int frame, int lap, int laps, const char* camera, const std::string& note);
    void title(const std::string& s, float y, float scale, uint32_t colour);  // in the large letters
    static constexpr int kSectorFrames = 360, kWrongWayFrames = 120, kCountdownFrames = 283;

private:
    enum Side { Left, Centre, Right };
    void side(Side s);
    void quad(Renderer::HudPage page, float x, float y, float w, float h, float u, float v, float uw, float vh, uint32_t colour);
    void sprite(int id, float dx, float dy, int i, int j, uint32_t colour);
    void meterSprite(int which, float dx, float dy, int i, int j, uint32_t colour = 0x80808080);
    void spot(int which, float x, float y, float w, float h, uint32_t colour);
    void fan(const Vec3* at, const uint32_t* colours, int count);
    void fan(const Vec3* at, uint32_t colour, int count);
    void box(float x, float y, float w, float h, uint32_t colour);
    void line(float x0, float x1, float y, uint32_t from, uint32_t to, float high = 2);
    float text(int font, float x, float y, const std::string& s, uint32_t colour, bool draw = true);  // gives the width
    void time(float x, float y, const int* offsets, int ms, const int* prefix, uint32_t prefixColour, uint32_t colour);
    void plate(float y);
    // What the section and sector displays share: the heading until frame 120, then the panel.
    void heading(int frame, const std::string& words, float ruleTo);  // the rule under the words ends at ruleTo
    void panel(int frame);
    void gapDigits(int ms, bool leading, uint32_t colour);  // the gap, in the section display's own digits
    void ring(int from, int radius, int width);
    void disc(float scale, uint32_t colour);
    void runningLine(int x0, int x1, int y, int t, uint32_t colour);
    void letter3d(char ch, float x, float y, float scale, float rx, float ry, float rise, uint32_t colour);
    void pauseMenu(const Pause& p);
    void retiring(const Pause& p);
    void band();
    void lapList(const Pause& p, uint32_t white);
    void asking(const Pause& p);
    void shape(const HudArt::Shape& s, float x, float y, float sx, float sy, float angle, float pivotY, uint32_t colour, int shift = -1);

    Renderer& r_;
    HudArt art_;
    int course_ = -1, type_ = -1;
    bool night_ = false;
    float scaleX_ = 1, scaleY_ = 1, x_ = 0, barMost_ = 0;
};

}  // namespace rrv
