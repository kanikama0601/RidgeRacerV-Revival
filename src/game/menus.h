// The menus before a race. The main menu and the choice of mode are drawn as the original
// draws them; the screens after those, which the original builds around rivals and a career
// this game does not have, are laid out here from the main menu's own parts.
#pragma once
#include <cstdint>
#include <string>
#include <vector>

#include "data/menuart.h"
#include "render/renderer.h"

namespace rrv {

class Menus {
public:
    explicit Menus(Renderer& r) : r_(r) {}
    // False: this disc's menus are not where they are expected; a plain menu does then.
    bool load(Disc& disc);
    bool ready() const { return art_.ready(); }

    enum { kNewEntry, kContinue, kVs, kLoad, kOption, kTopItems };
    // `frame`: since the menu came up, for the words that run up its foot.
    void top(int frame, int chosen);

    // SELECT GAME MODE and SELECT RACE MODE: a moving picture of the choice between two
    // arrows, with the team above and the information panel below.
    struct Modes {
        std::string title, name, notes[2];
        int clip = 0;              // the picture: one of bundle 682's
        bool swap = false;         // with red and green swapped, as for leaving
        int counter = 0;           // frames since the picture began; it shows every second one
        int frame = 0;             // of the menus, for the tiles behind
        int fade = 0;              // black over the choice while it comes in, 0x80 = all
        int info = 0;              // the information's message
    };
    struct Team { std::string name; int number = 0; uint32_t metres = 0; };
    void modes(const Modes& m, const Team& t);
    // The information and the buttons under it begin again, as when the menus are entered.
    void resetPanel();

    struct Item { std::string name, value; bool enabled = true; };
    void list(const std::string& label, const std::vector<Item>& items, int chosen, const std::string& note);
    void message(const std::string& label, const std::string& text);

private:
    enum Side { Left, Centre, Right };
    void side(Side s);
    void quad(Renderer::HudPage page, float x, float y, float w, float h, float u, float v, float uw, float vh, float pw, float ph, uint32_t colour);
    void quad(float x, float y, float w, float h, float u, float v, float uw, float vh, uint32_t colour) {
        quad(Renderer::kMenu, x, y, w, h, u, v, uw, vh, MenuArt::kW, MenuArt::kH, colour);
    }
    void sprite(int id, float x, float y, uint32_t colour, float w = -1);
    // A picture that fills the original's width, out to a wider screen's sides: its first and
    // last columns stretched there, as the GS draws past a clamped texture's edge.
    void across(Renderer::HudPage page, float x, float y, float w, float h, float u, float v, float pw, float ph, uint32_t colour);
    float screenLeft() const { return -x_ / scaleX_; }  // the screen's sides, on the original's
    float screenRight() const;                          // 640 wide one
    float text(int font, float x, float y, const std::string& s, uint32_t colour);
    int width(int font, const std::string& s) const;  // as the original measures, with any font's steps
    void plate(int body, int end, float x, float y, float to);
    void header(const std::string& label);
    void backdrop();
    void quiet(const std::string& s, float x, float y8, int alpha);  // the small grey words, on eighths
    // Plain shapes, coloured at each corner.
    void triangle(const float* xy, const uint32_t* colours);
    void line(float x0, float y0, float x1, float y1, uint32_t c0, uint32_t c1);
    void rect(float x, float y, float w, float h, uint32_t colour);
    uint32_t colour(int i) const;  // of the original's table of colours
    // The parts of the choice of mode.
    void tiles(int frame);
    void picture(int clip, int frame, bool swap);
    void arrow(float x, float y, float size, int dir, uint32_t colour);
    void team(const Team& t);
    void logo(const std::string& name, float x, float y, float scale);
    void info(int message);
    void guide(int kind);
    void buttons(int kind, uint32_t colour, uint32_t lines);

    Renderer& r_;
    MenuArt art_;
    std::string title_, mainMenu_;
    std::vector<std::string> ticker_;
    float titleEnd_ = 0, labelEnd_ = 0;  // from the end of the words to the end of their plate
    float scaleX_ = 1, scaleY_ = 1, x_ = 0;
    const uint8_t* advances_ = nullptr;     // every font's steps
    const uint8_t* glyphSteps_ = nullptr;   // the information's letters'
    const uint8_t* logoSteps_ = nullptr;    // the team's name's
    std::vector<uint8_t> colours_, clips_, logoFont_, messages_;
    std::vector<uint32_t> teamColours_;     // the three lines under the team's name
    std::string guideWords_[3];             // ": Select", "Button : OK.", "Button : Cancel."
    std::string nameFormat_, numberFormat_, distanceWord_, kmWord_;
    Page picture_;
    int pictureClip_ = -1, pictureFrame_ = -1;
    bool pictureSwap_ = false;
    // The information's typing and the buttons' change, kept from frame to frame as the
    // original keeps them.
    int infoMessage_ = -1, infoShown_ = 0, infoSpeed_ = 11;
    int guideWanted_ = 0, guideShown_ = 0, guideStep_ = 9;
};

}  // namespace rrv
