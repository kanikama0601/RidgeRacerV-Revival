// What is kept between plays: the records and the player's choices. One small file, written
// whole to a new name and then put in place; if the power is cut between the two, the new
// one is read.
#pragma once
#include <cstdint>
#include <string>

#include "game/settings.h"

namespace rrv {

// How the team's cars look (0x1e2ba23 to 0x1e2ba5f): what NEW ENTRY and DESIGN choose.
struct TeamDesign {
    uint8_t colours[3][4][3] = {};  // USER SET A to C, four colours of red, green, blue each
    int32_t set = 0;                // the one the cars wear
    int32_t pattern = 0;            // the livery: LINE, TWO-TONE, TRICOLOR
    int32_t wheel = 0;              // TYPE-S, G, R
    // On the doors: 99 for a new team, lower with what it wins, and once it is 1 the player's
    // own to choose (`numberOpen`).
    int32_t number = 99, numberOpen = 0;
};

struct SaveData {
    static constexpr int kClasses = 3, kCourses = 7, kSectors = 3;
    // Milliseconds; negative: none set yet, and the disc's own record stands.
    int32_t lap[kClasses][kCourses];
    int32_t sector[kClasses][kCourses][kSectors];
    int32_t total[kClasses][kCourses];
    // The player's choices.
    int32_t course = 0, car = 0, variant = 0, song = 0, camera = 0;
    bool manual = false;
    int32_t races = 0;  // run to the finish
    int32_t difficulty = 0;  // the career's, chosen at NEW ENTRY: 0 EASY, 1 NORMAL, 2 HARD (version 2 on)
    // Entered at NEW ENTRY (version 3 on): the team's name (16 letters at most) and its
    // driver's (8), empty when none was entered, and its paint, TYPE A to D as 0 to 3.
    char team[17] = {}, driver[9] = {};
    int32_t paint = 0;
    // Version 4 on. How far the team has driven, in metres (the original's 0x1e2b9c0), and
    // whether the 99 TRIAL is open (0x1e2b9e5): past 999 km, or the BATTLE ROYAL won.
    int32_t metres = 0, trialOpen = 0;
    // The original's event history (0x1e2dc44, count 0x1e2dcb8): what has happened since the
    // last STATUS REPORT, each as three numbers and the message that tells it (F_251660).
    static constexpr int kEvents = 29;
    struct Event { uint8_t a = 0, b = 0, c = 0, type = 0; };
    Event events[kEvents];
    int32_t eventCount = 0;
    void addEvent(int type, int a, int b, int c);
    void clearEvents();  // F_251a30
    // Version 5 on. The team's design; the trophies (BASIS, EXTRA's four, MAXIMUM's, 99 TRIAL,
    // PAC-MAN: 0x1e2db68) and medals (0x1e2db70: 3 to 7 the five duels', the first three never
    // given) won.
    static constexpr int kGps = 6, kDuels = 5, kAwards = 8, kHistory = 30, kTop = 5;
    TeamDesign design;
    int32_t trophy[kAwards] = {}, medal[kAwards] = {};
    int32_t gpWins[kGps] = {}, gpPerfect[kGps] = {};  // 0x1e2b9c6, 0x1e2b9ce
    int32_t duelWins[kDuels] = {}, pacWins = 0;       // 0x1e2b9d6, 0x1e2b9df
    // In milliseconds (0x1e2d8bc, 0x1e2db60).
    int32_t duelLap[kDuels] = {}, duelTotal[kDuels] = {}, pacLap = 0, pacTotal = 0;
    // Time Attack's five best of each class and course (0x1e2bc50 a lap's, 0x1e2c0b0 a race's)
    // and the 99 Trial's (0x1e2dae8, 0x1e2db38). `ranked`: these, the records above and the design
    // have been given their first values from the disc.
    struct Rank { int32_t ms = 0; char name[9] = {}; };
    struct TrialRank { int32_t laps = 0, ms = 0, metres = 0; char name[9] = {}; };
    int32_t ranked = 0;
    int32_t taFirst[kClasses][kCourses] = {};  // the first place of a race's once beaten (0x1e2d890)
    Rank lapRank[kClasses][kCourses][kTop], totalRank[kClasses][kCourses][kTop];
    TrialRank trialRank[kTop];
    // Every race since the team was made (0x1e2b9c4), and the last thirty (0x1e2ba54), the
    // newest first: its kind (0 GRAND PRIX, 1 DUEL, 2 TIME ATTACK, 3 FREE RUN, 4 99 TRIAL, 5
    // PAC-MAN), which of that kind, the car, the course, how it went, its time and its best
    // lap (a Grand Prix's: the round; a free run's: the metres; a trial's: the laps).
    struct Past { uint8_t kind = 0, sub = 0, car = 0, course = 0, result = 0; int32_t ms = 0, best = 0; };
    int32_t raced = 0;
    Past past[kHistory];
    void addPast(const Past& p);  // F_28b1e8
    void lowerNumber(int by);     // F_273ad8: the car's number, with its event
    // Version 6 on. Each car's (0x1e2ba08, by car id): 0 not had, 1 had for the Grand Prix
    // only, 2 had everywhere (a Grand Prix won with it, or given). A new team has the six
    // standard cars at 1 (F_279ed8). The DESIGN patterns open after the first (0x1e2ba26).
    // A car won and not yet shown (0x1e2ba2b: 1; 0 one that may yet be won; -1 none), and which
    // (0x1e2ba2c); the car select sets both, the Grand Prix and the duels' wins give it.
    static constexpr int kCars = 27;
    int8_t carState[kCars] = {};
    int32_t patterns = 0;
    int32_t newCarFlag = -1, newCar = 0;
    bool has(int car) const { return car >= 0 && car < kCars && carState[car] >= 2; }
    void openAll();  // files from before version 6: all was open then
    // Version 7 on. The Grand Prix won in turn (0x1e2b9be): one more only for a win of the GP
    // of that number (F_26bf20), so EXTRA's GP n opens with n of them, and from 5 a GP other
    // than BASIS won ends in the ending. Classes after STANDARD (0x1e2b9bf): EXTRA with the
    // first, MAXIMUM with the fifth at difficulty 2.
    int32_t gpProgress = 0, gpClasses = 0;
    void winGp(int gp);
    void deriveProgress();  // files from before version 7: from the GPs won in their order
    // Version 8 on. The songs open (0x1e2dcbc): 10 at a new entry, 13 past 765 km, 14 past
    // 3,000 km with two Grand Prix won in turn (F_24d458).
    int32_t songsOpen = 10;
    // Version 9 on. The duels (0x1e2b9f8): 0 or 1 shut, 2 open, 3 won. One of the first four
    // opens when its rival's first place in Time Attack is beaten in both STANDARD and EXTRA,
    // the BATTLE ROYAL when those four are won. PAC-MAN's race (0x1e2b9e6) opens with its car.
    // The modes themselves are offered once open (0x1e2b9e0; F_279ed8 starts with three).
    int32_t duelState[kDuels] = {}, pacOpen = 0;
    static constexpr int kDuelRivals = 4;
    // By class, the course whose first place each of those rivals holds (0x1e2ba00).
    static constexpr int kRivalCourse[2][kDuelRivals] = {{3, 0, 2, 1}, {4, 1, 5, 0}};
    static int rivalOf(int cls, int course);  // -1: none's
    bool rivalLeads(int cls, int course) const { return rivalOf(cls, course) >= 0 && !taFirst[cls][course]; }
    void beatRival(int rival);  // F_26f480, one class's
    void winDuel(int duel);     // F_26d6c0, the first time
    int duelsOpen() const { int n = 0; for (int32_t s : duelState) n += s >= 2; return n; }
    // Files from before version 9, when every mode was offered: only what the original would
    // have open by now, whatever has been raced.
    void deriveOpen();
    void drive(uint32_t metres);  // F_24d458: so far more, and what that brings
    Settings settings;
    SaveData();
};

class SaveFile {
public:
    explicit SaveFile(std::string path = {}) : path_(std::move(path)) {}
    bool enabled() const { return !path_.empty(); }
    bool exists() const;
    bool present() const;  // a file there, whether or not it can be read
    // False: none, or not one of these files; `out` is then left alone.
    bool load(SaveData& out) const;
    bool save(const SaveData& in) const;
    long long stamp() const;  // when it was last written; -1: not there
    const std::string& path() const { return path_; }

private:
    std::string path_;
};

}  // namespace rrv
