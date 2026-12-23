// The original's pause (F_25ce70, called by the race each frame while it waits): the menu,
// which differs by mode, and after a retire the animation, the card that asks whether to try
// again, and in a Grand Prix the end of it (F_25c998).
#pragma once
#include <string>
#include <vector>

namespace rrv {

class Pause {
public:
    // The original's numbers for the modes ([0x1dbe520]).
    enum Mode { kGp, kDuel, kTimeAttack, kFreeRun, kTrial, kPacMan, kVs };
    // Its states ([0x332700]; 10, the sound settings, is not here).
    enum State { kOpening = 0, kMenu = 1, kRetiring = 2, kAsking = 3, kOver = 4, kRestarting = 20 };
    // What the race is to do, as the original's answer tells its caller.
    enum Action { kNone, kResume, kSound, kRestart, kRetry, kQuit, kGameOver };
    struct Keys { bool up = false, down = false, decide = false, start = false; };
    // A row of the menu (the table at 0x32a800, changed by mode from 0x32a930).
    struct Item { int word = 0, y = 0; const char* name = ""; };

    // `chances`: a Grand Prix's ([0x1e2b980]), which a retire uses up. `laps`/`lap`/`lapMs`:
    // the race's laps, the lap the player is on (0 before the line) and the laps' times so far.
    void open(int mode, int chances, const std::string& subtitle);
    void setLaps(int laps, int lap, const std::vector<int>& lapMs) { laps_ = laps, lap_ = lap, lapMs_ = lapMs; }
    // One frame, as the original's. `se`: what it plays this frame, -1 none.
    Action step(const Keys& k);

    // What the original draws this frame: the state and counters as they stood as it drew.
    struct View {
        int state = -1;  // -1: nothing
        int count = 0, chosen = 0, x = 0, markX = 0, markY = 0, chances = 0, lapTimer = 0;
        int cover = -1;  // state 20, or 2 of a free run: the black over it, of 127 or 128
    };
    const View& view() const { return view_; }
    bool open() const { return open_; }
    int state() const { return state_; }
    bool startsTune() const { return tune_; }  // the end of a Grand Prix's tune, this frame
    int mode() const { return mode_; }
    int chances() const { return chances_; }
    int last() const { return last_; }
    int spacing() const { return spacing_; }
    const Item& item(int i) const { return items_[i]; }
    const std::string& subtitle() const { return subtitle_; }
    int laps() const { return laps_; }
    int lap() const { return lap_; }
    const std::vector<int>& lapMs() const { return lapMs_; }
    int lapTimer() const { return lapTimer_; }  // counter 5: frames since the card came, to 900
    int se() const { return se_; }
    std::string note;  // under SOUND: the song (this port's own)
    // The original's angles: degrees, brought within a half turn (F_25a480), to radians.
    static float radians(int degrees) {
        float d = float(degrees);
        while (d > 180) d -= 360;
        while (d < -180) d += 360;
        return d * 0.0174532924f;
    }

private:
    void mark();

    View view_;
    bool open_ = false, tune_ = false;
    int mode_ = kGp, state_ = kOpening, count_ = 0, chosen_ = 0, x_ = 0, markX_ = 0, markY_ = 0;
    int chances_ = 0, last_ = 2, spacing_ = 40, laps_ = 0, lap_ = 0, lapTimer_ = 0, se_ = -1;
    Item items_[5];
    std::string subtitle_;
    std::vector<int> lapMs_;
};

}  // namespace rrv
