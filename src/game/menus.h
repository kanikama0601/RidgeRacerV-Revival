// The menus before a race. The main menu is drawn as the original draws it; the screens
// after it, which the original builds around rivals and a career this game does not
// have, are laid out here from the main menu's own parts.
#pragma once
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
    void top(int frame, int chosen, const bool enabled[kTopItems]);

    struct Item { std::string name, value; bool enabled = true; };
    void list(const std::string& label, const std::vector<Item>& items, int chosen, const std::string& note);
    void message(const std::string& label, const std::string& text);

private:
    enum Side { Left, Centre, Right };
    void side(Side s);
    void quad(float x, float y, float w, float h, float u, float v, float uw, float vh, uint32_t colour);
    void sprite(int id, float x, float y, uint32_t colour, float w = -1);
    float text(int font, float x, float y, const std::string& s, uint32_t colour);
    void plate(int body, int end, float x, float y, float to);
    void header(const std::string& label);
    void backdrop();
    void quiet(const std::string& s, float x, float y8, int alpha);  // the small grey words, on eighths

    Renderer& r_;
    MenuArt art_;
    std::string title_, mainMenu_;
    std::vector<std::string> ticker_;
    float titleEnd_ = 0, labelEnd_ = 0;  // from the end of the words to the end of their plate
    float scaleX_ = 1, scaleY_ = 1, x_ = 0;
};

}  // namespace rrv
