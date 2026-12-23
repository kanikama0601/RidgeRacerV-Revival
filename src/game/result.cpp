// How a race went, screen by screen, as the original's six functions of it have it (one a
// mode), up to the award, SAVE GAME DATA? or the menus.
#include <algorithm>

#include "game/game.h"

namespace rrv {
namespace {
constexpr uint32_t kNext = 0x332930, kNextRound = 0x32b088, kRetryWord = 0x332858, kReplayWord = 0x3328b8, kQuitGpWord = 0x32b056, kYes = 0x332840, kNo = 0x332848;
constexpr uint32_t kResultItem = 0x32b230, kSectorItem = 0x32b23a, kTaMenu = 0x32b262, kDuelMenu = 0x32b1f2, kFrMenu = 0x32b3ca, kExit = 0x332950;
constexpr int kGameOverFrames = 461, kQuitFrames = 18, kWhiteFrames = 60;
}  // namespace

// As the race ends: its replay, and leaving it, clear what it drove.
void Game::keepTimes(bool finished) {
    rs_ = {};
    rs_.course = courseId_;
    rs_.reverse = backwards();
    rs_.laps = mode_ == kTrial ? 99 : laps();
    rs_.lapMs = lapLog_;
    rs_.finished = finished;
    rs_.total = int(std::lround(total_ * 60)) * 1000 / 60;
    rs_.metres = int(std::max(0.f, v_.metres));
    if (mode_ == kTrial) {
        // The laps driven whole, and no more, are what it counts.
        rs_.total = 0;
        for (int ms : lapLog_) rs_.total += ms;
        rs_.metres = int(int64_t(lapLog_.size()) * road_.lengthCm / 100);
    }
    rs_.place = std::max(0, finishPlace_ - 1);
    rs_.round = gpAt_;
    rs_.passed = finished && (mode_ == kGrandPrix ? gpResult_ == kGpNext || gpResult_ == kGpWon : finishPlace_ == 1);
    if (mode_ == kTimeAttack) {
        // The records as they were before this race.
        const int c = recordClass(), k = courseId_;
        for (int i = 0; i < 3; ++i) {
            rs_.split[i] = rsSplits_[i];
            rs_.bestSplit[i] = rsRecord_[i];
        }
        rs_.bestLap = saved_.lapRank[c][k][0].ms;
    }
    rsAward_ = -1;
}

void Game::toResult() {
    if (awFile_ >= 0) rsAward_ = awFile_;
    // The race's cars are kept for RETRY and REPLAY; only what is on the road goes.
    rivals_.clear();
    toMenu(false);
    audio_.music.play(-1, 0);
    audio_.music.setFade(1);
    menus_.loadRaceMessages(disc_, originalMode());
    rs_.subtitle = menus_.raceSubtitle(originalMode(), gp_, duel_, taClass_);
    toScreen(kResult);
    if (mode_ == kDuel && rs_.passed) { leaveResults(); return; }
    resultState(mode_ == kDuel || mode_ == kFreeRun ? kRsLost : kRsRace);
    rs_.fade = 128;  // it comes out of black, from its first frame drawn
}

void Game::resultState(int state) {
    using R = Menus::Result;
    rsState_ = state;
    rsPhase_ = 0;
    fa_ = {};
    fa_.fade = 0;
    nkKeys_ = {};
    rsHeldFor_ = 0;
    R& r = rs_;
    r.fade = r.white = r.dialog = 0;
    r.at = 0;
    r.count = 0;
    r.items.clear();
    auto item = [&](int row, uint32_t word) { r.items.push_back({row, disc_.text(word)}); };
    switch (state) {
    case kRsRace:
        if (mode_ == kGrandPrix) {
            // "NEXT Rd." with a race to come, else NEXT; not passed, RETRY while there are
            // chances. Out of time there is nothing to replay.
            const bool more = r.passed && gpResult_ == kGpNext, retry = !r.passed && chances_ > 0;
            r.page = R::kGp;
            item(0, more ? kNextRound : retry ? kRetryWord : kNext);
            if (r.finished) item(2, kReplayWord);
            if (more || retry) item(3, kQuitGpWord);
            r.info = r.passed ? 55 : retry ? 56 : 78;
        } else if (mode_ == kTimeAttack) {
            r.page = R::kTimes;
            item(0, kResultItem);
            item(1, kSectorItem);
            if (r.finished) item(2, kReplayWord);
            item(3, kNext);
            r.info = 23;
        } else if (mode_ == kTrial) {
            r.page = R::kLaps;
            item(0, kNext);
            if (r.finished) item(1, kReplayWord);
            r.info = 10;
        } else {
            r.page = R::kPac;
            item(0, kNext);
            if (r.finished) item(2, kReplayWord);
            r.info = 6;
        }
        break;
    case kRsName:
        r.page = mode_ == kTrial ? R::kNewLaps : R::kNewTimes;
        r.name = driverName().substr(0, 8);
        r.column = r.glow = 0;
        r.info = mode_ == kTrial ? 16 : 23;
        rsPhase_ = 1;
        break;
    case kRsRanks:
        // The save's rankings, with this race's in them already.
        r.totals = saved_.totalRank[recordClass()][courseId_];
        r.bests = saved_.lapRank[recordClass()][courseId_];
        r.trials = saved_.trialRank;
        r.lapRanks = false;
        rsPhase_ = 1;
        if (mode_ == kTrial) {
            r.page = R::kLapRanks;
            if (r.finished) {
                item(0, kNext);
                r.info = 21;
            } else {
                item(0, kRetryWord);
                item(3, kExit);
                r.at = r.totalPlace >= 0 ? 1 : 0;
                r.info = 2 * r.at + 19;
            }
        } else {
            r.page = R::kTimeRanks;
            item(0, kRetryWord);
            item(1, kTaMenu);
            item(3, kExit);
            r.at = 2;
            r.info = 33;
        }
        break;
    case kRsLost:
        r.page = mode_ == kFreeRun ? R::kDistance : R::kLost;
        item(0, kRetryWord);
        if (mode_ == kDuel) item(1, kDuelMenu);
        if (mode_ == kFreeRun) item(1, kFrMenu);
        item(3, kExit);
        r.at = int(r.items.size()) - 1;
        r.info = mode_ == kDuel ? 16 : mode_ == kPacMan ? 14 : 29;
        break;
    }
}

// F_24d868 with no wrap across and F_20fb68's repeat: held, a button counts again at the
// 46th frame and each sixth after. 1 when the name is done.
int Game::resultLetters(const Input& in) {
    Menus::Result& r = rs_;
    const bool held = in.heldLeft || in.heldRight || in.heldUp || in.heldDown;
    if (!held || in.left || in.right || in.up || in.down) rsHeldFor_ = 0;
    else ++rsHeldFor_;
    const bool again = rsHeldFor_ >= 46;
    if (again) rsHeldFor_ = 40;
    const bool left = in.left || (again && in.heldLeft), right = in.right || (again && in.heldRight), up = in.up || (again && in.heldUp), down = in.down || (again && in.heldDown);
    r.glow += 2;
    if (right && r.column < 8) { ++r.column; beep(kMove); }
    else if (left && !right && r.column > 0) { --r.column; beep(kMove); }
    if (r.column < 8) {
        while (int(r.name.size()) <= r.column) r.name += ' ';
        if (up || down) {
            char& c = r.name[size_t(r.column)];
            const int was = std::clamp(int(uint8_t(c)) - 32, 0, 94);
            int now = (was + (down ? 1 : 94)) % 95;
            if (r.column == 0 && now == 0) now = 95 - was;  // no blank before the name
            c = char(32 + now);
            beep(kMove);
        }
    }
    if (!in.accept && !in.start) return 0;
    beep(kChoose);
    if (r.column < 8) { r.column = 8; return 0; }
    while (!r.name.empty() && r.name.back() == ' ') r.name.pop_back();
    return 1;
}

// The name entered goes to where the race stands in the rankings, and is the driver's from now.
void Game::nameRanks() {
    driver_ = rs_.name;
    auto name = [&](char (&to)[9]) { std::snprintf(to, sizeof to, "%.8s", driverName().c_str()); };
    if (mode_ == kTrial) {
        if (rs_.totalPlace >= 0) name(saved_.trialRank[rs_.totalPlace].name);
    } else {
        if (rs_.totalPlace >= 0) name(saved_.totalRank[recordClass()][courseId_][rs_.totalPlace].name);
        if (rs_.lapPlace >= 0) name(saved_.lapRank[recordClass()][courseId_][rs_.lapPlace].name);
    }
    keep();
}

void Game::resultFrame() {
    if (screen_ != kResult) return;
    const Input in = nkKeys_;
    nkKeys_ = {};
    ++menuFrame_;
    Menus::Result& r = rs_;
    if (r.count < 0x7fff) ++r.count;
    const bool ok = in.accept || in.start;
    auto choose = [&] {
        const int n = int(r.items.size());
        if (n < 2 || (!in.up && !in.down)) return false;
        r.at = (r.at + (in.down ? 1 : n - 1)) % n;
        r.count = 0;
        beep(kMove);
        return true;
    };
    auto toQuestion = [&] {
        entries_.clear();
        awNext_ = kReport;
        toAwardAsk();
    };
    if (rsState_ == kRsOver) {
        if (rsPhase_ < 2 && ((ok && r.glow > 1) || r.glow >= kGameOverFrames)) {
            if (ok) beep(kChoose);
            rsPhase_ = 2;
        }
        if (r.glow++ == 0 && audio_.music.file() != 21) audio_.music.play(21, 65535.f / 65536 * (0xb53b / 65536.f));  // track 22
        if (rsPhase_ < 2) return;
        const bool gone = fa_.gone();
        r.fade = fa_.fade;
        if (!gone) return;
        saved_.addEvent(9, gp_ == 5 ? 2 : gp_ != 0, 5 * difficulty_ + gp_, 0);
        audio_.music.play(-1, 0);
        gpAt_ = 0;
        entries_.clear();
        gpResult_ = kGpRacing;
        toReport();
        return;
    }
    if (rsState_ == kRsQuit) {
        // The question comes over 18 frames in the place of the times.
        if (r.dialog < kQuitFrames) { if (++r.dialog == kQuitFrames) r.count = 0; return; }
        choose();
        if (!ok) return;
        beep(kChoose);
        if (r.at == 0) {
            rsState_ = kRsOver;
            rsPhase_ = r.glow = 0;
            fa_ = {};
        } else {
            resultState(kRsRace);
            rsPhase_ = 1;
        }
        return;
    }
    if (rsState_ == kRsName) {
        if (resultLetters(in)) {
            nameRanks();
            resultState(kRsRanks);
        }
        return;
    }
    if (rsPhase_ == 0) {
        const bool coming = fa_.coming();
        r.fade = std::max(0, fa_.fade);
        if (!coming) rsPhase_ = 1;
        else return;
    }
    if (rsPhase_ == 1) {
        const bool moved = choose();
        if (rsState_ == kRsLost) {
            if (mode_ == kFreeRun) { if (moved || r.count >= 91) r.info = r.at + 32; }
            else if (moved) r.info = r.at + (mode_ == kDuel ? 17 : 15);
        } else if (rsState_ == kRsRanks && mode_ == kTimeAttack) {
            r.info = r.at + 31;
            if (in.left || in.right) { r.lapRanks = !r.lapRanks; beep(kPage); }
        } else if (rsState_ == kRsRanks && !r.finished) {
            r.info = 2 * r.at + 19;
        }
        if (rsState_ == kRsRace && mode_ == kTimeAttack && r.at < 2) r.sectors = r.at == 1;
        if (!ok) return;
        beep(kChoose);
        rsPhase_ = 2;
        // Time Attack's RESULT and SECTOR are pages, not ways out.
        if (rsState_ == kRsRace && mode_ == kTimeAttack && r.at < 2) { rsPhase_ = 1; return; }
        // These go without the black: Time Attack's and the 99 Trial's NEXT, QUIT GP.
        if (rsState_ == kRsRace) {
            const bool last = r.at == int(r.items.size()) - 1, first = r.at == 0;
            if (mode_ == kTimeAttack && last) {
                resultState(r.totalPlace >= 0 || r.lapPlace >= 0 ? kRsName : kRsRanks);
                return;
            }
            if (mode_ == kTrial && first) {
                if (rsAward_ >= 0) { leaveResults(); return; }
                resultState(r.totalPlace >= 0 ? kRsName : kRsRanks);
                return;
            }
            if (mode_ == kPacMan && first) {
                if (rsAward_ >= 0) leaveResults();
                else resultState(kRsLost);
                return;
            }
            if (mode_ == kGrandPrix && !first && r.items[size_t(r.at)].row == 3) {
                resultState(kRsQuit);
                r.items = {{0, disc_.text(kYes)}, {1, disc_.text(kNo)}};
                r.at = 1;
                r.info = 57;
                return;
            }
            if (mode_ == kGrandPrix && first && !r.passed && chances_ <= 0) {
                saved_.addEvent(10, gp_ == 5 ? 2 : gp_ != 0, 5 * difficulty_ + gp_, 0);
                rsState_ = kRsOver;
                rsPhase_ = r.glow = 0;
                fa_ = {};
                return;
            }
        }
    }
    const int row = r.items[size_t(r.at)].row;
    if (mode_ == kGrandPrix && row == 2) {  // its replay goes by way of white
        r.white = std::min(r.glow, kWhiteFrames) * 127 / kWhiteFrames;
        if (r.glow++ < kWhiteFrames) return;
        r.glow = 0;
        resultReplay();
        return;
    }
    const bool gone = fa_.gone();
    r.fade = fa_.fade;
    if (!gone) return;
    if (rsState_ == kRsRace) {
        if (mode_ != kGrandPrix) { resultReplay(); return; }
        if (!r.passed) {
            --chances_;
            gpResult_ = kGpRacing;
            raceAgain();
        } else if (gpResult_ == kGpNext) {
            ++gpAt_;
            introThenRace(gpRound(gp_, gpAt_).course, carId_, gpRound(gp_, gpAt_).time, true, [] {});
        } else leaveResults();
        return;
    }
    if (rsState_ == kRsRanks && mode_ == kTrial && r.finished) { toQuestion(); return; }
    if (row == 0) raceAgain();
    else if (row == 1) {
        // Back into the mode's own screens (F_2824a8, F_2827f8, F_282d78 at 0x1e2f040 + 0x70 = 1):
        // DUEL MENU goes to SELECT DUEL, TA MENU to SELECT COURSE with the class kept, and
        // FR MENU to SELECT COURSE; the courses at the one just driven.
        entries_.clear();
        if (mode_ == kDuel) toDuel();
        else toCourses(false);
        menuMusic();
    } else toQuestion();
}

void Game::resultHud() {
    rs_.frame = menuFrame_;
    menus_.result(rs_);
    if (rsState_ == kRsOver) {
        display_.gpOver(rs_.glow, true);
        if (rs_.fade > 0) display_.cover(uint32_t(rs_.fade));
    }
}

// What a race's cars need before it is driven or shown again: after an award, reading again.
void Game::withRivals(std::function<void()> then) {
    if (!rivalsUnloaded_) { then(); return; }
    rivalsUnloaded_ = false;
    loader_.finish();
    r_.clearEngines();
    for (size_t k = 0; k < rivalCars_.size(); ++k) {
        const auto of = std::find(rivalCar_.begin(), rivalCar_.end(), int(k));
        if (of == rivalCar_.end()) continue;
        const Rival::Entry e = entries_[size_t(of - rivalCar_.begin())];
        auto car = std::make_shared<Car>();
        loader_.add({[=] { return car->load(disc_, e.model, e.livery, e.rims, e.colours, line_); }, [=] { r_.setCar(*car, 1 + int(k)); return true; }});
    }
    toLoading(std::move(then));
}

void Game::raceAgain() {
    withRivals([this] {
        gpResult_ = kGpRacing;
        state_ = Countdown;  // so that the race is set up with its rivals
        resetRace();
        startDrive();
    });
}

void Game::resultReplay() {
    withRivals([this] {
        state_ = Countdown;
        startReplay(true);
    });
}

void Game::leaveResults() {
    awFile_ = rsAward_;
    if (mode_ == kGrandPrix) {
        // F_26bf20: the ending (0x1e2f090) once the GPs won in turn come to five (the fifth is
        // the oval's, GP 4), after any but BASIS GP; else the menus come back by the STATUS REPORT.
        entries_.clear();
        toAward(saved_.gpProgress >= 5 && gp_ != 0 ? kEnding : kReport);
        return;
    }
    toAward(kReport);
}

// The menus' tune (track 4), for the results leave it silent.
void Game::menuMusic() {
    if (audio_.music.file() != 3) audio_.music.play(3, float(0xcb66) / 65536 * (0xb53b / 65536.f));
}

}  // namespace rrv
