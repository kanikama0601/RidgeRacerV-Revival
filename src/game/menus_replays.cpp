// OPTIONS' REPLAY: the replays kept, drawn with the parts of SELECT LOAD FILE (F_2ad418,
// F_2a9510, F_2a9fc8). As in menus.cpp the first call lies on top.
#include <algorithm>

#include "data/bytes.h"
#include "game/ease.h"
#include "game/menus.h"
#include "game/menutext.h"

namespace rrv {
namespace {
constexpr uint32_t kTime = 0x32c260, kYes = 0x332e00, kNo = 0x332e08, kFileWord = 0x332dc0, kDataEmpty = 0x32e0a8, kEntries = 0x303848, kBodies = 0x303990;
}

void Menus::replays(const Replays& s) {
    if (!ready()) return;
    side(Centre);
    const float left = screenLeft(), right = screenRight();
    const uint32_t white = colour(251), c243 = colour(243);
    const Replays::File& f = s.files[s.at];
    hold();
    if (s.fade > 0) rect(left, 0, right - left, 448, uint32_t(s.fade));
    if (s.ask >= 0) {
        const std::string ask = "DELETE FILE " + std::to_string(s.at + 1) + "?";
        text(8, float((640 - width(8, ask)) / 2), 109, ask, white);
        const int half = f2i(ease(s.count, 18, 315));
        line(float(320 - half), 128, float(320 + half), 128, c243, c243);
        vectorText(word(kYes), 125, 188, 1.3f, c243, s.ask == 0 ? 0xb0 : 0xb5);
        vectorText(word(kNo), 420, 188, 1.3f, c243, s.ask == 1 ? 0xb0 : 0xb5);
    } else {
        text(0, 14, 39, "REPLAY", white);
        line(8, 55, 210, 55, c243, c243);
        line(210, 55, 310, 55, c243, c243 & 0xffffff00u);
        for (int i = 0; i < Replays::kFiles; ++i) {
            const float y = float(84 + 24 * i);
            const std::string name = fill(word(kFileWord), {double(i + 1)});
            text(0, 40, y, name, colour(i == s.at ? 248 : 251));
            const Replays::File& e = s.files[i];
            const std::string what = !e.used ? "---" : !e.good ? "DATA ERROR" : e.title;
            text(6, 142, y + 1, what, i == s.at ? colour(248) : e.good ? white : less(white, 60));
        }
        const float y = float(84 + 24 * s.at);
        sprite(95, 10, y, white);
        const int half = f2i(ease(s.count, 18, float(width(0, fill(word(kFileWord), {double(s.at + 1)})) / 2)));
        const uint32_t pill = less(white, std::min(127, f2i(127.f - ease(s.count, 18, 127))));
        sprite(84, 28, y - 4, pill, float(2 * half + 14));
        sprite(88, float(2 * half + 42), y - 4, pill);
        sprite(95, 375, 118, white);
        if (!f.used) text(6, 400, 120, word(kDataEmpty), white);
        else if (!f.good) text(6, 400, 120, "DATA ERROR", white);
        else {
            auto clock = [&](int ms) { return fill(word(kTime), {double(ms / 60000), double(ms / 1000 % 60), double(ms % 1000)}); };
            const uint8_t* entry = words_->table(kEntries + uint32_t(12 * f.car));
            float at = 120;
            auto row = [&](const std::string& name, const std::string& value) {
                text(6, 400, at, name, colour(248));
                text(6, 500, at, value, white);
                at += 20;
            };
            if (!f.race.empty()) row("RACE", f.race);
            if (f.round) row("ROUND", std::to_string(f.round));
            row("COURSE", courseName(f.course % 7));
            if (entry) row("CAR", word(kBodies + uint32_t(u16(entry)) * 24));
            if (f.place) row("PLACE", std::to_string(f.place) + " / " + std::to_string(f.cars));
            row("LAPS", std::to_string(f.laps));
            row("TOTAL", clock(f.total));
            row("BEST LAP", clock(f.best));
        }
    }
    release();
    panel();
    const uint32_t ink = 0x0000007f;
    if (s.ask >= 0) text(6, 80, 380, "LEFT / RIGHT : SELECT     CROSS : OK     CIRCLE : CANCEL", ink);
    else text(6, 80, 380, f.good ? "CROSS : PLAY     SQUARE : DELETE     CIRCLE : BACK" : f.used ? "SQUARE : DELETE     CIRCLE : BACK" : "CIRCLE : BACK", ink);
}

}  // namespace rrv
