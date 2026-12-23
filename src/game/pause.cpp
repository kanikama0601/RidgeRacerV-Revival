#include "game/pause.h"

#include <algorithm>
#include <cmath>

namespace rrv {
namespace {
// The menu's rows (0x32a800): {word, y, name}; the words are rows of the pause art.
constexpr Pause::Item kRowHeader{0, 124, "PAUSE"}, kRowCancel{1, 170, "CANCEL"}, kRowSound{2, 210, "SOUND"}, kRowRetire{3, 250, "RETIRE"},
    kRowRestart{4, 230, "RESTART"}, kRowExit{5, 260, "EXIT"}, kRowChance{6, 300, "[Chance    ]"};

// Where the mark goes for what is chosen.
int target(int chosen, int spacing) { return chosen * spacing + 176; }
}  // namespace

void Pause::open(int mode, int chances, const std::string& subtitle) {
    open_ = true;
    mode_ = mode;
    chances_ = chances;
    subtitle_ = subtitle;
    state_ = kOpening;
    count_ = chosen_ = x_ = 0;
    // The modes' changes (0x32a930): a time attack starts again or leaves, a free run leaves.
    items_[0] = kRowHeader, items_[1] = kRowCancel, items_[2] = kRowSound, items_[3] = kRowRetire, items_[4] = kRowChance;
    last_ = 2, spacing_ = 40;
    if (mode == kTimeAttack) {
        items_[1].y = 170, items_[2].y = 200;
        items_[3] = kRowRestart, items_[4] = kRowExit;
        last_ = 3, spacing_ = 30;
    } else if (mode == kFreeRun) {
        items_[3] = kRowExit;
        items_[3].y = 250;
    }
    view_ = {};
}

// What the original works out as it draws the mark: around the ring as it opens, then a step
// at a time to what is chosen (2 rows a frame), from 244 across.
void Pause::mark() {
    if (state_ == kMenu || state_ == kRestarting) {
        if (count_ < 61) {
            const float a = radians(180 - count_ * 6);
            markX_ = int(std::cos(a) * 120) + 320;
            markY_ = 224 - int(std::sin(a) * 120);
            return;
        }
        markX_ += markX_ < 244;
    } else
        markX_ = 244;
    const int to = target(chosen_, spacing_);
    if (markY_ < to) markY_ += 2;
    else if (to < markY_) markY_ -= 2;
}

Pause::Action Pause::step(const Keys& k) {
    se_ = -1;
    tune_ = false;
    if (!open_) return kNone;
    Action act = kNone;
    auto close = [&](Action a) {
        state_ = kOpening;
        open_ = false;
        act = a;
    };
    view_.state = state_;
    switch (state_) {
    case kOpening:
        se_ = 11;
        chosen_ = count_ = x_ = 0;
        state_ = kMenu;
        view_.state = -1;  // nothing drawn this frame
        return kNone;
    case kRestarting:
    case kMenu: {
        view_.cover = state_ == kRestarting ? x_ * 127 / 60 : -1;
        if (state_ == kRestarting && ++x_ == 60) {
            close(kRestart);
            x_ = 0;
        }
        mark();
        view_.count = count_, view_.chosen = chosen_, view_.markX = markX_, view_.markY = markY_, view_.chances = chances_;
        if (view_.state == kMenu && count_ > 100 && x_ == 0) {
            if (k.up) {
                chosen_ = chosen_ ? chosen_ - 1 : last_;
                se_ = 0;
                count_ = 100;
            }
            if (k.down) {
                chosen_ = chosen_ == last_ ? 0 : chosen_ + 1;
                se_ = 0;
                count_ = 100;
            }
            // START does what CANCEL does, when CANCEL is chosen.
            const int word = items_[chosen_ + 1].word;
            if (k.decide || (k.start && word == kRowCancel.word)) {
                switch (word) {
                case 1:
                    se_ = 1;
                    close(kResume);
                    break;
                case 2:  // the original's sound settings (state 10); here the song changes
                    se_ = 2;
                    act = kSound;
                    break;
                case 3:
                case 5:
                    se_ = 2;
                    if (mode_ == kFreeRun || mode_ == kVs) {
                        // These go to their own results by way of black (F_2705a8's state 11).
                        state_ = kRetiring;
                        x_ = 0;
                        break;
                    }
                    state_ = kRetiring;
                    x_ = count_ * 4 - 180;
                    count_ = 0;
                    if (mode_ == kGp) --chances_;
                    break;
                case 4:
                    se_ = 2;
                    state_ = kRestarting;
                    break;
                }
            }
        }
        ++count_;
        break;
    }
    case kRetiring:
        if (mode_ == kFreeRun || mode_ == kVs) {
            // The menu gone, black rises over the race by 4 of 128 a frame (F_25a210).
            view_.cover = x_ += 4;
            if (x_ == 128) close(kQuit);
            break;
        }
        ++x_;
        mark();
        view_.count = count_, view_.chosen = chosen_, view_.markX = markX_, view_.markY = markY_;
        if (count_ == 160) {
            chosen_ = 0;
            x_ = 30;
            count_ = 0;
            lapTimer_ = 0;
            state_ = kAsking;
        }
        ++count_;
        break;
    case kAsking: {
        // Other modes go on to their own results once it is decided (F_26f480 and others,
        // not here): what was chosen is done at once.
        if (count_ >= 1001 && mode_ != kGp) {
            close(chosen_ == 0 ? kRetry : kQuit);
            break;
        }
        if (count_ >= 121) x_ += x_ != 30;
        view_.count = count_, view_.chosen = chosen_, view_.x = x_, view_.chances = chances_, view_.lapTimer = lapTimer_;
        lapTimer_ = std::min(lapTimer_ + 1, 900);
        if (count_ == 1060) {
            if (chosen_ == 0) {
                close(kRetry);
                break;
            }
            count_ = 1;
            state_ = kOver;
            chosen_ = 0;
            return kNone;
        }
        if (count_ < 1001 && count_ >= 161 && x_ == 30 && k.decide) {
            se_ = 2;
            count_ = 1000;
        }
        if (count_ < 1000 && chances_ >= 0) {
            if (k.up && chosen_ == 1) se_ = 0, x_ = 0, chosen_ = 0;
            if (k.down && chosen_ == 0) se_ = 0, x_ = 0, chosen_ = 1;
        }
        // Before it has all come, the button brings it at once.
        if ((x_ < 30 || count_ < 280) && k.decide) {
            count_ = 281;
            x_ = 30;
        }
        if (chances_ == -1) chosen_ = 1;  // none left: only to give up
        count_ = count_ == 280 ? 160 : count_ + 1;
        return act;
    }
    case kOver:
        if (count_ < 400 && k.decide) count_ = 400;
        if (count_ >= 460) {
            close(kGameOver);
            break;
        }
        tune_ = count_ == 1;
        view_.count = count_;
        ++count_;
        break;
    }
    return act;
}

}  // namespace rrv
