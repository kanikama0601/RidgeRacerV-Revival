// Replays kept in files, and OPTIONS' REPLAY where they are watched and deleted. The original
// has neither: this is this game's own, in the manner of its save files' screen.
#include <algorithm>
#include <cmath>
#include <cstdio>

#include "game/game.h"

namespace rrv {
namespace {
constexpr uint32_t kModeNames = 0x32b9c0;  // 16 to a mode, after EXIT's
}

ReplayFile Game::replaySlot(int k) const {
    const size_t slash = savePath_.find_last_of("/\\");
    char name[24];
    std::snprintf(name, sizeof name, "replay%02d.dat", k + 1);
    return ReplayFile((slash == std::string::npos ? std::string() : savePath_.substr(0, slash + 1)) + name);
}

// ---- Saving ----

// As the countdown of a race driven begins: all it was set up with.
void Game::tapeStart() {
    ReplayData d;
    d.mode = mode_;
    d.gp = gp_;
    d.gpAt = gpAt_;
    d.gpLaps = gpLaps_;
    d.duel = duel_;
    d.taClass = taClassChosen_ ? taClass_ : -1;
    d.difficulty = difficulty_;
    d.course = courseId_;
    d.time = courseTime_;
    d.car = carId_;
    d.manual = manual_;
    d.song = song_;
    d.gridSteps = gridSteps_;
    d.model = look_.model;
    d.livery = look_.livery;
    d.rims = look_.rims;
    d.number = look_.number;
    d.colours = look_.colours;
    if (!rivals_.empty()) {
        d.seeds = seeds_;
        d.grid.assign(rivalGrid_.begin(), rivalGrid_.end());
    }
    d.cars = int(rivals_.size()) + 1;
    tape_ = std::move(d);
    tapeSlot_ = -1;
}

// As it has ended, before its own replay clears it.
void Game::tapeEnd() {
    tape_.total = int(std::lround(total_ * 60)) * 1000 / 60;
    tape_.best = lapLog_.empty() ? 0 : *std::min_element(lapLog_.begin(), lapLog_.end());
    tape_.laps = int(lapLog_.size());
    tape_.place = rivals_.empty() ? 0 : finishPlace_;
}

// Asked for while the race's replay runs: into the first empty file; with none, the oldest
// is replaced once asked for again.
void Game::saveReplay() {
    if (watching_ || savePath_.empty() || tapeSlot_ >= 0) return;
    int empty = -1, oldest = 0, first = 0, last = 0;
    for (int k = 0; k < kReplaySlots; ++k) {
        const ReplayFile f = replaySlot(k);
        if (!f.present()) { if (empty < 0) empty = k; continue; }
        ReplayData d;
        const int serial = f.load(d) ? d.serial : 0;  // one that cannot be read goes first
        if (k == 0 || serial < first) { first = serial; oldest = k; }
        last = std::max(last, serial);
    }
    if (empty < 0 && tapeFull_ < 0) {
        tapeFull_ = oldest;
        tapeFailed_ = false;
        se(kRefused);
        return;
    }
    const int slot = empty >= 0 ? empty : tapeFull_;
    tape_.serial = last + 1;
    tape_.controls = record_;
    tapeFailed_ = !replaySlot(slot).save(tape_);
    std::vector<Controls>().swap(tape_.controls);
    tapeFull_ = -1;
    if (tapeFailed_) { se(kRefused); return; }
    tapeSlot_ = slot;
    beep(kChoose);
}

std::string Game::replayNote() const {
    if (watching_ || savePath_.empty()) return {};
    if (tapeSlot_ >= 0) return "SAVED : FILE " + std::to_string(tapeSlot_ + 1);
    if (tapeFull_ >= 0) return "FILES FULL - SQUARE BUTTON : REPLACE FILE " + std::to_string(tapeFull_ + 1);
    if (tapeFailed_) return "SAVE FAILED - SQUARE BUTTON : TRY AGAIN";
    return "SQUARE BUTTON : SAVE REPLAY";
}

// ---- The screen ----

void Game::toReplays(int at) {
    toScreen(kReplays);
    fa_ = {};
    rv_ = {};
    rv_.at = at;
    readReplays();
    nkKeys_ = {};
}

void Game::readReplays() {
    for (int k = 0; k < kReplaySlots; ++k) {
        Menus::Replays::File& f = rv_.files[k];
        f = {};
        const ReplayFile file = replaySlot(k);
        if (savePath_.empty() || !file.present()) continue;
        ReplayData d;
        f.used = true;
        f.good = file.load(d);
        if (!f.good) continue;
        f.title = disc_.text(kModeNames + 16 * uint32_t(d.mode + 1));
        if (d.mode == kGrandPrix) {
            f.race = menus_.gpName(d.gp, d.difficulty);
            f.round = d.gpAt + 1;
        } else if (d.mode == kDuel || d.mode == kTimeAttack) {
            f.race = menus_.raceSubtitle(d.mode, 0, d.duel, std::max(0, int(d.taClass)));
        }
        f.course = d.course;
        f.car = d.car;
        f.total = d.total;
        f.best = d.best;
        f.place = d.place;
        f.cars = d.cars;
        f.laps = d.laps;
    }
}

void Game::replaysFrame() {
    if (screen_ != kReplays) return;
    const Input in = nkKeys_;
    nkKeys_ = {};
    ++rv_.count;
    if (fa_.coming()) return;
    const Menus::Replays::File& f = rv_.files[rv_.at];
    if (fa_.state > 1) {
        if (!fa_.gone()) return;
        if (fa_.state == 2) { watchReplay(rv_.at); return; }
        leaveReplays();
        return;
    }
    const bool ok = in.accept || in.start;
    if (rv_.ask >= 0) {
        if (in.left || in.right) { rv_.ask ^= 1; beep(kMove); }
        else if (ok && rv_.ask == 0) {
            beep(kChoose);
            replaySlot(rv_.at).remove();
            readReplays();
            rv_.ask = -1;
            rv_.count = 0;
        } else if (ok || in.back) { beep(kBack); rv_.ask = -1; rv_.count = 0; }
        return;
    }
    if (in.up || in.down) {
        rv_.at = (rv_.at + (in.down ? 1 : kReplaySlots - 1)) % kReplaySlots;
        rv_.count = 0;
        beep(kMove);
    } else if (ok) {
        if (f.good) { beep(kChoose); fa_.state = 2; }
        else se(kRefused);
    } else if (in.next) {
        if (f.used) { beep(kChoose); rv_.ask = 1; rv_.count = 0; }
        else se(kRefused);
    } else if (in.back) {
        beep(kBack);
        fa_.state = 3;
    }
}

// Back to OPTIONS. Watching has read other courses and cars: the player's own are read again,
// as what is kept (keep()) goes by them.
void Game::leaveReplays() {
    auto back = [this] { optionChoice_ = kReplayFiles; toScreen(kOptions); };
    if (!watched_) { back(); return; }
    watched_ = false;
    loader_.finish();
    loadCourseStep(home_.course, home_.time);
    auto k = std::make_shared<CarRead>();
    const int car = home_.car;
    const Look look = lookOf(car);
    loader_.add({[=] { return readCar(*k, car, look); }, [=] { return useCar(*k); }});
    toLoading([=] { toMenu(); back(); });
    loadPlain_ = true;
}

// ---- Watching ----

void Game::watchReplay(int slot) {
    auto d = std::make_shared<ReplayData>();
    if (!replaySlot(slot).load(*d)) { se(kRefused); toReplays(slot); return; }
    loader_.finish();
    // Before CONTINUE no course is read (leaveBoot): the saved one is then the player's.
    if (!watched_) home_ = courseId_ >= 0 ? Home{courseId_, courseTime_, carId_} : Home{saved_.course, -1, saved_.car};
    watched_ = watching_ = true;
    was_ = {mode_, gp_, gpAt_, gpLaps_, duel_, taClass_, difficulty_, song_, finishPlace_, taClassChosen_, manual_, gpResult_};
    watchLook_ = {d->model, d->livery, d->rims, d->number, d->colours};
    mode_ = Mode(d->mode);
    gp_ = d->gp;
    gpAt_ = d->gpAt;
    gpLaps_ = d->gpLaps;
    duel_ = d->duel;
    taClassChosen_ = d->taClass >= 0;
    taClass_ = std::max(0, int(d->taClass));
    difficulty_ = d->difficulty;
    manual_ = d->manual != 0;
    song_ = d->song;
    entries_.clear();
    loadRaceThen(d->course, d->car, d->time, !d->grid.empty(), [this, d] { watchGrid(d); });
}

// Read: the race is set up as it was, and its frames on the grid are run again, some at each
// of NOW LOADING's, up to where its countdown began.
void Game::watchGrid(std::shared_ptr<ReplayData> d) {
    if (d->grid.size() != entries_.size()) { stopWatching(true); return; }
    seeds_ = d->seeds;
    rivalGrid_.assign(d->grid.begin(), d->grid.end());
    state_ = Countdown;
    resetRace();
    constexpr int kAtOnce = 20;
    for (int left = d->gridSteps; left > 0; left -= kAtOnce)
        loader_.add({{}, [=] {
                         for (int i = std::min(left, kAtOnce); i > 0; --i) drive({}, Vehicle::Grid);
                         return true;
                     }});
    toLoading([this, d] {
        replayGrid_ = {v_, rivals_, gridFrame_};
        record_ = std::move(d->controls);
        finishPlace_ = d->place;
        state_ = Countdown;
        replayView_ = 0;
        startReplay(true);
    });
}

void Game::stopWatching(bool failed) {
    watching_ = false;
    mode_ = was_.mode;
    gp_ = was_.gp;
    gpAt_ = was_.gpAt;
    gpLaps_ = was_.gpLaps;
    duel_ = was_.duel;
    taClass_ = was_.taClass;
    difficulty_ = was_.difficulty;
    song_ = was_.song;
    finishPlace_ = was_.finishPlace;
    taClassChosen_ = was_.taClassChosen;
    manual_ = was_.manual;
    gpResult_ = was_.gpResult;
    entries_.clear();
    rivals_.clear();
    record_.clear();
    replayGrid_ = {};
    toMenu();
    toReplays(rv_.at);
    if (failed) se(kRefused);
}

}  // namespace rrv
