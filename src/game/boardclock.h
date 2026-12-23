// What the course's boards and signals show as a race goes on (F_221110).
#pragma once
#include "data/boards.h"

namespace rrv {

class BoardClock {
public:
    struct Now {
        enum State { kWaiting, kCounting, kGo, kRacing } state = kWaiting;  // 0x1dbe980; what follows is as kRacing
        int clock = 0;       // frames, 420 at the start (0x1dbe978)
        bool plain = false;  // a free run and the radio: no words, and the third signals blink
        int mode = 0;        // the original's: words of the place in a Grand Prix (0) alone
        int lap = 0;         // times over the line
        int done = 0;        // whole laps driven
        int laps = 0;
        int along = 0;       // points past the line, the way of the race
        int points = 0;      // of the course
        int place = 0;       // from 0
    };
    void reset() { *this = BoardClock{}; }
    void step(const Now& n);

    Boards::Show show;

private:
    enum Word { kThree = 7, kGoWord = 10, kFloorIt, kGoAhead, kFinishWord, kComeOn, kKeepUp = 16, kCatchUp = 18 };
    void words(const Now& n);
    int phase_ = 0;      // 0x333330: which signals are lit
    int cheer_ = 0;      // 0x333334: the last word on the place
    int blink_ = 0;      // 0x333350
    int lights_[3] = {128, 16, 0};  // 0x333344, 0x333348, 0x33334c
};

}  // namespace rrv
