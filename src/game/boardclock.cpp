#include "game/boardclock.h"

#include <algorithm>
#include <cmath>

namespace rrv {

void BoardClock::words(const Now& n) {
    int &start = show.start, &finish = show.finish;
    int count = 3;
    if (n.state == Now::kWaiting) {
        lights_[0] = 128;
        lights_[1] = phase_ = blink_ = 0;
        count = -1;
    } else if (n.state == Now::kGo) {
        lights_[1] = 128;
        lights_[0] = blink_ = 0;
        phase_ = 1;
        finish = -1;
    } else {
        if (phase_ == 0 && (n.clock + 13) / 60 - 4 >= 3) phase_ = 1;  // the signals change a little early
        count = n.clock / 60 - 4;
    }
    if (count < 0) { phase_ = 0; start = finish = -1; return; }
    if (count < 3) { start = kThree + count; return; }

    if (n.lap == 0) {
        start = kGoWord;
        phase_ = 1;
    } else if (phase_ == 1 && n.along >= 11) {
        phase_ = 2;
        start = -1;
    } else if (n.along <= n.points - 248 && n.along >= n.points - 250 && n.done == n.laps - 1) {
        start = kFloorIt;
    }

    // The other board: as it is neared, a word that stays until half way round.
    if (n.along <= n.points - 48 && n.along >= n.points - 50) {
        if (n.lap == 0) {
            finish = kGoAhead;
            cheer_ = -1;
        } else if (n.done == n.laps - 1) {
            finish = kFinishWord;
        } else if (finish == -1 && n.mode == 0) {
            finish = n.place < 2 ? kComeOn : n.place <= 5 ? kKeepUp : kCatchUp;
            if (finish == cheer_) ++finish;  // two for each, not the same twice running
            cheer_ = finish;
        }
    } else if (n.along > n.points / 2 - 10 && n.along < n.points / 2 + 10) {
        finish = -1;
    }
}

void BoardClock::step(const Now& n) {
    if (n.plain) {
        phase_ = 2;
        show.start = show.finish = -1;
        lights_[0] = lights_[1] = 0;
    } else {
        words(n);
    }
    for (int k = 0; k < 2; ++k) lights_[k] = phase_ == k ? std::min(lights_[k] + 10, 128) : std::max(lights_[k] - 2, 16);
    lights_[2] = 0;
    if (phase_ == 2) {
        blink_ = (blink_ + 1) % 90;
        const float turn = float(blink_) * 3.14159274f, by = (turn + turn) / 90 - 3.14159274f;
        lights_[2] = std::min(std::max(int(double((1 - std::cos(by)) * 128) * 1.2 * 0.5) + 8, 16), 128);
    }
    for (int k = 0; k < 3; ++k) show.lights[k] = uint8_t(lights_[k]);
    ++show.frame;
}

}  // namespace rrv
