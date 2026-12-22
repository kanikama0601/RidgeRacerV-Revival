// What a team has: its design, the records and the history it is given at first (F_27a354,
// F_279f20), and the factory's DESIGN, GARAGE and RECORD, where it is seen and changed. Each
// function keeps the original's order of what it does.
#include <algorithm>
#include <cmath>
#include <cstdio>
#include <cstring>

#include "data/bytes.h"
#include "game/ease.h"
#include "game/game.h"
#include "game/ps2math.h"

namespace rrv {

namespace {
constexpr int kCourseCount = 7, kCarCount = 27;
constexpr uint32_t kPaints = 0x3043f8;       // four colours to a row, 12 bytes: TYPE A to D in each pattern
constexpr uint32_t kSwatches = 0x30ae70;     // PALLETE's sixteen, a word to a part
constexpr uint32_t kRecordNames = 0x32c3b0;  // nine letters each
// Milliseconds: Time Attack's by class (14 courses each), the duels' by difficulty (5 each).
constexpr uint32_t kLapRecords = 0x30a3f8, kTotalRecords = 0x30a4a0, kDuelLaps = 0x32c468, kDuelTotals = 0x32c4a8;
constexpr int kPacLap = 0xd9d5, kPacTotal = 0x2a6c5;
// The 99 Trial's five: 99 laps and 11 fewer each, of 4108 m, and
// their times, ten minutes apart.
constexpr int kTrialMs = 0x5b907d, kTrialStep = 0x927c0, kTrialLapMetres = 0x100c;
constexpr int kRival[2][4] = {{3, 0, 2, 1}, {4, 1, 5, 0}};  // the courses whose first is a duel's rival
constexpr int kAwardTune = 20, kAwardBank = 983;  // R5.ALL's: its track 21; the fanfare
constexpr float kAwardLevel = 0xb53b / 65536.f;
}  // namespace

bool Game::rivalsCourse(int cls, int course) {
    return cls < 2 && std::find(kRival[cls], kRival[cls] + 4, course) != kRival[cls] + 4;
}

void Game::fillTeam() {
    if (saved_.ranked) return;
    TeamDesign& d = saved_.design;
    for (int s = 0; s < 3; ++s) {
        // USER SET A as NEW ENTRY's paint (F_285548), B and C the next two rows.
        const int row = s ? s : std::clamp(int(saved_.paint), 0, 3);
        if (const uint8_t* c = disc_.table(kPaints + uint32_t(12 * row))) std::copy(c, c + 12, &d.colours[s][0][0]);
    }
    // Before version 5 the car select's one choice was the pattern and the wheels.
    d.pattern = d.wheel = std::clamp(int(saved_.variant), 0, 2);
    const uint8_t* names = disc_.table(kRecordNames);
    if (!names || !disc_.table(kLapRecords) || !disc_.table(kTotalRecords)) return;
    auto name = [&](char* to, int i) { std::snprintf(to, 9, "%.8s", reinterpret_cast<const char*>(names + 9 * i)); };
    for (int c = 0; c < SaveData::kClasses; ++c)
        for (int k = 0; k < SaveData::kCourses; ++k) {
            const uint32_t at = uint32_t(c * 56 + k * 4);
            for (int i = 0; i < SaveData::kTop; ++i) {
                SaveData::Rank &lap = saved_.lapRank[c][k][i], &total = saved_.totalRank[c][k][i];
                lap.ms = int(u32(disc_.table(kLapRecords + at))) + 2000 * i;
                total.ms = int(u32(disc_.table(kTotalRecords + at))) + 4000 * i;
                name(lap.name, i);
                name(total.name, i);
            }
            for (int j = 0; c < 2 && j < 4; ++j)
                if (kRival[c][j] == k) name(saved_.lapRank[c][k][0].name, 5 + j), name(saved_.totalRank[c][k][0].name, 5 + j);
            // The bests an earlier version kept take their places.
            if (saved_.lap[c][k] >= 0) placeRank(saved_.lapRank[c][k], saved_.lap[c][k]);
            if (saved_.total[c][k] >= 0) {
                if (saved_.total[c][k] < saved_.totalRank[c][k][0].ms) saved_.taFirst[c][k] = 1;
                placeRank(saved_.totalRank[c][k], saved_.total[c][k]);
            }
        }
    for (int k = 0; k < SaveData::kDuels; ++k) {
        const uint32_t at = uint32_t(std::clamp(int(saved_.difficulty), 0, 2) * 20 + 4 * k);
        if (const uint8_t* p = disc_.table(kDuelLaps + at)) saved_.duelLap[k] = int(u32(p));
        if (const uint8_t* p = disc_.table(kDuelTotals + at)) saved_.duelTotal[k] = int(u32(p));
    }
    saved_.pacLap = kPacLap;
    saved_.pacTotal = kPacTotal;
    for (int i = 0; i < SaveData::kTop; ++i) {
        SaveData::TrialRank& r = saved_.trialRank[i];
        r.laps = 99 - 11 * i;
        r.ms = kTrialMs - kTrialStep * i;
        r.metres = r.laps * kTrialLapMetres;
        name(r.name, i);
    }
    saved_.ranked = 1;
}

// The driver's name, as the rankings take it (0x1e2b9b4).
std::string Game::driverName() const { return driver_.empty() ? disc_.text(0x32d0a8) : driver_; }

int Game::placeRank(SaveData::Rank (&r)[SaveData::kTop], int ms) const {
    int at = 0;
    while (at < SaveData::kTop && ms >= r[at].ms) ++at;
    if (at == SaveData::kTop) return at;
    for (int k = SaveData::kTop - 1; k > at; --k) r[k] = r[k - 1];
    r[at].ms = ms;
    std::snprintf(r[at].name, sizeof r[at].name, "%.8s", driverName().c_str());
    return at;
}

// F_24d790: the factory's menu again, on the choice left.
void Game::toFactory(int at) {
    toModes(kModes);
    modeChoice_ = at;
    nkKeys_ = {};
}

// ---- GARAGE (F_27ac28) ----

void Game::toGarage(int at) {
    toScreen(kGarageList);
    fa_ = {};
    list_ = {};
    list_.at = at;
    nkKeys_ = {};
}

void Game::garageFrame() {
    if (screen_ != kGarageList) return;
    const Input in = nkKeys_;
    nkKeys_ = {};
    ++list_.count;
    if (fa_.coming()) return;
    if (fa_.state == 1) {
        if (list_.count == 80) list_.info = list_.at + 2;
        if (in.up || in.down) {
            list_.at = (list_.at + (in.down ? 1 : 4)) % 5;
            list_.count = 0;
            list_.info = list_.at + 2;
            beep(kMove);
        }
        if (in.accept || in.start) {
            beep(kChoose);
            int won = 1;
            if (list_.at < 2) won = int(std::count_if(saved_.carState, saved_.carState + SaveData::kCars, [](int8_t v) { return v >= 2; }));
            if (list_.at == 2) won = int(std::count_if(saved_.trophy, saved_.trophy + SaveData::kAwards, [](int v) { return v > 0; }));
            if (list_.at == 3) won = int(std::count_if(saved_.medal, saved_.medal + SaveData::kAwards, [](int v) { return v > 0; }));
            if (!won) {
                se(kRefused);
                list_.info = 7;
                list_.count = 0;
            } else fa_.state = 2;
        } else if (in.back) {
            beep(kBack);
            fa_.state = 3;
        }
        return;
    }
    if (!fa_.gone()) return;
    if (fa_.state == 3 || list_.at == 4) toFactory(kGarage);
    else if (list_.at == 0) {
        toCarClass();
        ccGarage_ = true;
        ccClasses_ = 3;
    } else toGarageView(list_.at == 1 ? Menus::kShowEngine : list_.at == 2 ? Menus::kShowTrophy : Menus::kShowMedal);
}

// What a row shows is read behind NOW LOADING: the cars in the team's colours, the engines, or
// what was won.
void Game::toGarageView(Menus::Show show, int cls) {
    show_ = show;
    showing_.clear();
    showAt_ = showWas_ = showCount_ = 0;
    showX_ = showZoom_ = showTilt_ = 0;
    // F_27ac28: the cars the team has everywhere, of the class or all.
    if (show == Menus::kShowCar) {
        for (int i = cls == 2 ? 18 : cls; i < (cls == 2 ? kCarCount : 18); i += cls == 2 ? 1 : 3)
            if (saved_.has(i)) showing_.push_back(i);
    } else if (show == Menus::kShowEngine) {
        for (int i = 0; i < kCarCount; ++i)
            if (saved_.has(i)) showing_.push_back(i);
    } else {
        const auto& won = show == Menus::kShowTrophy ? saved_.trophy : saved_.medal;
        for (int i = 0; i < SaveData::kAwards; ++i)
            if (won[i] > 0) showing_.push_back(i);
    }
    loader_.finish();
    r_.clearCars(1);
    r_.clearEngines();
    showroomCars_.clear();
    carItems_.clear();
    readStage();
    const int n = int(showing_.size());
    if (show == Menus::kShowCar) {
        showroomCars_.assign(size_t(n), {});
        for (int i : showing_) carItems_.push_back({{i, 0}, 1});
        for (int i = 0; i < n; ++i) readShowroomCar(i);
    } else if (show == Menus::kShowEngine) {
        // Cars that share a model share what was read.
        const uint8_t *entries = disc_.table(0x303848), *engines = disc_.table(0x303b88);
        showSlot_.assign(size_t(n), 0);
        for (int i = 0; entries && engines && i < n; ++i) {
            const int e = engines[size_t(u16(entries + size_t(showing_[size_t(i)]) * 12 + 2)) * 46];
            showSlot_[size_t(i)] = e;
            if (std::find(showSlot_.begin(), showSlot_.begin() + i, e) == showSlot_.begin() + i) readModel(e, false, e);
        }
    } else {
        showSlot_.clear();
        for (int i = 0; i < n; ++i) {
            showSlot_.push_back(i);
            readModel(awardFile(show == Menus::kShowTrophy, showing_[size_t(i)]), true, i);
        }
    }
    toLoading([this] {
        toScreen(kGarageView);
        fa_ = {};
        nkKeys_ = {};
    });
    loadPlain_ = true;
}

// The showroom's pictures (its light on the floor, what things in it mirror), once.
void Game::readStage() {
    if (showroomLoaded_) return;
    loader_.add({[this] { return showroom_.load(disc_); }, [this] {
                     r_.setShowroom(showroom_);
                     showroomLoaded_ = true;
                     return true;
                 }});
}

// An engine, or (`award`) a trophy's or medal's file, for one of the renderer's engines.
void Game::readModel(int file, bool award, int slot) {
    auto part = std::make_shared<Car::Part>();
    auto tex = std::make_shared<Page>();
    auto ok = std::make_shared<bool>(false);
    loader_.add({[=] { *ok = award ? Car::loadAward(disc_, file, *part, *tex) : Car::loadEngine(disc_, file, *part, *tex); return true; },
                 [=] { if (*ok) r_.setEngine(*part, *tex, slot); return true; }});
}

// The model of a trophy (by Grand Prix, then the 99 Trial's and PAC-MAN's) or a medal.
int Game::awardFile(bool trophy, int id) {
    static const int kTrophies[SaveData::kAwards] = {668, 660, 662, 664, 666, 670, 656, 658};
    return trophy ? kTrophies[std::clamp(id, 0, SaveData::kAwards - 1)] : 640 + 2 * std::clamp(id, 0, SaveData::kAwards - 1);
}

void Game::leaveView() {
    showroomCars_.clear();
    carItems_.clear();
    r_.clearCars(1);
    r_.clearEngines();
}

void Game::garageViewFrame() {
    if (screen_ != kGarageView) return;
    const Input in = nkKeys_;
    nkKeys_ = {};
    ++showCount_;
    // F_27c1e0's: how near and how far, how high and how low, for each thing shown.
    static const float kLimits[4][4] = {{4.4f, -23.6f, 0.06f, -0.9f}, {10.4f, -13.6f, 0.06f, -1.f}, {30.4f, -13.6f, 0.06f, -1.f}, {20.4f, -13.6f, 0.1f, -0.6f}};
    const float* l = kLimits[show_];
    if (in.nearer) showZoom_ = std::min(showZoom_ + 0.4f, l[0]);
    if (in.farther) showZoom_ = std::max(showZoom_ - 0.4f, l[1]);
    if (in.lower) showTilt_ = std::min(showTilt_ + 0.01f, l[2]);
    if (in.raise) showTilt_ = std::max(showTilt_ - 0.01f, l[3]);
    showX_ += (float(showAt_) * (show_ == Menus::kShowCar ? 150.f : 240.f) - showX_) * 0.125f;
    // L27b774: the tune after a demo, 120 frames on.
    if (garageTune_ < 0) tuneAfterDemo();
    if (garageDemo_) { garageDemoFrame(); return; }
    if (fa_.coming()) return;
    if (fa_.state == 1) {
        // START for the presentation of what is shown (states 16 and 17 to 24 and 20).
        if (in.start && (show_ == Menus::kShowCar || show_ == Menus::kShowEngine) && !showing_.empty()) {
            toGarageDemo();
            return;
        }
        const int to = showAt_ + (in.right ? 1 : 0) - (in.left ? 1 : 0);
        if (to != showAt_ && to >= 0 && to < int(showing_.size())) {
            showWas_ = showAt_;
            showAt_ = to;
            beep(kTick);
        }
        if (in.back) { beep(kBack); fa_.state = 3; }
        return;
    }
    if (!fa_.gone()) return;
    leaveView();
    toGarage();
}

// ---- What GARAGE, CAR DESIGN and the awards show, 2000 before the showroom's start ----

// RotX(tilt) as the original's menus turn their eye, in its space (y down).
static Vec3 tilted(float tilt, Vec3 v) {
    const float c = std::cos(tilt), s = std::sin(tilt);
    return {v.x, v.y * c - v.z * s, v.y * s + v.z * c};
}

Camera Game::stageCamera() const {
    float tilt = 0;
    Vec3 v;
    if (screen_ == kPaintShop) {
        tilt = -0.29f;
        v = tilted(tilt, {0, 0, -100}) + Vec3{-9.9f - ease(ds_.open, 18, 12), -10 + 7.6f, 0};
    } else if (screen_ == kAward) {
        // F_26af40 and the others': nearer as it comes.
        v = {0, -18, awBack_ + ease(120 - awCount_, 240, float(awFrom_))};
    } else {
        tilt = showTilt_;
        v = tilted(tilt, {0, show_ == Menus::kShowCar ? -8.f : -18.f, -77.6f + showZoom_}) + Vec3{showX_, 0, 0};
    }
    const Vec3 eye = (v + Vec3{0, 0, -2000}) * (1 / 16.f);
    return viewFrom(eye, eye + tilted(tilt, {0, 0, 1}) * 10.f, tilted(tilt, {0, -1, 0}), 512);
}

void Game::drawStage(const Camera& view) {
    auto light = [](const Vec3 (&dir)[3], const Vec3 (&col)[3], float a) {
        CarLight l;
        for (int k = 0; k < 3; ++k) { l.to[k] = toView(norm(dir[k]) * -1); l.colour[k] = col[k]; }
        l.ambient = {a, a, a};
        return l;
    };
    auto showLight = [&](float d, float a) { return light({{0.1f, 1.f, 0.1f}, {1.f, 0.3f, -1.f}, {-0.2f, 0.4f, -0.1f}}, {{d, d, d}, {0.15f, 0.15f, 0.1f}, {0.1f, 0.1f, 0.1f}}, a); };
    const CarLight awards = light({{35, 25, 60}, {-70, 12, 0}, {35, 0, -60}}, {{0.5f, 0.5f, 0.5f}, {0.3f, 0.3f, 0.3f}, {0.2f, 0.2f, 0.2f}}, 0.2f);  // F_2668a0
    auto car = [&](int slot, float x, float y, float midZ, float yaw, bool image) {
        const float c = std::cos(yaw), s = std::sin(yaw);
        CarPose p;
        p.world = basis({c, 0, -s}, {0, 1, 0}, {s, 0, c}, {x + midZ * s, y, 125 + midZ * c});
        p.light = showLight(0.9f, 0.4f);
        p.reflection = {0, 0, 0, 1, 2, false};
        p.envMap = 1;
        r_.drawCar(p, slot);
        if (!image) return;
        p.mirrored = true;
        p.light = showLight(0.3f, 0.1f);
        r_.drawCar(p, slot);
    };
    auto model = [&](int slot, float x, float y, float size, float yaw, bool award) {
        const float c = std::cos(yaw), s = std::sin(yaw);
        const Mat4 rot = basis({c, 0, -s}, {0, 1, 0}, {s, 0, c}, {});
        const Mat4 world = basis(Vec3{c, 0, -s} * size, {0, size, 0}, Vec3{s, 0, c} * size, toView(Vec3{x, y, -2000} * (1 / 16.f)));
        r_.drawEngine(world, rot, award ? awards : showLight(0.9f, 0.15f), 1.f, slot, award ? 2 : 1);
    };
    constexpr float kDegree = 0.0174532924f;
    r_.begin(view, frame_, true);
    if (screen_ == kPaintShop) {
        r_.drawSpotlight(toView({0, 0, -125}), 4 * 11 / 16.f);
        if (paintCars_[saved_.design.pattern]) car(kShowroomSlot, 0, 0.325f, paintCars_[saved_.design.pattern]->midZ, float(ds_.count2) * kDegree * 0.5f, false);
    } else if (screen_ == kAward) {
        if (awModel_) model(0, 0, awY_, awScale_, float(awCount_ + awTurn_) * kDegree / 1.7f, true);
    } else {
        const float yaw = float(showCount_) * kDegree * 0.5f, step = show_ == Menus::kShowCar ? 150.f : 240.f;
        for (int k = 0; k < 2; ++k) {
            const int i = k ? showWas_ : showAt_;
            if (k && i == showAt_) break;
            const float x = float(i) * step;
            if (show_ == Menus::kShowCar) {
                if (i >= int(showroomCars_.size()) || showroomCars_[size_t(i)].look.model < 0) continue;
                r_.drawSpotlight(toView({x / 16, 0, -125}), 4 * 11 / 16.f);
                car(kShowroomSlot + i, x / 16, showroomCars_[size_t(i)].wheelY, showroomCars_[size_t(i)].midZ, yaw, true);
            } else if (size_t(i) < showSlot_.size()) {
                if (show_ == Menus::kShowEngine) model(showSlot_[size_t(i)], x, -18, 0.32f, yaw, false);
                else if (show_ == Menus::kShowTrophy) model(showSlot_[size_t(i)], x, 3, 0.8f, yaw, true);
                else model(showSlot_[size_t(i)], x, -36, 0.74f, yaw, true);
            }
        }
    }
    r_.endEffects();
    r_.beginHud();
    hud();
    r_.endHud();
}

// ---- RECORD (F_28ac98) ----

void Game::toRecord() {
    toScreen(kRecordView);
    fa_ = {};
    rec_ = {};
    // F_286c50 counts what is owned (0x1e2ba08 at 2 or more): every one an engine, and a car
    // unless it is the third of its three (another's second engine).
    for (int i = 0; i < kCarCount; ++i)
        if (saved_.has(i)) {
            ++rec_.engines;
            rec_.cars += i % 3 != 2;
        }
    const int sheets[Menus::kRecordPages] = {1, std::min(int(saved_.raced), SaveData::kHistory), 1, SaveData::kDuels, kCourseCount, kCourseCount, kCourseCount, 1, 1, 1};
    for (int k = 0; k < Menus::kRecordPages; ++k)
        if (sheets[k] > 0) rec_.pages.push_back({k, sheets[k]});
    nkKeys_ = {};
}

void Game::recordFrame() {
    if (screen_ != kRecordView) return;
    const Input in = nkKeys_;
    nkKeys_ = {};
    if (fa_.coming()) {
        rec_.count = rec_.sheetCount = 18;
        return;
    }
    const Menus::Record::Page page = rec_.pages[size_t(rec_.at)];
    const int n = int(rec_.pages.size());
    if (fa_.state == 1) {
        if (rec_.count >= 18 && (in.up || in.down)) {
            rec_.was = rec_.at;
            rec_.at = (rec_.at + (in.down ? 1 : n - 1)) % n;
            rec_.sheet = rec_.count = 0;
            beep(kMove);
        } else if (rec_.sheetCount >= 18 && (in.left || in.right) && page.sheets > 1) {
            rec_.sheet = (rec_.sheet + (in.right ? 1 : page.sheets - 1)) % page.sheets;
            rec_.sheetCount = 0;
            beep(kMove);
        } else if (in.accept && !in.start && page.page >= 4 && page.page <= 6) {
            beep(kPage);
            rec_.lapCount = 0;
            rec_.laps = !rec_.laps;
        }
        if (rec_.count >= 18 && in.back) { beep(kBack); fa_.state = 3; }
        else if (rec_.count >= 18 && page.page == 9 && (in.accept || in.start)) { beep(kChoose); fa_.state = 3; }
    }
    if (fa_.state == 3 && fa_.gone()) { toFactory(kRecord); return; }
    ++rec_.count;
    ++rec_.sheetCount;
    ++rec_.lapCount;
}

// ---- DESIGN (F_28ed28) ----

void Game::toDesign(int at) {
    toScreen(kDesignList);
    fa_ = {};
    list_ = {};
    list_.which = 1;
    list_.at = at;
    list_.number = saved_.design.numberOpen;
    nkKeys_ = {};
}

void Game::designFrame() {
    if (screen_ != kDesignList) return;
    const Input in = nkKeys_;
    nkKeys_ = {};
    ++list_.count;
    if (fa_.coming()) return;
    if (fa_.state == 1) {
        if (list_.count > 80) list_.info = list_.at + 14;
        if (in.up || in.down) {
            // CAR NUMBER is passed over until one may be chosen.
            do list_.at = (list_.at + (in.down ? 1 : 3)) % 4;
            while (list_.at == 2 && !list_.number);
            list_.count = 0;
            list_.info = list_.at + 14;
            beep(kMove);
        }
        if (in.accept || in.start) { beep(kChoose); fa_.state = 2; }
        else if (in.back) { beep(kBack); fa_.state = 3; }
        return;
    }
    if (!fa_.gone()) return;
    if (fa_.state == 3 || list_.at == 3) toFactory(kDesign);
    else if (list_.at == 0) toNames();
    else if (list_.at == 1) toPaintShop();
    else toNumber();
}

void Game::toNames() {
    toEntry(0);
    en_.design = true;
    en_.info = 8;
}

// F_28d950 with what it reads: the car last driven, or (its own colours) the first.
void Game::toPaintShop() {
    ds_ = {};
    ds_.patterns = std::clamp(int(saved_.patterns) + 1, 1, 3);
    paintShopCars();
    designWas_ = saved_.design;
    dsPaintWas_ = saved_.paint;
    const int body = lookOf(carId_).model;
    const auto at = std::find(ds_.cars.begin(), ds_.cars.end(), body);
    paintCar_ = at == ds_.cars.end() ? 0 : int(at - ds_.cars.begin());
    readPaintCar([this] {
        toScreen(kPaintShop);
        fa_ = {};
        nkKeys_ = {};
    });
}

// The standard bodies (0x303990's even names) of the cars the team has everywhere (F_28d950);
// with none, the list's first place, zero, is the first body.
void Game::paintShopCars() {
    for (int k = 0; k < 6; ++k)
        if (saved_.has(3 * k)) ds_.cars.push_back(2 * k);
    if (ds_.cars.empty()) ds_.cars.push_back(0);
}

void Game::readPaintCar(std::function<void()> then) {
    loader_.finish();
    r_.clearCars(1);
    r_.clearEngines();
    showroomCars_.clear();
    carItems_.clear();
    readStage();
    ds_.car = ds_.cars[size_t(paintCar_)];
    const int model = ds_.car, number = saved_.design.number;
    for (int k = 0; k < 3; ++k) {
        paintCars_[k].reset();
        auto c = std::make_shared<PaintCar>();
        auto ok = std::make_shared<bool>(false);
        loader_.add({[=] { *ok = c->car.loadRepaints(disc_, model, k, k, number, c->body, c->frame); return true; },
                     [=] {
                         if (!*ok) return true;
                         c->midZ = (f32(&c->car.info[0x28]) + f32(&c->car.info[0x48])) * 0.5f;
                         paintCars_[k] = c;
                         return true;
                     }});
    }
    toLoading([this, then = std::move(then)] {
        dressed_ = -1;
        dressCar();
        then();
    });
    loadPlain_ = true;
}

// F_22bec0: the car shown put in the colours as they stand; its livery and wheels when they
// changed. The wheels lie alike on all, so each livery was read with a pair of them.
void Game::dressCar() {
    const TeamDesign& d = saved_.design;
    const std::shared_ptr<PaintCar>& c = paintCars_[d.pattern];
    if (!c) return;
    // The colour being changed flashes, 20 frames in 40 (F_28d950).
    TeamDesign shown = d;
    if (ds_.panel == Menus::Design::kColour && (ds_.step == 1 || ds_.step == 2) && ds_.flash / 20 % 2) {
        uint8_t* p = shown.colours[d.set][ds_.colour];
        const int by = p[0] >= 180 && p[1] >= 180 && p[2] >= 180 ? -50 : 50;
        for (int k = 0; k < 3; ++k) p[k] = uint8_t(std::clamp(p[k] + by, 0, 255));
    }
    const uint8_t* own = &shown.colours[d.set][0][0];
    const int as = d.pattern * 3 + d.wheel;
    std::array<uint8_t, 12> colours;
    std::copy(own, own + 12, colours.begin());
    if (as == dressed_ && colours == dressedIn_) return;
    if (as != dressed_) painted_[0] = painted_[1] = {};
    c->body.paint(own, painted_[0]);
    c->frame.paint(own, painted_[1]);
    if (as != dressed_) {
        const std::shared_ptr<PaintCar>& w = paintCars_[d.wheel];
        Page rims;
        if (w && w != c) rims = w->car.wheelTex, std::swap(rims, c->car.wheelTex);
        std::swap(c->car.bodyTex, painted_[0]);
        std::swap(c->car.frameTex, painted_[1]);
        r_.setCar(c->car, kShowroomSlot);
        std::swap(c->car.bodyTex, painted_[0]);
        std::swap(c->car.frameTex, painted_[1]);
        if (w && w != c) std::swap(rims, c->car.wheelTex);
    } else {
        r_.repaintCar(kShowroomSlot, painted_[0], painted_[1]);
    }
    dressed_ = as;
    dressedIn_ = colours;
}

void Game::paintShopFrame() {
    if (screen_ != kPaintShop) return;
    using D = Menus::Design;
    const Input in = nkKeys_;
    nkKeys_ = {};
    TeamDesign& d = saved_.design;
    const bool yes = in.accept || in.start, there = !fa_.coming() && fa_.state == 1;
    auto go = [&](D::Panel p, int at) { ds_.panel = p; ds_.at = at; ds_.count = 0; };
    auto cursor = [&](int n) {
        if (!there || !(in.up || in.down)) return false;
        ds_.at = (ds_.at + (in.down ? 1 : n - 1)) % n;
        ds_.count = 0;
        beep(kMove);
        return true;
    };
    ds_.guide = 2;
    if (fa_.state > 1) {
        if (fa_.gone()) {
            for (auto& c : paintCars_) c.reset();
            painted_[0] = painted_[1] = {};
            leaveView();
            keep();
            // The race's car is read in its new dress.
            select(courseId_, carId_, courseTime_);
            toDesign();
            return;
        }
    } else if (ds_.panel == D::kMain) {
        cursor(9);
        if (there && in.back) { beep(kBack); fa_.state = 3; }
        else if (there && yes) {
            beep(kChoose);
            designStep_ = d;
            dsPaint_ = saved_.paint;
            switch (ds_.at) {
            case 0: go(D::kPattern, d.pattern); break;
            case 1: go(D::kColour, 0); ds_.step = ds_.colour = ds_.open = 0; break;
            case 2: go(D::kUserSet, d.set); break;
            case 3: go(D::kSamples, std::clamp(int(saved_.paint), 0, 3)); break;
            case 4: go(D::kCar, paintCar_); break;
            case 5: go(D::kWheel, d.wheel); break;
            case 6: d = designWas_; saved_.paint = dsPaintWas_; go(D::kMain, 0); break;
            case 7: d = designWas_; saved_.paint = dsPaintWas_; fa_.state = 2; break;
            default: fa_.state = 2; break;
            }
        }
    } else if (ds_.panel == D::kColour) {
        colourStep(in, there);
    } else {
        // The patterns: as many as are open (F_28cac0: 0x1e2ba26 + 1).
        const int n = ds_.panel == D::kSamples ? 4 : ds_.panel == D::kCar ? int(ds_.cars.size()) : ds_.panel == D::kPattern ? ds_.patterns : 3;
        cursor(n);
        // All but the car change as the choice moves.
        if (ds_.panel == D::kPattern) d.pattern = uint8_t(ds_.at);
        else if (ds_.panel == D::kUserSet) d.set = uint8_t(ds_.at);
        else if (ds_.panel == D::kWheel) d.wheel = uint8_t(ds_.at);
        else if (ds_.panel == D::kSamples && (ds_.count == 0 || yes)) {
            if (const uint8_t* row = disc_.table(kPaints + uint32_t(12 * (ds_.at + 4 * d.pattern)))) std::copy(row, row + 12, &d.colours[d.set][0][0]);
            saved_.paint = ds_.at;
        }
        const int main = ds_.panel - 1;
        if (there && in.back) {
            beep(kBack);
            d = designStep_;
            saved_.paint = dsPaint_;
            go(D::kMain, main);
        } else if (there && yes) {
            beep(kChoose);
            if (ds_.panel == D::kCar && ds_.at != paintCar_) {
                paintCar_ = ds_.at;
                go(D::kMain, main);
                readPaintCar([this] { screen_ = kPaintShop; nkKeys_ = {}; });
                return;
            }
            go(D::kMain, main);
        }
    }
    teamPaint_ = std::clamp(int(saved_.paint), 0, 3);
    ds_.info = ds_.panel == D::kMain      ? 30 + ds_.at
             : ds_.panel == D::kPattern   ? 40 + d.pattern
             : ds_.panel == D::kUserSet   ? 67 + d.set
             : ds_.panel == D::kSamples   ? 73
             : ds_.panel == D::kCar       ? 34
             : ds_.panel == D::kWheel     ? 22
             : ds_.step == 0              ? 45 + ds_.at
             : ds_.step < 3               ? 49 + ds_.colour
             : ds_.step == 3              ? 57 + ds_.slider
                                          : 64;
    if (ds_.panel == D::kColour && ds_.step > 2) ds_.guide = 10;
    ++ds_.flash;
    dressCar();
    ++ds_.count;
    ++ds_.count2;
}

// Its COLOR (state 2): EDIT or PALLETE, which of the four, then three sliders and their light,
// or sixteen swatches.
void Game::colourStep(const Input& in, bool there) {
    TeamDesign& d = saved_.design;
    uint8_t* c = d.colours[d.set][ds_.colour];
    const bool yes = there && (in.accept || in.start), back = there && in.back;
    if (ds_.step < 3) ds_.open = std::max(ds_.open - 1, 0);
    else ds_.open = std::min(ds_.open + 1, 18);
    const int step = ds_.step;
    if (step == 0) {
        if (there && (in.up || in.down)) { ds_.at ^= 1; ds_.count = 0; beep(kMove); }
        if (back) { beep(kBack); ds_.panel = Menus::Design::kMain; ds_.at = 1; ds_.count = 0; }
        else if (yes) { beep(kChoose); ds_.step = 1 + ds_.at; ds_.flash = 0; }
    } else if (step < 3) {
        if (there && (in.up || in.down)) { ds_.colour = (ds_.colour + (in.down ? 1 : 3)) % 4; beep(kPage); ds_.flash = 0; }
        if (back) { beep(kBack); ds_.step = 0; }
        else if (yes) {
            beep(kChoose);
            designStep_ = d;
            ds_.step = step + 2;
            ds_.slider = ds_.column = ds_.row = 0;
        }
    } else if (step == 3) {
        if (there && (in.up || in.down)) { ds_.slider = (ds_.slider + (in.down ? 1 : 3)) % 4; beep(kPage); }
        const int by = !there ? 0 : in.right || (in.heldRight && ds_.flash % 2) ? 1 : in.left || (in.heldLeft && ds_.flash % 2) ? -1 : 0;
        if (by) {
            auto may = [&](int k) { return by > 0 ? c[k] < 200 : c[k] > 20; };
            if (ds_.slider < 3) { if (may(ds_.slider)) c[ds_.slider] = uint8_t(c[ds_.slider] + by); }
            else if (may(0) && may(1) && may(2)) for (int k = 0; k < 3; ++k) c[k] = uint8_t(c[k] + by);
        }
        if (yes || back) { beep(yes ? kChoose : kBack); ds_.step = 1; ds_.flash = 0; }
    } else {
        const bool moved = there && (in.up || in.down || in.left || in.right);
        if (moved) {
            ds_.column = (ds_.column + (in.right ? 1 : in.left ? 3 : 0)) % 4;
            ds_.row = (ds_.row + (in.down ? 1 : in.up ? 3 : 0)) % 4;
            beep(kPage);
        }
        if (const uint8_t* p = disc_.table(kSwatches + uint32_t(12 * (ds_.column * 4 + ds_.row))))
            for (int k = 0; k < 3; ++k) c[k] = p[4 * k];
        if (back) { beep(kBack); d = designStep_; ds_.step = 2; ds_.flash = 0; }
        else if (yes) { beep(kChoose); ds_.step = 2; ds_.flash = 0; }
    }
}

// SELECT NUMBER (F_2c1c98): OK, the tens and the units; a figure rolls to the next in 10 frames.
void Game::toNumber() {
    toScreen(kNumberEntry);
    fa_ = {};
    num_ = {};
    num_.value = saved_.design.number;
    nkKeys_ = {};
}

void Game::numberFrame() {
    if (screen_ != kNumberEntry) return;
    const Input in = nkKeys_;
    nkKeys_ = {};
    for (int k = 0; k < 2; ++k) {
        num_.roll[k] -= num_.roll[k] > 0 ? 1 : num_.roll[k] < 0 ? -1 : 0;
        num_.lit[k] = std::clamp(num_.lit[k] + (num_.column == k + 1 ? 1 : -1), 0, 20);
    }
    ++num_.count;
    if (fa_.coming()) return;
    if (fa_.state > 1) {
        if (!fa_.gone()) return;
        keep();
        select(courseId_, carId_, courseTime_);
        toDesign();
        return;
    }
    if (in.left || in.right) {
        num_.column = (num_.column + (in.right ? 1 : 2)) % 3;
        num_.count = 0;
        beep(kMove);
    } else if (num_.column && (in.up || in.down)) {
        const int k = num_.column - 1, unit = k ? 1 : 10, figure = num_.value / unit % 10;
        num_.value += ((figure + (in.up ? 1 : 9)) % 10 - figure) * unit;
        num_.roll[k] = in.up ? 10 : -10;
        beep(kType);
    } else if (in.accept || in.start) {
        if (num_.column) { num_.column = num_.count = 0; beep(kMove); }
        else { saved_.design.number = uint8_t(num_.value); beep(kChoose); fa_.state = 2; }
    } else if (in.back) {
        beep(kBack);
        fa_.state = 3;
    }
}

// ---- What a race leaves in the team's books, and what is won ----

// F_28b1e8, the race's times filled in.
void Game::pushPast(int kind, int sub, int result, int ms, int best) {
    SaveData::Past p;
    p.kind = uint8_t(kind);
    p.sub = uint8_t(sub);
    const uint8_t* entry = disc_.table(0x303848 + uint32_t(12 * carId_));
    p.car = entry ? uint8_t(u16(entry)) : 0;
    p.course = uint8_t(courseId_ + (mode_ == kGrandPrix && gp_ == 3 ? kCourseCount : 0));
    p.result = uint8_t(result);
    p.ms = ms;
    p.best = best;
    saved_.addPast(p);
}

// At the end of a race driven (never of its replay): the history, the records, the events and
// what is won. `finished`: false when the time ran out.
void Game::keepResult(bool finished) {
    if (radio_ || replay_) return;
    keepTimes(finished);
    aw_ = {};
    awTrophy_ = false;
    awFile_ = -1;
    const int total = int(std::lround(total_ * 60)) * 1000 / 60, best = lapLog_.empty() ? 0 : *std::min_element(lapLog_.begin(), lapLog_.end());
    if (mode_ == kGrandPrix) {  // F_26bf20
        const int rank = std::max(0, finishPlace_ - 1);
        if (gpAt_ < 4) gpRanks_[gpAt_] = finished ? rank : 14;
        pushPast(0, 5 * difficulty_ + gp_, finished ? rank : 14, total, gpAt_);
        if (gpResult_ == kGpWon) {
            const int rounds = std::min(gpRaces(gp_), 4);
            const bool noRetry = chances_ == 3;
            bool first = true;
            int points = 0;
            for (int k = 0; k < rounds; ++k) {
                first &= gpRanks_[k] == 0;
                points += std::max(0, 4 - gpRanks_[k]);
            }
            const bool perfect = noRetry && (gp_ == 4 ? gpRanks_[0] == 0 : first);
            if (saved_.gpWins[gp_] < 99) ++saved_.gpWins[gp_];
            if (perfect) saved_.gpPerfect[gp_] = 1;
            saved_.trophy[gp_] = 1;
            if (gp_ == 5) saved_.addEvent(8, 0, 0, 0);
            else saved_.addEvent(7, gp_ != 0, 5 * difficulty_ + gp_, 0);
            // The car it was won with, if not yet had everywhere, is the team's (shown after
            // the report); the BASIS GP's also brings its EXTRA car to the Grand Prix and the
            // second pattern, the second engines' GP the third (events 50, 51).
            const int c = saved_.newCar;
            if (saved_.newCarFlag == 0 && c >= 0 && c < SaveData::kCars && saved_.carState[c] < 2) {
                saved_.newCarFlag = 1;
                saved_.carState[c] = 2;
                if (gp_ == 0) {
                    if (!saved_.patterns) saved_.patterns = 1;
                    if (c + 1 < SaveData::kCars && saved_.carState[c + 1] == 0) saved_.carState[c + 1] = 1;
                }
                if (gp_ == 4) { saved_.patterns = 2; saved_.addEvent(51, 0, 0, 0); }
                else saved_.addEvent(50, 0, 0, 0);
            }
            // F_26bf20: only the GP next in turn (0x1e2b9be) opens what follows it (events 28 to
            // 40), lowers the car's number and counts.
            if (gp_ == saved_.gpProgress) {
                const int d5 = 5 * difficulty_;
                if (gp_ == 0) {
                    saved_.addEvent(28, d5 + 1, 0, 0);
                    saved_.addEvent(29, 0, 0, 0);
                    saved_.addEvent(54, 0, 0, 0);
                } else if (gp_ < 4) {
                    saved_.addEvent(2 * gp_ + 29, d5 + gp_ + 1, 0, 0);
                    saved_.addEvent(2 * gp_ + 30, 0, 0, 0);
                } else if (gp_ == 4) {
                    for (int e = 37; e <= 39; ++e) saved_.addEvent(e, 0, 0, 0);
                    if (difficulty_ == 2) saved_.addEvent(40, 0, 0, 0);
                }
                if (gp_ == 2) saved_.lowerNumber(noRetry ? 20 : 15);
                else if (gp_ == 4) { if (gpRanks_[0] == 0) saved_.lowerNumber(10); }
                else if (gp_ == 5) {
                    if (gpRanks_[0] == 0) saved_.lowerNumber(20);
                    saved_.addEvent(8, 0, 0, 0);  // again
                } else {
                    if (points) saved_.lowerNumber(points);
                    if (perfect) saved_.lowerNumber(5);
                }
                saved_.winGp(gp_);
            }
            awTrophy_ = true;
            awFile_ = awardFile(true, gp_);
        }
    } else if (mode_ == kDuel) {  // F_26d6c0
        const int k = std::clamp(duel_, 0, SaveData::kDuels - 1);
        const bool won = finished && finishPlace_ == 1, last = k == SaveData::kDuels - 1;
        pushPast(1, k, won ? 0 : finished ? 1 : 2, total, best);
        if (finished) {
            if (best < saved_.duelLap[k]) saved_.duelLap[k] = best;
            if (total < saved_.duelTotal[k]) saved_.duelTotal[k] = total;
        }
        saved_.addEvent(last ? (won ? 26 : 27) : won ? 11 : 12, last ? 0 : k, 0, 0);
        if (won) {
            if (saved_.duelWins[k] < 99) ++saved_.duelWins[k];
            if (!saved_.medal[3 + k]) {
                saved_.medal[3 + k] = 1;
                saved_.lowerNumber(5);
                if (last) saved_.lowerNumber(15);
                // The first win of the first four gives the rival's car, 18 on (event 50).
                if (!last) {
                    saved_.newCarFlag = 1;
                    saved_.newCar = 18 + k;
                    saved_.carState[18 + k] = 2;
                    saved_.addEvent(50, 0, 0, 0);
                }
            }
            awFile_ = awardFile(false, 3 + k);
        }
    } else if (mode_ == kTimeAttack) {  // F_26f480
        const int cls = recordClass(), k = courseId_;
        if (!finished) {
            pushPast(2, cls, 5, total, 0);
        } else {
            SaveData::Rank (&ranks)[SaveData::kTop] = saved_.totalRank[cls][k];
            const bool first = total < ranks[0].ms;
            int place = 0;
            while (place < SaveData::kTop && total >= ranks[place].ms) ++place;
            rs_.totalPlace = place < SaveData::kTop ? place : -1;
            pushPast(2, cls, place, total, best);
            if (first && rivalsCourse(cls, k) && !saved_.taFirst[cls][k]) {
                saved_.addEvent(15, cls, k, int(std::find(kRival[cls], kRival[cls] + 4, k) - kRival[cls]));
                saved_.lowerNumber(2);
            }
            if (first) saved_.taFirst[cls][k] = 1;
            if (placeRank(ranks, total) < SaveData::kTop) saved_.addEvent(14, cls, k, place + 1);
            const int lap = placeRank(saved_.lapRank[cls][k], best);
            rs_.lapPlace = lap < SaveData::kTop ? lap : -1;
            if (lap < SaveData::kTop) saved_.addEvent(13, cls, k, lap + 1);
        }
        saved_.addEvent(16, 0, 0, 0);
    } else if (mode_ == kTrial) {  // F_271828
        SaveData::TrialRank (&r)[SaveData::kTop] = saved_.trialRank;
        const int laps = int(lapLog_.size());
        int driven = 0, place = 0;
        for (int ms : lapLog_) driven += ms;
        while (place < SaveData::kTop && !(r[place].laps < laps || (r[place].laps == laps && driven < r[place].ms))) ++place;
        rs_.totalPlace = place < SaveData::kTop ? place : -1;
        saved_.addEvent(laps >= 99 ? 23 : 22, laps >= 99 ? 0 : laps, 0, 0);
        pushPast(4, 0, place, best, laps);
        if (place < SaveData::kTop) {
            for (int i = SaveData::kTop - 1; i > place; --i) r[i] = r[i - 1];
            r[place].laps = laps;
            r[place].ms = driven;
            r[place].metres = int(int64_t(laps) * road_.lengthCm / 100);
            std::snprintf(r[place].name, sizeof r[place].name, "%.8s", driverName().c_str());
        }
        if (laps >= 99) {
            saved_.trophy[6] = 1;
            saved_.lowerNumber(20);
            awTrophy_ = true;
            awFile_ = awardFile(true, 6);
        }
    } else if (mode_ == kPacMan) {  // F_272c78
        const bool won = finished && finishPlace_ == 1;
        if (finished) {
            if (best < saved_.pacLap) saved_.pacLap = best;
            if (total < saved_.pacTotal) saved_.pacTotal = total;
        }
        pushPast(5, 0, won ? 0 : 1, total, best);
        saved_.addEvent(won ? 24 : 25, 0, 0, 0);
        if (won) {
            if (saved_.pacWins < 99) ++saved_.pacWins;
            for (int c = 23; c <= 26; ++c) saved_.carState[c] = 2;  // the ghosts' cars (event 49)
            saved_.addEvent(49, 0, 0, 0);
            saved_.trophy[7] = 1;
            awTrophy_ = true;
            awFile_ = awardFile(true, 7);
        }
    } else if (mode_ == kFreeRun) {  // F_2705a8, on leaving it
        const int metres = int(std::max(0.f, v_.metres));
        pushPast(3, freeClass_, 0, 0, metres);
        saved_.addEvent(21, courseId_, metres / 1000, 0);
    }
}

// For looking at them: a race of `mode` (the port's) just ended in `place`, three laps driven.
void Game::startAward(int mode, int which, int place, int round) {
    mode_ = Mode(mode);
    gp_ = gpAt_ = 0;
    if (mode_ == kGrandPrix) {
        gp_ = which;
        gpAt_ = round >= 0 ? std::min(round, gpRaces(gp_) - 1) : gpRaces(gp_) - 1;
        gpResult_ = place >= 1 && place <= gpRace_[gp_][gpAt_].qualify ? gpAt_ + 1 < gpRaces(gp_) ? kGpNext : kGpWon : kGpOut;
        chances_ = 3;
    } else duel_ = which;
    std::fill(gpRanks_, gpRanks_ + 4, 0);
    finishPlace_ = place;
    lapLog_.assign(mode_ == kTrial ? size_t(which) : place > 0 ? 3 : 1, 60000);
    for (size_t k = 0; k < lapLog_.size(); ++k) lapLog_[k] += int(k * 1234 % 5000);
    total_ = 0;
    for (int ms : lapLog_) total_ += float(ms) / 1000;
    Page logo;
    if (loadIntroLogo(disc_, introLogoIndex(), logo)) menus_.setIntroLogo(logo);
    keepResult(place > 0);
    toResult();
}

// After the race: what was won, if anything, behind a load; then whether to save; then `next`.
void Game::toAward(Screen next) {
    awNext_ = next;
    echo(kRaceEcho);  // F_299800's start: the fanfare's echo
    awSubtitle_ = menus_.raceSubtitle(originalMode(), gp_, duel_, taClass_);
    menus_.loadRaceMessages(disc_, originalMode());
    if (awFile_ < 0) { toAwardAsk(); return; }
    loader_.finish();
    rivalsUnloaded_ = !entries_.empty();
    r_.clearCars(1);
    r_.clearEngines();
    readStage();
    readModel(awFile_, true, 0);
    if (!awardBank_) {
        auto b = std::make_shared<Bank>();
        loader_.add({[=] { if (!b->load(disc_, kAwardBank)) b->waves.clear(); return true; }, [=] { awardBank_ = b; return true; }});
    }
    awFile_ = -1;
    audio_.music.play(-1, 0);
    toLoading([this] {
        toScreen(kAward);
        fa_ = {};
        aw_ = {};
        aw_.items = {disc_.text(mode_ == kTrial ? 0x332930 : 0x3328b0)};  // NEXT, OK
        if (mode_ == kDuel && !record_.empty()) aw_.items.push_back(disc_.text(0x3328b8));  // REPLAY (F_26d1b0)
        aw_.info = mode_ == kGrandPrix ? 58 : mode_ == kDuel ? 23 : mode_ == kTrial ? 13 : 10;
        awModel_ = true;
        awCount_ = 0;
        awFrom_ = mode_ == kDuel ? 130 : 150;
        awBack_ = mode_ == kGrandPrix ? -97.6f : -77.6f;
        awTurn_ = mode_ == kGrandPrix ? -180 : mode_ == kPacMan ? 1 : 91;
        awY_ = mode_ == kDuel ? -36.f : 0.f;
        awScale_ = mode_ == kGrandPrix ? 0.83f : mode_ == kTrial ? 0.74f : 0.72f;
        nkKeys_ = {};
        if (awardBank_ && !awardBank_->waves.empty()) awardVoice_ = audio_.voices.play(awardBank_, 0, Mixer::kPlain, 65535, 64, true);  // sound 705
        audio_.music.setFade(1);
        audio_.music.play(kAwardTune, kAwardLevel);
    });
    loadPlain_ = true;
}

// SAVE GAME DATA? (F_26ad30): to the files, or on.
void Game::toAwardAsk() {
    toScreen(kAward);
    fa_ = {};
    aw_ = {};
    aw_.ask = true;
    aw_.info = mode_ == kGrandPrix ? 59 : mode_ == kDuel ? 26 : mode_ == kTimeAttack ? 34 : mode_ == kTrial ? 24 : mode_ == kPacMan ? 18 : 37;
    awModel_ = false;
    awCount_ = 0;
    nkKeys_ = {};
}

void Game::awardFrame() {
    if (screen_ != kAward) return;
    const Input in = nkKeys_;
    nkKeys_ = {};
    ++awCount_;
    ++aw_.count;
    if (aw_.ask) {
        // F_298b38(2, 120): the award's tune sinks.
        if (awCount_ <= 120) audio_.music.setFade(1 - float(awCount_) / 120);
        if (fa_.coming()) return;
        if (fa_.state == 1) {
            if (in.up || in.down) { aw_.yes = !aw_.yes; beep(kMove); }
            if (in.accept || in.start) { beep(kChoose); fa_.state = 2; }
            return;
        }
        if (!fa_.gone()) return;
        audio_.music.play(-1, 0);
        audio_.music.setFade(1);
        if (aw_.yes && !savePath_.empty()) toSaveFiles(false, kAward, awNext_);
        else leaveTo(awNext_);
        return;
    }
    // The black lifts over 90 frames (F_26af40); the words come 210 after, a duel's 300.
    fa_.fade = std::max(0, (90 - awCount_) * 127 / 90);
    aw_.words = int(inAndOut(awCount_ - (mode_ == kDuel ? 300 : 210), 60, 300, 360, 127));
    if (fa_.state < 2 && aw_.items.size() > 1 && (in.up || in.down)) { aw_.at ^= 1; aw_.count = 0; beep(kMove); }
    if (fa_.state < 2 && (in.accept || in.start)) { beep(kChoose); fa_.state = 2; }
    if (fa_.state < 2 && mode_ == kGrandPrix && awCount_ >= 461) fa_.state = 2;
    if (fa_.state < 2 || !fa_.gone()) return;
    audio_.voices.release(awardVoice_);
    r_.clearEngines();
    // F_26bf20's state 16: with the ending to come (0x1e2f090), no question (state 17).
    if (awNext_ == kEnding) {
        leaveTo(kEnding);
        return;
    }
    if (aw_.at == 1) { resultReplay(); return; }
    if (mode_ == kTrial && !record_.empty()) {  // F_271828: the ranking after it
        audio_.music.play(-1, 0);
        toScreen(kResult);
        resultState(rs_.totalPlace >= 0 ? kRsName : kRsRanks);
        return;
    }
    toAwardAsk();
}

}  // namespace rrv
