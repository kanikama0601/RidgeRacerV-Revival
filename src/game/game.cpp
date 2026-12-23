#include "game/game.h"

#include <algorithm>
#include <cstdio>
#include <cstdlib>
#include <cstring>
#include <numeric>

#include "data/bytes.h"
#include "game/ease.h"

namespace rrv {
namespace {
// Geometry file and line bundle of each course, matched by section count.
struct CourseInfo { const char* name; int geometry, line; };
const CourseInfo kCourses[] = {
    {"COURSE 1", 41, 253}, {"COURSE 2", 44, 254}, {"COURSE 3", 47, 255}, {"COURSE 4", 50, 256},
    {"COURSE 5", 55, 257}, {"COURSE 6", 57, 258}, {"OVAL", 60, 259},
};
constexpr int kCourseCount = int(sizeof kCourses / sizeof kCourses[0]);
// Six machines in three grades, four special cars, then PAC-MAN and the four ghosts
// (AKABEI, AOSUKE, PINKY, GUZUTA), as the executable's list of cars has them.
constexpr int kCarCount = 27;
constexpr int kMenuBank = 985;
// F_24f350 loads these with the menus: the narration (sounds 550-565) and the car select's
// recording, one bank a side (650 and 700).
constexpr int kNarrationBank = 981, kShowroomBank[2] = {987, 989};
// Their recording lasts 723296 samples at 44.1 kHz: 984 frames. F_2693e0 holds the car
// select's tune until then (or F_265c50, the course intro's 460th frame, ends the recording).
constexpr int kShowroomFrames = 984;
// The Namco logo's sound. F_2b5780 loads bank 931 as the logo begins; F_2b57a8 plays its two
// recordings through F_29fb80 (sounds 98 and 99, the bank's first and second) at pitch 0x3b44,
// the 44.1 kHz they were made at, and F_296450 then sends the first to the left only and the
// second to the right only. F_2b57c8 stops them as the logo ends.
constexpr int kLogoBank = 931, kLogoPitch = 0x3b44;
// Time limits: ten minutes less a frame (0x8c9f); with a table, at most 5939 frames. 99 Trial
// has three times a lap for 99 laps a class (file 245), Grand Prix 2 nine (three laps) a class
// and course (file 244). The wait after the time runs out; the last minute.
constexpr int kTenMinutes = 0x8c9f, kMostTime = 5939, kTrialTimes = 297, kGpLineTimes = 9, kTimeUpFrames = 240, kLastMinute = 3600;
// From the cars' being ready to the start: as long as the countdown's tune wants.
constexpr float kCountdown = 239 / 60.f;

// ---- Music: entries of R5.ALL, and loudness of 65536 ----
// The groups the original sets its sounds' loudness by.
// (kMusicLevel: Game's own kMusic, an option, would be found before it in Game's code.)
constexpr float kEffects = 0xb17b / 65536.f, kMusicLevel = 0xb53b / 65536.f;
struct Tune { const char* name; int file, level; };
const Tune kMenuTune{"", 3, 0xcb66}, kCarTune{"", 4, 0xc340}, kCountTune{"", 37, 0xffff};
const Tune kIntroTune{"", 1, 0xffff}, kEndingTune{"", 22, 0xffff}, kWinReplayTune{"", 19, 0xffff};
const Tune kGpOverTune{"", 21, 0xffff};  // F_25c998: track 22
const Tune kSongs[] = {
    {"FOGBOUND", 5, 0xb055}, {"DRFTDVL", 6, 0xd8ef}, {"DAREDEVIL", 7, 0xd2ff}, {"EUPHORIA", 8, 0xffff}, {"SAMURAI ROCKET", 9, 0xcb58},
    {"RARE HERO 2000", 10, 0xb4c4}, {"PARIS", 11, 0xd03e}, {"TSUI TSUI", 12, 0xd34f}, {"BURNOUT", 13, 0xa4e4}, {"ELECTROGRIDE", 14, 0xffff},
    {"NIGHTRIDE", 15, 0xee48}, {"POWER SLIDER", 16, 0xa5a8}, {"JUNX", 17, 0xffff}, {"MOTOR PAC CITY 5", 18, 0xee48},
};
constexpr int kSongCount = int(sizeof kSongs / sizeof kSongs[0]);
// The disc's numbers of these (0x311480), by which they open; it goes both ways.
int songNumber(int song) { return song >= 10 && song <= 13 ? 23 - song : song; }
const int kCourseSong[] = {4, 5, 8, 5, 2, 0, 0};  // the original's choice for driving alone

constexpr float kRest = 1;  // seconds for a car to settle on its springs
constexpr int kPagesAFrame = 8;  // of a course's pictures sent to the GPU while loading

// The executable's words, by address: the modes and what they are, the main menu's.
constexpr uint32_t kSelectMode = 0x32b9a8, kExitName = 0x32b9c0, kExitNote = 0x32ba40;
// SELECT GAME MODE: its choices' names, and the two lines that tell of each.
constexpr uint32_t kFactoryNames = 0x32b6b0, kFactoryNotes = 0x32b6e8, kFactoryNotes2 = 0x32b870;
// SELECT RACE MODE: its title, and the second line telling of each mode (EXIT's first).
constexpr uint32_t kSelectRaceMode = 0x32bd60, kModeNotes2 = 0x32bc00;
constexpr uint32_t kMainMenuWord = 0x32c228;
// The Grand Prix: per GP, the course of each race, its time of day, and the place that
// must be reached to go on (0: no such race); the laps of every race of a GP.
constexpr uint32_t kGpCourses = 0x304168, kGpTimes = 0x3041d8, kGpQualify = 0x3042b8, kGpLaps = 0x304318;
// The rivals' table of each difficulty's first GP; a GP has one for each course after it.
constexpr int kRivalTables[3] = {62, 104, 146};
// DUEL's five: each one's course and time of day (0x304330, F_27f8e8).
constexpr uint32_t kDuelCourses = 0x304330;
constexpr int kDuels = 5;
constexpr uint32_t kDefaultName = 0x32d098;  // the team's name when none was entered
constexpr uint32_t kDefaultDriver = 0x32d0a8;  // and its driver's
// NEW ENTRY's letters, 14 to a row, eight rows (F_284bb0 copies them from here).
constexpr uint32_t kNameLetters = 0x32d020;
constexpr uint32_t kPaints = 0x3043f8;  // four colours to a row: TYPE A to D in each pattern, then the later cars'
// Messages of part 0: the steps of screen 19 (F_285548).
constexpr int kTeamNameMessage = 9, kDriverNameMessage = 10, kPaintMessage = 11, kConfirmMessage = 12;
// The card's words (F_2ac8b0, F_2acb40, F_2ad418).
constexpr uint32_t kCreateArea = 0x32e3d8, kOnThisCard = 0x32e408, kNowCreating = 0x32e428, kDoNotTurnOff = 0x32e440,
                   kMemoryCardLine = 0x32e3a8, kOverwrite = 0x32e4a0, kNowSaving = 0x32e200, kSaveFailedWord = 0x32e1f0,
                   kLoadFailed = 0x32e5a0;
constexpr uint32_t kLoadComplete = 0x32e6a8, kSaveComplete = 0x32e4b0, kDataError = 0x32e590, kSaveFailed = 0x32e1f0;
// The memory card's messages (part 13 of bundle 526, as F_2ad418 and F_2af120 take them):
// checking; no data in this file; choose a file to save; save over it?; saving;
// saved; not saved; choose a file to load; loaded; not loaded.
constexpr int kCardChecking = 44, kCardEmpty = 22, kCardPickSave = 23, kCardAskOver = 25, kCardSaving = 26,
              kCardSaved = 27, kCardSaveFailed = 28, kCardPickLoad = 34, kCardLoaded = 35, kCardLoadFailed = 36;
constexpr int kSaveGameDataMessage = 13;  // of the menus' own part: "Save game data?"

// Where the headlights flare, in 1/16 m on the car's axes (and mirrored), and how much
// nearer something must be to hide them.
struct FlareAt { float x, y, z, nearer; };
const FlareAt kFlares[] = {
    {7.936f, -3.955f, 54.197f, 2.4f}, {7.936f, -3.955f, 54.197f, 2.4f}, {10.56f, -4, 55.2f, 2.4f}, {10.72f, -3.92f, 55.2f, 2.4f},
    {9.581f, -4.544f, 50.234f, 4}, {9.581f, -4.544f, 50.234f, 4}, {9.6f, -4.08f, 49.6f, 2.4f}, {9.6f, -4, 49.6f, 2.4f},
    {8.16f, -4.08f, 55.2f, 3.2f}, {8.16f, -4.08f, 55.2f, 4}, {10.731f, -5.072f, 47.544f, 4.8f}, {10.731f, -5.072f, 48.024f, 4.8f},
    {12.926f, -3.621f, 64.082f, 1.6f}, {11.2f, -3.04f, 53.6f, 7.2f}, {8.48f, -4.237f, 40.464f, 3.2f}, {12.48f, -3.76f, 49.6f, 5.6f},
    {5.504f, -3.952f, 19.608f, 5.04f},
};

int modelOf(int car) { return car < 18 ? car / 3 * 2 + (car % 3 ? 1 : 0) : car < 23 ? car - 6 : 17; }
int specOf(int car) { return 216 + car; }

// Times are counted in frames.
}  // namespace

// Both echo units' depth (F_295378 for cores 0 and 1, left and right alike).
void Game::echo(int depth) {
    audio_.voices.setEcho(0, depth);
    audio_.voices.setEcho(1, depth);
}

void Game::se(int id, int volume) {
    for (const auto& b : {beeps_, narration_})
        if (b && id >= b->first && id < b->first + int(b->waves.size())) {
            audio_.voices.play(b, id - b->first, Mixer::kPlain, volume, 64, true);
            return;
        }
}

bool Game::voiceOf(int id, std::shared_ptr<const Bank>& bank, int& wave) const {
    for (const auto& b : {narration_, raceVoices_[0], raceVoices_[1], raceVoices_[2]})
        if (b && id >= b->first && id < b->first + int(b->waves.size())) {
            bank = b;
            wave = id - b->first;
            return true;
        }
    return false;
}

void Game::voice(int id) {
    stopVoice();
    std::shared_ptr<const Bank> b;
    int w = 0;
    // F_2a0170 and F_2a0000 have F_296450 set a bank's both sides whole; the streamed ones not.
    if (voiceOf(id, b, w)) voice_ = audio_.voices.play(b, w, Mixer::kPlain, 65535, id < 8000 ? Mixer::kBothFull : 64, true, true);
    lastSaid_ = id;
}

// F_29fcb0, each frame of a race's sound: while one of the big words (310-316, 8013, 8014) is
// said the music goes down to 0.7 of its level over 5 frames, and back over 31 once it is not
// (the original does so with its narration volume, 0x332c51, at 6 or more: 13 unless changed).
// Then the group's step.
void Game::stepRaceMusic() {
    const int id = lastSaid_;
    DjGroup& g = raceMusic_;
    if (!musicOut_ && ((id >= 310 && id < 317) || id == 8013 || id == 8014)) {
        const float want = audio_.voices.sounding(voice_) ? 0.7f : 1.f;
        if (g.level != want && g.at >= g.frames) fadeRaceMusic(want, want < 1 ? 4 : 30);
    }
    if (g.at >= g.frames) { g.level = g.to; return; }
    ++g.at;
    g.level = g.from + (g.to - g.from) * float(g.at) / float(g.frames);
}

void Game::fadeRaceMusic(float level, int frames) {
    raceMusic_.from = raceMusic_.level;
    raceMusic_.to = level;
    raceMusic_.frames = frames + 1;
    raceMusic_.at = 0;
}

namespace {
// F_2a0170: 270-316 and 8000-8014 wait their turn; the rest are said at once.
bool queued(int id) { return (id >= 270 && id < 317) || (id >= 8000 && id < 8015); }
}  // namespace

void Game::say(int id) {
    if (!queued(id)) { voice(id); return; }
    std::shared_ptr<const Bank> b;
    int w = 0;
    if (!voiceOf(id, b, w) || said_.size() >= 8) return;
    const Stream* st = id >= 8000 ? &streams_[id - 8000] : nullptr;
    // Nothing waiting and nothing said: at once, a streamed one after its gap of quiet (one
    // of type 0 regardless); else it waits.
    if (said_.empty() && !audio_.voices.sounding(voice_) && (!st || quiet_ >= st->gap || st->type == 0)) {
        voice(id);
        return;
    }
    said_.push_back({id, 0});
}

void Game::sayFrame() {
    const bool busy = audio_.voices.sounding(voice_);
    quiet_ = busy ? 0 : std::min(quiet_ + 1, 0xffff);
    if (!said_.empty() && !busy) {
        const int id = said_.front().id;
        const Stream* st = id >= 8000 ? &streams_[id - 8000] : nullptr;
        if (!st || quiet_ >= st->gap || st->type == 0) {
            said_.erase(said_.begin());
            voice(id);
        }
    }
    // Each waits as long as its own (a bank's from its list, a stream's from 0x310e10).
    for (size_t i = 0; i < said_.size();) {
        Said& k = said_[i];
        ++k.age;
        std::shared_ptr<const Bank> b;
        int w = 0;
        const bool gone = k.id >= 8000 ? streams_[k.id - 8000].type != 0 && k.age > streams_[k.id - 8000].life
                                       : voiceOf(k.id, b, w) && k.age > b->waves[size_t(w)].hold;
        if (gone) said_.erase(said_.begin() + long(i));
        else ++i;
    }
}

namespace {
// F_298ff0's banks by the race's mode (0x1dbe520 through the table at 0x32dbb0), here by
// the port's numbering of the modes.
int modeVoiceBank(int mode) {
    switch (mode) {
    case 0: return 911;  // Grand Prix
    case 1: return 915;  // duel
    case 2: return 921;  // time attack
    case 4: return 917;  // free run
    case 5: return 913;  // 99 Trial
    case 6: return 919;  // Pac-Man
    default: return -1;
    }
}
constexpr int kRaceVoiceBank = 927, kFirstStream = 1097;
constexpr uint32_t kStreams = 0x310e10;
// The stream's pitch, 0xeb3 (F_297390): 44.1 kHz, as a note at 48 kHz.
constexpr int kStreamNote = 62 << 8 | 68;
}  // namespace

void Game::readRaceVoices(RaceVoices& v, int mode, int time, bool lastRace) {
    const int bank = modeVoiceBank(mode);
    for (int k = 0; k < 2; ++k) {
        auto b = std::make_shared<Bank>();
        if (b->load(disc_, k ? kRaceVoiceBank : bank)) v.banks[k] = b;
    }
    // Each of 8000-8014 from one of its takes, as F_298ff0 picks them with rand().
    auto pick = [](int n) { return std::rand() % n; };
    int files[15];
    files[0] = 1097 + (std::rand() & 1);
    files[1] = 1099;
    files[2] = 1100;
    files[3] = 1101 + pick(3);
    files[4] = 1104 + (std::rand() & 1);
    files[5] = 1106 + pick(3);
    files[6] = 1109 + (std::rand() & 1);
    files[7] = 1111;
    files[8] = 1112;
    // 8009 and 8010 two different takes of the three, 8011 and 8012 likewise.
    for (int k = 0; k < 2; ++k) {
        const int r = pick(3), from = k ? 1116 : 1113;
        files[9 + 2 * k] = r == 0 ? from + 1 : from;
        files[10 + 2 * k] = r == 2 ? from + 1 : from + 2;
    }
    files[13] = 1119 + pick(5);
    // 8014's: a GP's last race its own, else by the time of day (0x1dbe53c, 2 its third).
    files[14] = lastRace ? 1126 : time == 2 ? 1125 : 1124;
    auto s = std::make_shared<Bank>();
    s->first = 8000;
    const uint8_t* info = disc_.table(kStreams);
    std::vector<uint8_t> f;
    for (int k = 0; k < 15; ++k) {
        f.clear();
        disc_.load(files[k], f);
        s->addStream(f.data(), f.size(), kStreamNote);  // empty if unread: nothing is said
        if (info) {
            const uint8_t* e = info + size_t(files[k] - kFirstStream) * 16;
            v.streams[k] = {int(u32(e)), int(u32(e + 4)), int(u32(e + 8))};
        }
    }
    v.banks[2] = s;
}

void Game::useRaceVoices(RaceVoices& v) {
    for (int k = 0; k < 3; ++k) raceVoices_[k] = v.banks[k];
    std::copy(v.streams, v.streams + 15, streams_);
}

// The race's own: the countdown's four (F_256f68, on its frames 40, 110, 170 and 240, each
// after the last), 240 frames into the race the mode's greeting (F_212120's state 3), going
// the wrong way (F_204170), in a Grand Prix each place won or lost, the car ahead come near,
// half way round the first lap and a place held late in the race (F_216cd0), the last lap's
// end near (F_216cd0, every mode but a free run), and a corner taken well (F_214d38). None in
// a replay.
void Game::sayRace() {
    if (replay_ || radio_) return;
    if (countdownFrame_ == 1) countSaid_ = 0;
    static const int kCountFrames[4] = {40, 110, 170, 240};
    if (countSaid_ < 4 && countdownFrame_ == kCountFrames[countSaid_]) say(300 + countSaid_++);
    ++liveFrame_;
    sayWrongWay();
    if (state_ == Race) {
        if (++raceFrame_ == 240) say(mode_ == kGrandPrix ? 8008 : 270);
        if (mode_ == kGrandPrix && !rivals_.empty()) sayPlaces();
        sayHome();
    }
    sayCorners();
    passSections();
}

// F_216cd0's Grand Prix part, each frame of the race.
void Game::sayPlaces() {
    const int at = place_ - 1, was = placeWas_ - 1;
    placeWas_ = place_;
    // Near the car ahead: within 2500 of it (0xdb4), once each until the place is lost.
    const Vehicle* ahead = nullptr;
    for (const Rival& r : rivals_)
        if (r.car.distCm > v_.distCm && (!ahead || r.car.distCm < ahead->distCm)) ahead = &r.car;
    const bool near = ahead && ahead->distCm - v_.distCm < 2500;
    if (at == 2 && !nearSaid_[1] && near) { say(8004); nearSaid_[1] = true; }
    else if (at == 1 && lap_ == laps() && !nearSaid_[0] && near) { say(8003); nearSaid_[0] = true; }
    if (nearSaid_[1] && at >= 4) nearSaid_[1] = false;
    if (nearSaid_[0] && at >= 3) nearSaid_[0] = false;
    if (was > at && at < 4) say(at & 1 ? 8009 : 8010);
    if (was >= 0 && was < at) say(at & 1 ? 8011 : 8012);
    // Frames in one place, from naught at each of the lap's three parts (0x1dbf390).
    if (sectionWas_ != section_) samePlace_ = 0;
    samePlace_ = was == at ? samePlace_ + 1 : 0;
    const int n = int(road_.points.size());
    if (n <= 0) return;
    if (halfSaid_ == 0) {
        // On the first lap, passing the point half the course from the line (the original's
        // [20] the line's): 8014, its take the GP's last race's own or by the time of day.
        if (lap_ == 1 && passed(v_, (road_.startLine + n / 2 + n) % n)) { say(8014); halfSaid_ = 1; }
    } else if (halfSaid_ == 1) {
        // From half the race on, in the lap's middle part, a place held over 600 frames: 8013.
        if (lap_ >= laps() / 2 + 1 && section_ == 1 && samePlace_ >= 601) { say(8013); halfSaid_ = 2; }
    }
}

// F_216cd0, every mode but a free run: on the last lap, in its last part, passing the point 200
// short of the line, 313. In a GP's last race the music then goes, over 421 frames.
void Game::sayHome() {
    const int n = int(road_.points.size());
    if (homeSaid_ || mode_ == kFreeRun || n <= 0) return;
    if (laps() != lapsDone() + 1 || section_ != 2) return;
    if (!passed(v_, road_.wrap(road_.startLine - 200 * road_.onward()))) return;
    say(313);
    homeSaid_ = true;
    if (lastGpRace()) {
        musicOut_ = true;
        fadeRaceMusic(0, 420);
    }
}

// F_2138b8: from point b to point a, the shorter way round n.
static int pointsFrom(int a, int b, int n) {
    const int d = a - b, h = n / 2;
    return d > h ? d - n : d < -h ? d + n : d;
}

// F_2138f8: whether the car passed point `at` this frame the course's way (forwards the numbers
// fall, backwards they rise), both its points within a quarter of the course of it.
bool Game::passed(const Vehicle& v, int at) const {
    const int n = int(road_.points.size());
    const int before = pointsFrom(v.pointBefore, at, n), now = pointsFrom(v.point, at, n), q = n / 4;
    return std::abs(before) < q && std::abs(now) < q && (road_.reverse ? before < 0 && now >= 0 : before >= 0 && now < 0);
}

// The car's lap from its distance (car 218: 1e8 over the lap, truncated).
int Game::lapsDone() const {
    if (road_.lengthCm <= 0) return 0;
    return int(std::trunc(double(v_.metres) * 100 / road_.lengthCm));
}

// F_204170, each frame for the player: the frames going the wrong way, its path and its nose
// both along the points' heading (which runs against the course, but backwards) while the time limit runs;
// 300 frames on, then every 600, 8001 and 8002 in turn. None in a free run.
void Game::sayWrongWay() {
    const int count = wrongCount_;
    wrongCount_ = 0;
    if (mode_ == kFreeRun || timeLeft_ <= 0 || road_.points.empty()) return;
    const float roadHeading = road_.points[size_t(v_.point)].heading;
    const bool nose = std::fabs(angleBetween(wrapOnce(v_.rot.y + kHalfPi), roadHeading)) < kHalfPi;  // car 1e0
    if (v_.alongRoad == nose && nose != road_.reverse && (state_ == Countdown || state_ == Race)) wrongCount_ = count + 1;
    if (state_ != Race) return;
    if (wrongCount_ % 600 == 300) {
        say(wrongSaid_ ? 8002 : 8001);
        wrongSaid_ = !wrongSaid_;
    }
}

// F_214d38, each frame for the player: a corner (file 253 + course, part 4: up to four, the
// points it begins and ends at) driven through untouched within its time for the player's car
// (part 5, 16 bytes a car, ms) is praised with 8000. Touching a car or a wall ends the timing.
void Game::sayCorners() {
    if (line_.size() < 0x18) return;
    // Backwards: each table's second half (F_215e38, F_215e60).
    const uint32_t corners = u32(line_.data() + 0x10) + (road_.reverse ? 32 : 0), times = u32(line_.data() + 0x14) + (road_.reverse ? 432 : 0);
    if (size_t(corners) + 32 > line_.size()) return;
    const uint8_t* c = line_.data() + corners;
    auto at = [&](int k, int end) { return int(int32_t(u32(c + 8 * k + 4 * end))); };
    if (corner_ == 0)
        for (int k = 0; k < 4; ++k)
            if (at(k, 0) != at(k, 1) && passed(v_, at(k, 0))) {
                corner_ = k + 1;
                cornerFrom_ = liveFrame_;
                break;
            }
    if (v_.pushed || v_.wallHit) corner_ = 0;
    if (corner_ == 0) return;
    const int k = corner_ - 1;
    if (at(k, 0) == at(k, 1) || !passed(v_, at(k, 1))) return;
    const int ms = gapMs(liveFrame_ - cornerFrom_);
    corner_ = 0;
    // The car's row: 3 a maker and its grade for the eighteen, 18 more than the maker
    // (0x1dbe5e0, 6 on) for the rest, as the original reckons it (its last rows run past the
    // table's first half into the second).
    const int row = carId_ < 18 ? carId_ : carId_ + 6;
    const size_t time = size_t(times) + size_t(row) * 16 + size_t(k) * 4;
    if (time + 4 > line_.size()) return;
    if (int(int32_t(u32(line_.data() + time))) >= ms) say(8000);
}

// F_214790's count of the lap's two inner lines passed (car 208), the count a frame before
// kept (210); naught again at each lap.
void Game::passSections() {
    sectionWas_ = section_;
    if (lap_ != sectionLap_) { section_ = 0; sectionLap_ = lap_; }
    if (courseId_ < 0 || courseId_ >= 7 || road_.points.empty()) return;
    if (section_ < 2 && lap_ - 1 == lapsDone() && passed(v_, road_.section[section_])) ++section_;
}

// F_214d38, as the car crosses the line (`line` its count of crossings): at the finish, a Grand
// Prix's verdict (314 first, 316 out, 315 or 270 through) or the other modes' 271; on the last
// lap 8007, or a Grand Prix's 311 in the lead and 312 behind; else the laps to go.
void Game::sayLap(int line) {
    if (replay_ || radio_) return;
    const int total = laps();
    if (line > total) {
        if (mode_ == kGrandPrix) {
            if (rivals_.empty()) return;
            const int at = place_ - 1, need = gpRace_[gp_][gpAt_].qualify;
            say(at == 0 ? 314 : at >= need ? 316 : at >= 3 || need == 2 ? 270 : 315);
        } else say(271);
        return;
    }
    if (line == total) { say(mode_ != kGrandPrix ? 8007 : place_ == 1 ? 311 : 312); return; }
    switch (total - line + 1) {
    case 2: say(304); break;
    case 3: say(305); break;
    case 4: say(306); break;
    case 5: say(307); break;
    case 6: say(308); break;
    case 10: say(309); break;
    case 50: say(273); break;
    case 99: say(272); break;
    default: break;
    }
}

namespace {
int milliseconds(float t) { return int(std::lround(t * 60) * 1000 / 60); }

std::string clock(float t) {
    char b[32];
    const int ms = int(t * 1000 + 0.5f);
    std::snprintf(b, sizeof b, "%d:%02d.%03d", ms / 60000, ms / 1000 % 60, ms % 1000);
    return b;
}
}  // namespace

bool Game::open(const std::string& path, const std::string& savePath) {
    if (!disc_.open(path)) { error_ = disc_.error(); return false; }
    savePath_ = savePath;
    audio_.music.open(path);
    audio_.voices.setLevel(kEffects);
    audio_.voices.setSteadyLevel(kEffects);
    auto beeps = std::make_shared<Bank>();
    if (beeps->load(disc_, kMenuBank)) beeps_ = beeps;  // without it the menus are silent
    auto narration = std::make_shared<Bank>();
    if (narration->load(disc_, kNarrationBank)) narration_ = narration;
    for (int k = 0; k < 2; ++k) {
        auto side = std::make_shared<Bank>();
        if (side->load(disc_, kShowroomBank[k])) showroomBanks_[k] = side;
    }
    gpRead_ = gpTables();
    name_ = disc_.text(kDefaultName);
    // Without its pictures the course and car are chosen straight away, as before.
    const bool hasMenus = menus_.load(disc_);
    screen_ = hasMenus ? kTop : kSetup;
    // The file written last comes back at the start: its options hold, and [Continue] goes on
    // with its team, course and car.
    long long newest = -1;
    for (int k = 0; k < kSaveSlots; ++k) {
        SaveData s;
        const SaveFile f = saveSlot(k);
        if (f.stamp() > newest && f.load(s)) {
            newest = f.stamp();
            lastSlot_ = k;
            useSave(s);
            teamReady_ = true;
        }
    }
    fillTeam();
    if (!select(0, 0)) return false;
    if (hasMenus) {
        startNamcoLogo();
    } else {
        toMenu();  // the menu tune
    }
    return true;
}

bool Game::restore() {
    return select(saved_.course, saved_.car);
}

// F_273d70. The team's four colours are 0x1e2ba30 on; the cars from 18 on have theirs in the
// executable, a row to a model, the four ghosts (one model) one each.
Game::Look Game::lookOf(int car) const {
    if (watching_) return watchLook_;
    const TeamDesign& d = saved_.design;
    Look l;
    l.model = modelOf(car);
    l.number = d.number;
    if (l.model < 12) {
        l.livery = d.pattern;
        l.rims = d.wheel;
        std::copy(&d.colours[d.set][0][0], &d.colours[d.set][0][0] + 12, l.colours.begin());
    } else if (const uint8_t* row = disc_.table(kPaints + uint32_t(12 * (car >= 23 ? car - 6 : l.model)))) {
        std::copy(row, row + 12, l.colours.begin());
    }
    return l;
}

bool Game::select(int course, int car, int time) {
    course = (course + kCourseCount) % kCourseCount;
    car = (car + kCarCount) % kCarCount;
    if (!Ambience::validTime(course, time)) time = Ambience::defaultTime(course);
    if (course != courseId_ || time != courseTime_) {
        CourseRead c;
        if (!readCourse(c, course, time, backwards())) return false;
        useCourse(c);
    } else if (road_.reverse != backwards()) {
        CourseRead c;
        if (!readWay(c, course, time, backwards())) return false;
        useWay(c);
    }
    CarRead k;
    if (!readCar(k, car, lookOf(car)) || !useCar(k)) return false;
    toMenu(false);
    return true;
}

// Reads nothing the main thread uses meanwhile but the race display's art and the course's
// sounds, which are not used in the menus.
bool Game::readCourse(CourseRead& c, int course, int time, bool reverse) {
    c.course = course;
    c.time = time;
    bool ok = disc_.load(kCourses[course].line, c.line) && c.road.load(c.line, course, reverse) && c.ambience.load(disc_, course, int(c.road.points.size()), time) &&
              c.cameras.load(disc_, course, time, reverse);
    if (ok) {
        // The course's file (some 13 MB) goes as soon as it is read: what is read after it
        // would not fit beside it in the Vita's heap.
        std::vector<uint8_t> buf;
        Boards::Source signs;
        const bool has = Boards::read(disc_, course, time, signs);
        ok = disc_.load(41 + course * 3 + time, buf) && c.data.load(buf, has ? &signs : nullptr);
    }
    if (!ok) {
        error_ = std::string("cannot load ") + kCourses[course].name;
        return false;
    }
    if (!Effects::loadSmoke(c.line, c.smoke)) { error_ = "cannot load the smoke"; return false; }
    sound_.loadCourse(disc_, course);
    // Without its pictures the plain display does.
    c.artRead = display_.readCourse(disc_, course, c.art);
    return true;
}

// The course there is, to be raced the other way: its road and its replay's cameras alone.
bool Game::readWay(CourseRead& c, int course, int time, bool reverse) {
    if (disc_.load(kCourses[course].line, c.line) && c.road.load(c.line, course, reverse) && c.cameras.load(disc_, course, time, reverse)) return true;
    error_ = std::string("cannot load ") + kCourses[course].name;
    return false;
}

void Game::useWay(CourseRead& c) {
    road_ = std::move(c.road);
    cameras_ = std::move(c.cameras);
    v_.point = v_.pointBefore = 0;
    rivals_.clear();
}

void Game::useCourse(CourseRead& c, bool pagesLater) {
    line_.swap(c.line);
    road_ = std::move(c.road);
    // The cars stood on the course before, whose points this one may not have; the lamps and
    // sounds look at them every frame, in the menus too, until resetRace() puts them on the grid.
    v_.point = v_.pointBefore = 0;
    rivals_.clear();
    ambience_ = std::move(c.ambience);
    cameras_ = std::move(c.cameras);
    course_ = std::move(c.data);
    r_.setCourse(course_, !pagesLater);
    r_.setAmbience(ambience_);
    r_.setSmoke(c.smoke);
    // The GPU has its own copies now; of the pages, once they are sent.
    if (!pagesLater)
        for (Page& p : course_.textures.pages) std::vector<uint32_t>().swap(p.px);
    std::vector<Vertex>().swap(course_.vertices);
    for (Page* p : {&ambience_.sky, &ambience_.scenery[0], &ambience_.scenery[1], &ambience_.scenery[2], &course_.mirrorTex, &course_.boards.page}) std::vector<uint32_t>().swap(p->px);
    mark_.assign(course_.blocks.size(), 0);
    if (c.artRead) {
        display_.useCourse(c.course, c.art);
        if (!recordsRead_) {
            const HudArt& a = display_.art();
            std::copy(&a.record[0][0], &a.record[0][0] + 21, &records_[0][0]);
            std::copy(&a.sector[0][0][0], &a.sector[0][0][0] + 63, &fastest_[0][0][0]);
            recordsRead_ = true;
            applySave();
        }
    }
    courseId_ = c.course;
    courseTime_ = c.time;
}

// The body only when it is another than the one the renderer has; the rest when the car is.
bool Game::readCar(CarRead& k, int car, const Look& look) {
    k.car = car;
    k.look = look;
    k.body = model_ < 0 || look != look_;
    if (k.body && !k.c.load(disc_, look.model, look.livery, look.rims, 0, line_, look.colours.data(), look.number)) { error_ = "cannot load car"; return false; }
    k.data = car != carId_;
    if (k.data) {
        if (!disc_.load(specOf(car), k.spec)) { error_ = "cannot load car data"; return false; }
        // Without its sounds the game can still be played.
        sound_.loadCar(disc_, car);
        k.meterRead = display_.readMeter(disc_, car, k.meter, k.bar);
    }
    return true;
}

bool Game::useCar(CarRead& k) {
    if (k.body) {
        car_ = std::move(k.c);
        r_.setCar(car_);
        model_ = k.look.model;
        look_ = k.look;
    }
    if (k.data) {
        if (!spec_.load(k.spec)) { error_ = "cannot load car data"; return false; }
        if (k.meterRead) display_.useMeter(k.car, k.meter, k.bar);
        carId_ = k.car;
    }
    return true;
}

void Game::applySave() {
    for (int c = 0; c < SaveData::kClasses; ++c)
        for (int k = 0; k < SaveData::kCourses; ++k)
            if (saved_.lap[c][k] >= 0 && saved_.lap[c][k] < records_[c][k]) {
                records_[c][k] = saved_.lap[c][k];
                for (int i = 0; i < SaveData::kSectors; ++i) fastest_[c][k][i] = saved_.sector[c][k][i];
            }
}

void Game::keep() {
    // Only what beats the disc's records is kept as a record.
    if (recordsRead_) {
        const HudArt& a = display_.art();
        for (int c = 0; c < SaveData::kClasses; ++c)
            for (int k = 0; k < SaveData::kCourses; ++k)
                if (records_[c][k] < a.record[c][k]) {
                    saved_.lap[c][k] = records_[c][k];
                    for (int i = 0; i < SaveData::kSectors; ++i) saved_.sector[c][k][i] = fastest_[c][k][i];
                }
    }
    saved_.course = fmFrom_ >= 0 ? fmFrom_ : courseId_;  // not the radio's
    saved_.car = carId_;
    saved_.song = song_;
    saved_.camera = cam_;
    saved_.manual = manual_;
    saved_.difficulty = difficulty_;
    std::snprintf(saved_.team, sizeof saved_.team, "%s", teamEntered_ ? name_.c_str() : "");
    std::snprintf(saved_.driver, sizeof saved_.driver, "%s", driver_.c_str());
    saved_.paint = teamPaint_;
}

// FILE 1 is the path given, FILE 2 and 3 have their number before its ending.
SaveFile Game::saveSlot(int k) const {
    if (savePath_.empty() || k == 0) return SaveFile(savePath_);
    std::string p = savePath_;
    const size_t dot = p.find_last_of('.'), slash = p.find_last_of("/\\");
    const size_t at = dot != std::string::npos && (slash == std::string::npos || dot > slash) ? dot : p.size();
    p.insert(at, std::to_string(k + 1));
    return SaveFile(p);
}

void Game::useSave(const SaveData& s) {
    saved_ = s;
    savedRead_ = true;
    song_ = saved_.song >= 0 && saved_.song <= kSongCount + 1 ? saved_.song : 0;
    if (!songOpen()) song_ = 0;
    v_.engine.manual = manual_ = saved_.manual;
    cam_ = saved_.camera & 1;
    difficulty_ = std::clamp(int(saved_.difficulty), 0, 2);
    // A file from before the names keeps the original's own.
    teamEntered_ = saved_.team[0] != 0;
    name_ = teamEntered_ ? std::string(saved_.team) : disc_.text(kDefaultName);
    driver_ = saved_.driver;
    teamPaint_ = std::clamp(int(saved_.paint), 0, 3);
    fillTeam();
    useSettings();
    discRecords();
    if (recordsRead_) applySave();
}

void Game::discRecords() {
    if (!recordsRead_) return;
    const HudArt& a = display_.art();
    std::copy(&a.record[0][0], &a.record[0][0] + 21, &records_[0][0]);
    std::copy(&a.sector[0][0][0], &a.sector[0][0][0] + 63, &fastest_[0][0][0]);
}

void Game::resetRace(bool quiet) {
    countDriven();
    // A lap's record counts once its race is finished.
    if (recordsRead_) {
        discRecords();
        applySave();
    }
    const bool racing = !entries_.empty() && int(rivalGrid_.size()) == int(entries_.size()) && state_ != Menu;
    // The draught behind another car (F_213d60 by the race's 0x1dbe528, the difficulty):
    // stronger the harder the game.
    const float draft = difficulty_ == 0 ? 0.18f : difficulty_ == 1 ? 0.3f : 0.6f;
    v_.setup(spec_, car_.info.data(), model_);
    v_.engine.manual = manual_;
    v_.start(road_, racing ? kRivals : 0);  // with rivals, last on the grid
    v_.slot = 0;
    v_.draft[0] = v_.draft[1] = nullptr;
    v_.draftScale = draft;
    rivals_.assign(racing ? entries_.size() : 0, Rival{});
    rivalLamps_.assign(rivals_.size(), std::vector<float>(kLamps, 0.f));
    rivalPopup_.assign(rivals_.size(), 0.f);
    for (int i = 0; i < int(rivals_.size()); ++i) {
        const Rival::Entry& e = entries_[size_t(i)];
        Rival& r = rivals_[size_t(i)];
        r.setup(e, rivalCars_[size_t(rivalCar_[size_t(i)])].info.data(), e.model, i, road_, rivalGrid_[size_t(i)], seeds_[size_t(i)]);
        r.car.slot = 1 + i;
        r.car.draftScale = draft;
    }
    for (float t = 0; t < kRest; t += kStep) {
        v_.step(road_, {}, Vehicle::Grid);
        for (Rival& r : rivals_) r.car.step(road_, {}, Vehicle::Grid);
    }
    place_ = racing ? int(rivals_.size()) + 1 : 0;
    gridFrame_ = gridSteps_ = 0;
    gates_.clear();
    nextGate_.assign(rivals_.size() + 1, 0);
    gapMs_ = leadMs_ = 0;
    if (racing && showsGaps())
        for (int lap = 0; lap < laps(); ++lap) {
            const int from = lap * road_.lengthCm;
            for (int cm : {from + sectorEnd(0), from + sectorEnd(1), from + road_.lengthCm}) gates_.push_back({cm});
        }
    // No time limit until the race starts (startCountdown).
    timeLeft_ = -1;
    timeCount_ = timeAt_ = timeShown_ = overFrame_ = 0;
    timeUpFrame_ = overShown_ = -1;
    view_ = {v_.rot.x, v_.rot.y, 0};
    follow();
    lap_ = 0;
    time_ = last_ = best_ = total_ = 0;
    countdown_ = kCountdown;
    shift_ = 0;
    go_ = false;
    std::fill(lamps_, lamps_ + kLamps, 0.f);
    popup_ = 0;
    effects_.clear();
    cameras_.reset();
    replay_ = false;
    finishFrame_ = replayIn_ = replayOut_ = 0;
    replayAt_ = 0;
    sound_.reset(audio_.voices);
    std::fill(lapMs_, lapMs_ + 3, -1);
    lapLog_.clear();
    sectorAt_ = sectorFrom_ = replayFrame_ = countdownFrame_ = 0;
    sectorFrame_ = leadFrame_ = wrongFrame_ = -1;
    if (quiet) {
        said_.clear();
        stopVoice();
    }
    countSaid_ = raceFrame_ = 0;
    nearSaid_[0] = nearSaid_[1] = false;
    placeWas_ = place_;
    liveFrame_ = wrongCount_ = corner_ = cornerFrom_ = halfSaid_ = samePlace_ = 0;
    section_ = sectionWas_ = sectionLap_ = 0;
    wrongSaid_ = homeSaid_ = false;
    // F_298b58 at the race's start: the music's group back to its level, not let go.
    raceMusic_ = {1, 1, 1, 0, 0};
    musicOut_ = false;
    lastSaid_ = -1;
    boards_.reset();
    stepBoards();
}

// What F_221110 and F_2217b8 go by. The original's clock starts 181 frames before the
// countdown the port shows, and is at 420 as the race starts.
void Game::stepBoards() {
    BoardClock::Now n;
    const bool counting = state_ == Countdown;
    const bool racing = state_ == Race || state_ == Finished;
    n.state = counting ? BoardClock::Now::kCounting : !racing ? BoardClock::Now::kWaiting : go_ ? BoardClock::Now::kGo : BoardClock::Now::kRacing;
    n.clock = counting ? 181 + countdownFrame_ : 420;
    n.plain = radio_ || mode_ == kFreeRun;
    n.mode = mode_ == kGrandPrix ? 0 : 1;
    n.lap = lap_;
    n.done = lapsDone();
    n.laps = laps();
    n.points = int(road_.points.size());
    n.along = (v_.point - road_.startLine) * road_.onward();
    if (n.along < 0) n.along += n.points;
    n.place = place_ - 1;
    boards_.step(n);
    boards_.show.reverse = road_.reverse;
    // The song as in the race alone: the radio, a replay and a free run have the radio's sign.
    const int song = song_ ? song_ - 1 : courseId_ >= 0 ? kCourseSong[courseId_] : -1;
    boards_.show.song = n.plain || replay_ || song >= kSongCount ? -1 : song;
}

int Game::sectorEnd(int k) const {
    // As the car counts its way: forwards the numbers fall.
    const int to = road_.section[k];
    int cm = road_.reverse ? 0 : -road_.points[size_t(road_.startLine)].lengthCm;
    for (int i = road_.startLine; i != to; i = road_.wrap(i + road_.onward())) cm += road_.points[size_t(i)].lengthCm;
    return (cm % road_.lengthCm + road_.lengthCm) % road_.lengthCm;
}

// With rivals, as the original keeps its section records (F_2149e8 for the player, F_2153f0
// for each rival): passing a line behind, the player sees the time since the car before passed
// it; leading, the display waits for the next car to pass and shows how far ahead the player
// was. Not at the finish.
void Game::clockGaps() {
    if (gates_.empty() || replay_) return;
    const int now = int(std::lround(total_ * 60)) + 1;  // frames, from 1: 0 marks a line no car has passed
    const int finish = int(gates_.size()) - 1;
    for (size_t c = 0; c <= rivals_.size(); ++c) {
        const Vehicle& v = c ? rivals_[c - 1].car : v_;
        int& next = nextGate_[c];
        while (next < int(gates_.size()) && v.distCm >= gates_[size_t(next)].distCm) {
            int& at = gates_[size_t(next)].at;
            const bool shows = next < finish;
            if (c == 0) {
                // With a table each line adds the next time, to under 99 seconds (F_2149e8).
                if (timeCount_ > 0 && timeAt_ < timeCount_ && state_ == Race) {
                    const int extra = timeFile_[timeFrom_ + size_t(timeAt_++)] * 60;
                    timeLeft_ = std::min(timeLeft_ + extra, kMostTime);
                    beep(kExtend, 0xbb80, 32);
                }
                if (at > 0) {
                    gapMs_ = gapMs(now - at);
                    if (shows) sectorFrame_ = 0;
                } else if (at == 0) {
                    at = -now;
                }
            } else {
                if (at < 0) {
                    leadMs_ = gapMs(now + at);
                    if (shows && sectorFrame_ < 0) leadFrame_ = 0;
                }
                at = now;
            }
            ++next;
        }
    }
}

// The sector and section displays (the original's counts at 0x1dbf204 and 208): one sounds
// as it starts, and the original counts that first frame twice.
void Game::countSections() {
    if (mode_ == kGrandPrix && overFrame_ > 0) return;  // held by COUNTDOWN TO GAME OVER
    for (int* f : {&sectorFrame_, &leadFrame_}) {
        if (*f < 0) continue;
        if (*f == 0) {
            if (!replay_) beep(kNotice, 0xbb80, rivals_.empty() ? 80 : 96);
            ++*f;
        }
        if (++*f >= Hud::kSectorFrames) *f = -1;
    }
}

// The race's clock (F_212120 at 0x21239c, F_2126a8 at 0x212b64): it runs from the start to
// the end of the wait after the finish; reaching nought in the race ends it, and a Grand Prix
// with it.
void Game::clockTime() {
    if (timeLeft_ < 0 || replay_) return;
    if (timeLeft_ > 0) timeShown_ = gapMs(--timeLeft_);
    else timeShown_ = 0;
    if (timeLeft_ == 0 && state_ == Race) {
        state_ = Finished;
        timeUpFrame_ = 0;
        if (!rivals_.empty()) finishPlace_ = place_;
        if (!rivals_.empty() && mode_ == kGrandPrix) gpResult_ = kGpOut;
        keepResult(false);
    }
}

// COUNTDOWN TO GAME OVER (F_218068): in a Grand Prix, a duel, time attack and Pac-Man, under a
// minute left and nothing else in the display. It sounds as it starts and comes in over its
// first 240 frames; anything else in the display holds it, and more than a minute ends it. A
// Grand Prix's section display waits while it runs; time attack's sector time goes first.
void Game::countOver() {
    overShown_ = -1;
    if (timeLeft_ < 0 || timeCount_ > 0 || replay_) return;
    if (mode_ != kGrandPrix && mode_ != kDuel && mode_ != kTimeAttack && mode_ != kPacMan) return;
    const bool other = mode_ == kGrandPrix ? overFrame_ == 0 && (sectorFrame_ >= 0 || leadFrame_ >= 0) : mode_ == kTimeAttack && sectorFrame_ >= 0;
    if (other) return;
    if (timeLeft_ > kLastMinute) {
        overFrame_ = 0;
        return;
    }
    if (overFrame_ == 0) beep(kNotice, 0xbb80, 64);
    overShown_ = std::min(overFrame_++, kTimeUpFrames);
}

// F_2146b8: frames to milliseconds, with the thousandths that frames cannot give made up
// (the original takes them from its shared random sequence).
int Game::gapMs(int frames) {
    gapSeed_ = gapSeed_ * 0x41c64e6du + 0x3039u;
    return int(float(frames) * 0.0166666675f * 1000.f) + int(gapSeed_ >> 16 & 15);
}

void Game::clockSectors() {
    if (mode_ == kFreeRun) return;
    if (!rivals_.empty()) { clockGaps(); return; }
    if (lap_ < 1 || sectorAt_ > 1) return;
    const int n = int(road_.points.size()), past = road_.section[sectorAt_] - v_.point;  // numbers fall on the way: never raced alone backwards
    if (past < 0 || past > n / 8 || v_.alongRoad) return;
    const int now = milliseconds(time_);
    sectorMs_[sectorAt_] = now - sectorFrom_;
    sector_ = {sectorAt_ + 1, now - sectorFrom_, fastest_[recordClass()][courseId_][sectorAt_]};
    sectorFrom_ = now;
    sectorFrame_ = 0;
    ++sectorAt_;
}

void Game::toMenu(bool music) {
    state_ = Menu;
    menus_.resetPanel();
    resetRace();
    if (!music) return;
    audio_.music.setFade(1);
    if (audio_.music.file() != kMenuTune.file) audio_.music.play(kMenuTune.file, float(kMenuTune.level) / 65536 * kMusicLevel);
}

void Game::startDrive() {
    drivenCounted_ = false;
    if (cameras_.hasIntro()) {
        state_ = PreRace;
        preRaceFrame_ = 0;
        preRaceWhite_ = 0;
        preRaceAudioTimer_ = 0;
        preRaceSkipping_ = false;
        cameFromPreRace_ = true;
        audio_.music.play(23 + courseId_ * 2 + (ciReverse_ ? 1 : 0), kEffects, false);
        return;
    }
    cameFromPreRace_ = false;
    startCountdown();
}

void Game::startCountdown() {
    state_ = Countdown;
    std::copy(fastest_[recordClass()][courseId_], fastest_[recordClass()][courseId_] + 3, rsRecord_);
    // The time limit (F_213d60 by mode): with a table the first time, the rest one at each line.
    if (mode_ != kFreeRun && mode_ != kPylon) {
        timeLeft_ = kTenMinutes;
        const bool trial = mode_ == kTrial;
        if (trial || (mode_ == kGrandPrix && gp_ == 2)) {
            const int file = trial ? 245 : 244;
            if (timeFileNo_ != file) timeFileNo_ = disc_.load(file, timeFile_) ? file : -1;
            const int count = trial ? kTrialTimes : kGpLineTimes;
            // By the difficulty (F_215dd8 reads the race's 0x1dbe528), not the car.
            const size_t from = trial ? size_t(kTrialTimes) * size_t(difficulty_) : size_t(7 * kGpLineTimes) * size_t(difficulty_) + size_t(kGpLineTimes) * size_t(courseId_);
            if (timeFileNo_ == file && timeFile_.size() >= from + size_t(count)) {
                timeFrom_ = from;
                timeCount_ = count;
                timeLeft_ = timeFile_[from] * 60;
                timeAt_ = 1;
            }
        }
        timeShown_ = int(float(timeLeft_) * 0.0166666675f * 1000.f);  // F_214708
    }
    countdown_ = kCountdown;
    countdownFrame_ = 0;
    audio_.music.play(kCountTune.file, float(kCountTune.level) / 65536 * kEffects, false);
}

void Game::playSong() {
    if (song_ > kSongCount) { audio_.music.play(-1, 0); return; }
    const Tune& t = kSongs[song_ ? song_ - 1 : kCourseSong[courseId_]];
    audio_.music.play(t.file, float(t.level) / 65536 * kMusicLevel);
}

// One frame of sound, after the car's.
void Game::hear() {
    // All comes in at the countdown, and goes three seconds after the finish.
    if (state_ == PreRace) {
        fade_ = 0;
        audio_.voices.setLevel(0);
        if (preRaceAudioTimer_ > 0) audio_.music.setFade(preRaceAudioTimer_ > 10 ? float(preRaceAudioTimer_ - 10) / 100.f : 0.f);
        else audio_.music.setFade(1.f);
        return;
    }
    fade_ = state_ == Countdown ? std::min(1.f, (kCountdown - countdown_) * 4) : state_ == Finished && !replay_ ? clampf(1 - float(finishFrame_ - 180) / 50, 0, 1) : 1;
    if (radio_) {
        djLevels();  // the DJ's groups
    } else {
        stepRaceMusic();
        audio_.voices.setLevel(kEffects * fade_);
        // F_216628: the replay's music sinks over 110 frames of its end's 120.
        audio_.music.setFade(fade_ * raceMusic_.level * (replayOut_ ? clampf(1 - float(replayOut_) / 110, 0, 1) : 1));
    }
    CarSound::Ear ear;
    const Camera c = camera();
    ear.replay = replay_ || radio_;
    ear.inside = cam_ && !replay_ && !radio_;
    ear.eye = toView(c.eye);
    ear.look = norm(toView(c.at) - ear.eye);
    if (replay_ || radio_) {
        const bool own = replayView_ < 2;
        ear.cut = replayView_ != hearView_ || (own && cameras_.cut(replayView_));
        hearView_ = replayView_;
        const Vec3 d = v_.pos - ear.eye;
        const float ahead = dot(d, ear.look), aside = std::sqrt(std::max(0.f, dot(d, d) - ahead * ahead));
        ear.seesCar = ahead > 0 && aside < ahead * std::tan(c.fovY / 2) * float(r_.width()) / float(r_.height());
    }
    sound_.step(audio_.voices, v_, road_, courseId_, radio_ && !rivals_.empty() ? rivals_[size_t(fmCar_)].model : model_, ear);
}

void Game::startReplay(bool again) {
    if (!again) {
        result_ = total_;
        tapeEnd();
    }
    tapeFull_ = -1;
    tapeFailed_ = false;
    const int view = replayView_;
    const GpResult result = gpResult_;
    const int place = finishPlace_;
    const DjGroup music = raceMusic_;
    const int said = lastSaid_;
    // F_216410 ends no narration: the finish's words go on into the race's own replay.
    resetRace(again);
    // The music's group goes on as it was, but for a GP's last race, whose replay brings it
    // back over 31 frames (F_216410 calls F_298b58(2, 30) when 0x1dbe884 is set).
    raceMusic_ = music;
    lastSaid_ = said;
    if (lastGpRace()) fadeRaceMusic(1, 30);
    gpResult_ = result;
    finishPlace_ = place;
    replayView_ = view;
    countDriven();  // the race's own distance, before its replay takes the car
    if (replayGrid_.rivals.size() == rivals_.size()) {
        v_ = replayGrid_.car;
        rivals_ = replayGrid_.rivals;
        gridFrame_ = replayGrid_.frame;
        rank();
        view_ = {v_.rot.x, v_.rot.y, 0};
        follow();
    }
    replay_ = true;
    replayIn_ = 120;
    replayFromBlack_ = again;
    hearView_ = -1;
    state_ = Countdown;
    // The replay of a GP's last race, won: the tune of its own (F_216628 starts track 20,
    // R5.ALL 19, when 0x1dbe884 is set and the player's place 0x1dbf234 is the first), the
    // one with the radio's words in it. Any other replay: the race's own.
    if (!again && lastGpRace() && finishPlace_ == 1) audio_.music.play(kWinReplayTune.file, float(kWinReplayTune.level) / 65536 * kMusicLevel);
    else playSong();
}

// The original's 0x1dbe884, set by F_281f58 as a GP race is entered: its fourth race, or
// the first of the fifth GP (whose only race it is).
bool Game::lastGpRace() const {
    return mode_ == kGrandPrix && (gpAt_ == 3 || (gp_ == 4 && gpAt_ == 0));
}

// The original's chase view: it turns after the car by a fixed share each frame, and
// comes closer rather than pass through a wall.
void Game::follow() {
    view_.x = wrapOnce(view_.x + angleBetween(v_.rot.x, view_.x) * 0.125f);
    view_.y = wrapOnce(view_.y + angleBetween(v_.rot.y, view_.y) * 0.166f);
    constexpr float kBehind = 2.7f;
    const Vec3 eye = v_.pos + bodyToWorld(view_) * Vec3{0, -1.2f, v_.tail - kBehind - 0.3f};
    const Road::Wall w = road_.wall(eye, v_.point, v_.place.lateral >= 0);
    reach_ = w.hit ? w.depth * 1.4f + kBehind : kBehind;
}

// The original's lamps: lit at night and in tunnels, and by the brakes. Pop-up lamps
// rise before they light, and go out before they fold away. Flashing ones belong to the
// rival in a duel.
void Game::lampsOf(const Vehicle& v, bool folds, int grade, float* lamps, float& popup) const {
    const bool tunnel = road_.points[size_t(v.point)].zone & Road::kTunnel, lit = ambience_.night || tunnel, braking = v.engine.brake > 0.1f;
    auto toward = [](float& x, float target, float step) { x = x < target ? std::min(x + step, target) : std::max(x - step, target); };
    constexpr float kFade = 32 / 255.f, kHeat = 16 / 255.f;
    if (folds && (lit || lamps[kHeadLamp] <= 0)) toward(popup, lit, 1 / 16.f);
    if (!folds || !lit || popup >= 1) toward(lamps[kHeadLamp], lit, kFade);
    toward(lamps[kTailLamp], braking ? 1 : lit ? 48 / 255.f : 0, kFade);
    toward(lamps[kBrakeLamp], braking, kFade);
    toward(lamps[kNightLamp], ambience_.night, kFade);
    static const float kGlow[] = {128 / 255.f, 192 / 255.f, 1};
    toward(lamps[kBrakeDisc], braking && v.speed >= 33.3f ? kGlow[grade] : 0, kHeat);
}

void Game::lamps() {
    ++frame_;
    lampsOf(v_, car_.moving[0].kind == Car::Moving::Popup, carGrade(), lamps_, popup_);
    // The rivals' are as the player's; their brake discs glow as the class's cars do.
    for (size_t i = 0; i < rivals_.size(); ++i)
        lampsOf(rivals_[i].car, rivalCars_[size_t(rivalCar_[i])].moving[0].kind == Car::Moving::Popup, carGrade(), rivalLamps_[i].data(), rivalPopup_[i]);
}

// As the original's frame: each car's neighbours from where all were, then the player,
// then the rivals, then the cars that touch, then the places.
void Game::drive(const Controls& c, Vehicle::Phase phase) {
    if (radio_) {
        // The radio's run: the rivals alone; the camera and the ear follow the one chosen.
        std::vector<const Vehicle*> cars;
        for (const Rival& r : rivals_) cars.push_back(&r.car);
        listNeighbours(cars, -1, road_.lengthCm, near_);
        near_.insert(near_.begin(), Neighbours{});
        stepRivals(phase);
        if (!rivals_.empty()) v_ = rivals_[size_t(fmCar_)].car;
        return;
    }
    if (!rivals_.empty()) {
        std::vector<const Vehicle*> cars{&v_};
        for (const Rival& r : rivals_) cars.push_back(&r.car);
        listNeighbours(cars, 0, road_.lengthCm, near_);
        v_.draft[0] = near_[0].ahead[0].car;
        v_.draft[1] = near_[0].ahead[1].car;
    }
    v_.step(road_, c, phase);
    stepRivals(phase);
}

void Game::step(const Controls& given) {
    orbit_ += kStep * 0.4f;
    lamps();
    const bool driving = state_ == Countdown || state_ == Race || state_ == Finished;
    Controls c = given;
    if (driving && replay_) {
        if (replayAt_ >= record_.size()) { afterRace(); return; }
        // F_216628: its end is START, the finish, or the last 120 frames of what was driven;
        // the black comes over 120 more.
        if (replayIn_) --replayIn_;
        if (!replayOut_ && (state_ == Finished || replayAt_ + 121 > record_.size())) replayOut_ = 1;
        else if (replayOut_ && ++replayOut_ > 120) { afterRace(); return; }
        c = record_[replayAt_++];
    } else if (driving && !radio_) {
        if (state_ == Countdown && !replayAt_) {
            record_.clear();
            replayGrid_ = {v_, rivals_, gridFrame_};
            tapeStart();
        }
        if (state_ == Finished) c = v_.coast(road_);
        record_.push_back(c);
        ++replayAt_;
    }
    if (state_ == Countdown) {
        if (replay_) ++replayFrame_;
        ++countdownFrame_;
        drive(c, Vehicle::Grid);
        stepBoards();
        countdown_ -= kStep;
        if (countdown_ <= 0) {
            state_ = Race;
            go_ = true;
            if (!replay_) playSong();
        }
        follow();
        if (replay_) cameras_.step(v_, road_, lap_);
        sayRace();
        sayFrame();
        hear();
        return;
    }
    if (state_ == Paused) {
        stepPause();
        return;
    }
    if (state_ == PreRace) {
        ++preRaceFrame_;
        cameras_.stepIntro();
        c = {};
        drive(c, Vehicle::Grid);
        stepBoards();
        ++gridSteps_;
        if (!preRaceSkipping_ && cameras_.introEndFrame() > 0 && preRaceFrame_ > cameras_.introEndFrame() - 120) {
            preRaceSkipping_ = true;
            preRaceWhite_ = 1;
            preRaceAudioTimer_ = 110;
        }
        if (preRaceAudioTimer_ > 0) {
            --preRaceAudioTimer_;
            if (preRaceAudioTimer_ == 1) audio_.music.play(-1, 0);
        }
        if (preRaceSkipping_) {
            ++preRaceWhite_;
            if (preRaceWhite_ > 120) {
                audio_.music.setFade(1.f);
                startCountdown();
                return;
            }
        }
        hear();
        return;
    }
    if (state_ == Menu) { ++screenFrame_; sequenceFrame(); modesFrame(); narrationFrame(); coursesFrame(); gpFrame(); taClassFrame(); timeOfDayFrame(); carClassFrame(); duelFrame(); carSelectFrame(); courseIntroFrame(); loadingFrame(); showroomFrame(); difficultyFrame(); entryFrame(); welcomeFrame(); reportFrame(); saveAskFrame(); saveFilesFrame(); fmTimeFrame(); optionsFrame(); garageFrame(); garageViewFrame(); recordFrame(); designFrame(); paintShopFrame(); numberFrame(); awardFrame(); resultFrame(); presentFrame(); replaysFrame(); }
    if (state_ != Race && state_ != Finished) return;
    if (radio_) fmFrame();
    if (state_ != Race && state_ != Finished) return;  // left the radio
    if (replay_) ++replayFrame_;
    countSections();
    countOver();
    if (state_ == Race && countdownFrame_ > 0 && countdownFrame_ < Hud::kCountdownFrames) ++countdownFrame_;
    if (wrongFrame_ >= 0 && ++wrongFrame_ >= Hud::kWrongWayFrames) wrongFrame_ = -1;
    if (wrongFrame_ < 0 && state_ == Race && v_.alongRoad != road_.reverse && v_.speed > 5) wrongFrame_ = 0;
    drive(c, go_ ? Vehicle::Go : Vehicle::Racing);
    stepBoards();
    go_ = false;
    follow();
    const CarLight l = ambience_.light(road_, v_.point, v_.place);
    Vec3 lit = l.ambient;
    for (int k = 0; k < 3; ++k) lit = lit + l.colour[k] * std::max(l.to[k].y, 0.f);
    if (!radio_) effects_.step(v_, road_, model_, {std::min(lit.x / 2, 1.f), std::min(lit.y / 2, 1.f), std::min(lit.z / 2, 1.f)});
    if (replay_ || radio_) cameras_.step(v_, road_, lap_);
    sayRace();
    sayFrame();
    hear();
    if (state_ == Finished && !replay_) {
        clockTime();
        // Out of time there is no replay: the original waits 240 frames, its screen going
        // black over the last 120, and leaves the race (F_2144c8, F_2126a8; exit 0x20002).
        if (timeUpFrame_ >= 0) {
            if (++timeUpFrame_ >= kTimeUpFrames) afterRace();
            return;
        }
        // The same wait after the finish, but into white, and then the replay.
        if (++finishFrame_ >= kTimeUpFrames) startReplay();
        return;
    }
    if (state_ != Race) return;
    time_ += kStep;
    total_ += kStep;
    clockSectors();
    clockTime();
    if (state_ != Race) return;  // the time ran out
    if (v_.metres >= float(lap_) * float(road_.lengthCm) * 0.01f) {
        if (lap_ > 0) {
            last_ = time_;
            const int ms = milliseconds(time_);
            lapLog_.push_back(ms);
            if (lap_ > 3) std::rotate(lapMs_, lapMs_ + 1, lapMs_ + 3);  // a free run's last three
            lapMs_[std::min(lap_, 3) - 1] = ms;
            int* fastest = fastest_[recordClass()][courseId_];
            if (sectorAt_ == 2 && !replay_ && rivals_.empty() && mode_ != kFreeRun) {
                sectorMs_[2] = ms - sectorFrom_;
                if (lapLog_.size() == 1 || ms < *std::min_element(lapLog_.begin(), lapLog_.end() - 1)) std::copy(sectorMs_, sectorMs_ + 3, rsSplits_);
                sector_ = {3, sectorMs_[2], fastest[2]};
                sectorFrame_ = 0;
            }
            if (!replay_ && recordsRead_ && mode_ == kTimeAttack && ms < records_[recordClass()][courseId_]) {
                records_[recordClass()][courseId_] = ms;
                if (sectorAt_ == 2) std::copy(sectorMs_, sectorMs_ + 3, fastest);
            }
            sectorAt_ = sectorFrom_ = 0;
            if (best_ <= 0 || last_ < best_) best_ = last_;
            time_ = 0;
        }
        // A Grand Prix's first crossing of the line starts the race information, on the count
        // the section display behind uses (as the original's lap change, 0x215334).
        if (lap_ == 0 && mode_ == kGrandPrix && !rivals_.empty() && !replay_) sectorFrame_ = 0;
        const int line = lap_ + 1;
        ++lap_;
        if (mode_ != kFreeRun && lap_ > laps()) {
            lap_ = laps();
            state_ = Finished;
            if (!rivals_.empty() && !replay_) finishPlace_ = place_;
            if (!rivals_.empty() && !replay_ && mode_ == kGrandPrix) {
                const bool through = place_ <= gpRace_[gp_][gpAt_].qualify;
                gpResult_ = !through ? kGpOut : gpAt_ + 1 >= gpRaces(gp_) ? kGpWon : kGpNext;
            }
            if (!replay_ && mode_ == kTimeAttack) {
                const int ms = milliseconds(total_);
                int& t = saved_.total[recordClass()][courseId_];
                if (t < 0 || ms < t) t = ms;
                ++saved_.races;
                keep();
            }
            if (!replay_) keepResult(true);
        }
        if (mode_ != kFreeRun || line <= laps()) sayLap(line);
    }
}

// ---- The Grand Prix ----

bool Game::gpTables() {
    const uint8_t *courses = disc_.table(kGpCourses), *times = disc_.table(kGpTimes), *qualify = disc_.table(kGpQualify), *laps = disc_.table(kGpLaps);
    if (!courses || !times || !qualify || !laps) return false;
    for (int g = 0; g < kGps; ++g) {
        for (int k = 0; k < kGpRaces; ++k) {
            GpRace& r = gpRace_[g][k];
            r.course = int(u32(courses + 16 * g + 4 * k));
            r.time = int(u32(times + 16 * g + 4 * k));
            r.qualify = int(u32(qualify + 16 * g + 4 * k));
            if (r.course < 0 || r.course >= kCourseCount) return false;
        }
        gpLapTable_[g] = int(u32(laps + 4 * g));
    }
    for (int k = 0; k < kGpRaces; ++k) {
        gpLate_[k].course = int(u32(courses + 16 * 6 + 4 * k));
        gpLate_[k].time = int(u32(times + 16 * 6 + 4 * k));
        if (gpLate_[k].course < 0 || gpLate_[k].course >= kCourseCount) return false;
    }
    return true;
}

int Game::gpRaces(int gp) const {
    int n = 0;
    while (n < kGpRaces && gpRace_[gp][n].qualify > 0) ++n;
    return n;
}

bool Game::gpPlayable(int gp) const { return gpRead_ && gpRaces(gp) > 0; }

// F_281f58: the fourth Grand Prix (0x1dbe530 set) runs its courses backwards.
bool Game::backwards() const { return mode_ == kGrandPrix && gp_ == 3; }

// The original draws its rivals' seeds from a second sequence of its own, which runs on
// through everything played before; this one starts afresh.
void Game::newSeeds() {
    seedFrom_ ^= uint32_t(frame_);
    seeds_.resize(kRivals);
    for (uint32_t& s : seeds_) {
        seedFrom_ = seedFrom_ * 0x41c64e6du + 0x3039u;
        s = seedFrom_ >> 16;
    }
}

// The race's table of rivals: who drives what, with which engine and weight, and where each
// starts. As the original's F_217680 (the table) and F_213d60 (its rows and places) choose by
// mode: a Grand Prix's and a 99 Trial's thirteen from the front; a duel's one, row `duel_`, and
// the BATTLE ROYAL's four, rows 4 to 7, at the back beside the player; Pac-Man's four ghosts,
// rows 8 to 11, at the back in an order of chance.
bool Game::loadRivals() {
    RivalsRead r;
    if (!readRivals(r)) return false;
    for (size_t k = 0; k < r.looks.size(); ++k) {
        if (!readRivalCar(r, k)) return false;
        useRivalCar(r, k);
    }
    useRivals(r);
    return true;
}

bool Game::readRivals(RivalsRead& r) {
    // F_217680 picks the table by the race's 0x1dbe528, which only the difficulty is
    // written to (F_285390 as it is chosen, F_24f350 from a loaded game): the harder the
    // game the faster the rivals, whatever car the player drives.
    const int g = difficulty_;
    int file = kRivalTables[g] + 7 * gp_ + courseId_, first = 0, count = kRivals;
    if (mode_ == kTrial) file = 188 + 7 * g + courseId_;
    if (mode_ == kDuel || mode_ == kPacMan) {
        file = 209 + g;
        first = mode_ == kPacMan ? 8 : duel_;
        count = mode_ == kPacMan || duel_ == 4 ? 4 : 1;
    }
    // RIDGE CITY FM's run (race type 8): no player, as many rivals as the table's first word.
    std::vector<uint8_t> f;
    if (!(radio_ ? readFmRivals(f) : disc_.load(file, f)) || f.size() < 4) return false;
    if (radio_) count = kFmCars;
    if (f.size() < 4 + 276 * size_t(first + count)) return false;
    std::vector<Rival::Entry>& e = r.entries;
    e.assign(static_cast<size_t>(count), {});
    for (int i = 0; i < count; ++i)
        if (!e[size_t(i)].load(&f[4 + 276 * size_t(first + i)], 276)) return false;
    // A duel's and Pac-Man's rivals wait for the player (F_217680 reads file 212 + the
    // difficulty for them; F_219bb0 gives each its row's two words).
    if (!radio_ && (mode_ == kDuel || mode_ == kPacMan)) {
        std::vector<uint8_t> w;
        if (!disc_.load(212 + g, w) || w.size() < 8 * size_t(first + count)) return false;
        for (int i = 0; i < count; ++i) {
            Rival::Entry& x = e[size_t(i)];
            x.wait = mode_ == kDuel ? Rival::kDuelWait : Rival::kPacManWait;
            x.waitAhead = int(u32(&w[8 * size_t(first + i)]));
            x.waitBehind = int(u32(&w[8 * size_t(first + i) + 4]));
        }
    }
    // Places from 14 less the cars (the player last, 13) on; Pac-Man's ghosts swapped four
    // times, two places of chance each (the original draws them from its shared sequence).
    r.seed = seedFrom_;
    for (int i = 0; i < count; ++i) r.grid.push_back(kRivals + 1 - count - (radio_ ? 0 : 1) + i);
    if (mode_ == kPacMan)
        for (int k = 0; k < 4; ++k) {
            r.seed = r.seed * 0x41c64e6du + 0x3039u;
            const int a = int(r.seed >> 16 & 3);
            r.seed = r.seed * 0x41c64e6du + 0x3039u;
            std::swap(r.grid[size_t(a)], r.grid[size_t(r.seed >> 16 & 3)]);
        }
    // In a Grand Prix (F_21aac0: mode 0, not the last course) the player's car takes the
    // livery of the rivals with the same model; if there is none, one with a model of its
    // grade becomes the player's.
    if (mode_ == kGrandPrix && courseId_ < 6) {
        bool same = false;
        for (Rival::Entry& x : e)
            if (x.model == model_) { x.livery = look_.livery; same = true; }
        if (!same) {
            const int other = (model_ % 6 + 2) % 6 + model_ / 6 * 6;
            for (Rival::Entry& x : e)
                if (x.model == other) { x.model = model_; x.livery = look_.livery; }
        }
    }
    // Each different car once.
    r.car.assign(size_t(count), 0);
    std::vector<int> keys;
    for (int i = 0; i < count; ++i) {
        const Rival::Entry& x = e[size_t(i)];
        const int key = ((x.model * 8 + x.livery) * 8 + x.rims) * 8 + x.colours;
        const auto at = std::find(keys.begin(), keys.end(), key);
        if (at != keys.end()) { r.car[size_t(i)] = int(at - keys.begin()); continue; }
        r.car[size_t(i)] = int(keys.size());
        keys.push_back(key);
        r.looks.push_back(x);
    }
    r.cars.resize(r.looks.size());
    return true;
}

bool Game::readRivalCar(RivalsRead& r, size_t k) {
    const Rival::Entry& x = r.looks[k];
    return r.cars[k].load(disc_, x.model, x.livery, x.rims, x.colours, line_);
}

void Game::useRivalCar(RivalsRead& r, size_t k) {
    r_.setCar(r.cars[k], 1 + int(k));
    strip(r.cars[k]);
}

void Game::strip(Car& c) {
    for (Car::Part* p : {&c.body, &c.inside, &c.glass, &c.hub[0], &c.hub[1], &c.hub[2], &c.hub[3], &c.wheel[0], &c.wheel[1], &c.wheel[2],
                         &c.wheel[3], &c.moving[0].part, &c.moving[0].glass, &c.moving[1].part, &c.moving[1].glass}) {
        std::vector<CarVertex>().swap(p->vertices);
        std::vector<uint16_t>().swap(p->indices);
    }
    for (Page* p : {&c.bodyTex, &c.detailTex, &c.wheelTex, &c.frameTex, &c.paneTex}) std::vector<uint32_t>().swap(p->px);
    std::vector<Vec3>().swap(c.shadow);
}

void Game::useRivals(RivalsRead& r) {
    r_.clearCars(1 + int(r.cars.size()));
    rivalCars_ = std::move(r.cars);
    rivalCar_ = std::move(r.car);
    rivalGrid_ = std::move(r.grid);
    entries_ = std::move(r.entries);
    seedFrom_ = r.seed;
}

bool Game::startGp() {
    gpAt_ = 0;
    chances_ = 3;  // F_281f58
    gpLaps_ = gpLapTable_[gp_];
    return loadRace();
}

bool Game::loadRace(bool drive) {
    if (!select(gpRound(gp_, gpAt_).course, carId_, gpRound(gp_, gpAt_).time)) return false;
    newSeeds();
    gpResult_ = kGpRacing;
    finishPlace_ = 0;
    if (!loadRivals()) { error_ = "cannot load the rivals"; entries_.clear(); return false; }
    state_ = Countdown;  // so that the race is set up with its rivals
    resetRace();
    if (drive) startDrive();
    return true;
}

void Game::stepRivals(Vehicle::Phase phase) {
    if (rivals_.empty()) return;
    for (size_t i = 0; i < rivals_.size(); ++i) {
        Rival& r = rivals_[i];
        // Its lap (0x204, from 1 at the start line) and the lines passed on it (0x208), as
        // F_214790 counts them.
        r.laps = laps();
        r.lap = r.car.distCm >= 0 && road_.lengthCm > 0 ? r.car.distCm / road_.lengthCm + 1 : 0;
        r.sections = r.lap > 0 ? int(r.car.lapCm >= sectorEnd(0)) + int(r.car.lapCm >= sectorEnd(1)) : 0;
        r.car.draft[0] = near_[1 + i].ahead[0].car;
        r.car.draft[1] = near_[1 + i].ahead[1].car;
        r.step(road_, near_[1 + i], v_, phase, gridFrame_);
    }
    std::vector<Vehicle*> cars;
    if (!radio_) cars.push_back(&v_);  // the radio's run has no player's car
    for (Rival& r : rivals_) cars.push_back(&r.car);
    touchCars(cars, road_);
    if (phase == Vehicle::Grid) ++gridFrame_;
    rank();
}

// The original's order of the cars: by how far each has come.
void Game::rank() {
    std::vector<int> order(rivals_.size() + 1);
    std::iota(order.begin(), order.end(), 0);
    auto dist = [&](int i) { return i ? rivals_[size_t(i - 1)].car.distCm : v_.distCm; };
    std::stable_sort(order.begin(), order.end(), [&](int a, int b) { return dist(a) > dist(b); });
    place_ = int(std::find(order.begin(), order.end(), 0) - order.begin()) + 1;
}

// After a race and its replay: on to the next race of a Grand Prix, or back to the menus.
// The original's numbers for the modes ([0x1dbe520]); this port's pylon run is its free run's.
int Game::originalMode() const {
    static constexpr int kModeNumber[] = {0, 1, 2, 3, 3, 4, 5};
    return kModeNumber[mode_];
}

void Game::openPause() {
    const int mode = originalMode();
    pause_.open(mode, mode_ == kGrandPrix ? chances_ : 0, menus_.ready() ? menus_.raceSubtitle(mode, gp_, duel_, taClass_) : std::string());
    pause_.setLaps(laps(), lap_, lapLog_);
    pauseKeys_ = {};
}

// A frame of the pause, and what its answer asks of the race.
void Game::stepPause() {
    const Pause::Keys k{pauseKeys_.up, pauseKeys_.down, pauseKeys_.accept, pauseKeys_.start};
    pauseKeys_ = {};
    pause_.note = song_ > kSongCount ? "OFF" : kSongs[song_ ? song_ - 1 : kCourseSong[courseId_]].name;
    if (!display_.ready()) {  // nothing to choose from: as the old way, START leaves
        if (k.start || k.decide) state_ = resume_;
        return;
    }
    const Pause::Action a = pause_.step(k);
    if (pause_.se() >= 0) beep(Beep(pause_.se()));
    if (mode_ == kGrandPrix) chances_ = pause_.chances();
    if (pause_.startsTune()) {
        // F_25c998: all else stops, the end's tune (track 22) plays.
        audio_.voices.silence();
        audio_.music.setFade(1);
        if (audio_.music.file() != kGpOverTune.file) audio_.music.play(kGpOverTune.file, float(kGpOverTune.level) / 65536 * kMusicLevel);
    }
    switch (a) {
    case Pause::kNone: break;
    case Pause::kResume: state_ = resume_; break;
    case Pause::kSound:
        stepSong(1);
        if (resume_ == Race) playSong();
        break;
    case Pause::kRestart:
    case Pause::kRetry:
        gpResult_ = kGpRacing;
        resetRace();
        startDrive();
        break;
    case Pause::kGameOver:
        // F_25ce70 at 460 of its state 4: event 10 with no chance left, else 9.
        saved_.addEvent(chances_ == -1 ? 10 : 9, gp_ == 5 ? 2 : gp_ != 0, 5 * difficulty_ + gp_, 0);
        [[fallthrough]];
    case Pause::kQuit:
        // All but a Grand Prix go on to their own results (F_25ce70 leaves them the race given
        // up; a free run ends only here, F_2705a8).
        if (a == Pause::kQuit && mode_ != kGrandPrix && menus_.ready() && screen_ != kSetup) {
            keepResult(mode_ == kFreeRun);
            toResult();
            break;
        }
        // A Grand Prix's end goes back to choosing one (menu 27, 17).
        entries_.clear();
        rivals_.clear();
        gpResult_ = kGpRacing;
        toMenu();
        if (a == Pause::kGameOver) toGp();
        else if (menus_.ready() && screen_ != kSetup) toModes(kModes);
        break;
    }
}

void Game::afterRace() {
    if (watching_) { stopWatching(); return; }
    if (menus_.ready() && screen_ != kSetup) { toResult(); return; }
    // Without the original's menus: on to the next race of a Grand Prix, or back.
    if (mode_ == kGrandPrix && !entries_.empty() && gpResult_ == kGpNext) {
        ++gpAt_;
        introThenRace(gpRound(gp_, gpAt_).course, carId_, gpRound(gp_, gpAt_).time, true, [] {});
        return;
    }
    const bool gp = mode_ == kGrandPrix && !entries_.empty(), ending = gp && gpResult_ == kGpWon && saved_.gpProgress >= 5 && gp_ != 0;
    entries_.clear();
    rivals_.clear();
    toMenu(!ending);
    if (ending) toEnding();
    else if (gp) toGp();
}

// ---- The menus ----

void Game::startIntro() {
    toMenu(false);
    toIntro();
}

void Game::startEnding() {
    toMenu(false);
    toEnding();
}

void Game::toIntro() {
    leaveSequence();
    auto seq = std::make_unique<IntroSequence>();
    if (!seq->start(disc_, r_)) {
        toDifficulty();
        return;
    }
    intro_ = std::move(seq);
    toScreen(kIntro);
    audio_.music.play(kIntroTune.file, float(kIntroTune.level) / 65536 * kMusicLevel, false);
}

void Game::toEnding() {
    leaveSequence();
    auto seq = std::make_unique<EndingSequence>();
    if (!seq->start(disc_, r_)) {
        toMenu();
        toReport();
        return;
    }
    ending_ = std::move(seq);
    toScreen(kEnding);
    audio_.music.play(kEndingTune.file, float(kEndingTune.level) / 65536 * kMusicLevel, false);
}

void Game::leaveBoot(bool forMenus) {
    if (namcoLogo_) { namcoLogo_->stop(r_); namcoLogo_.reset(); }
    for (Voice& v : logoVoices_) audio_.voices.release(v);
    logoSound_.reset();
    // The opening used the renderer's course and car slots and cleared them: both are read again.
    if (opening_) { loader_.finish(); opening_->stop(r_, audio_.music); opening_.reset(); courseId_ = -1; model_ = -1; }
    if (title_) { title_->stop(r_, audio_.voices); title_.reset(); }
    // Kept through the boot for the title's return to the opening; in the 128 MB Vita heap the
    // menus' next course read (CONTINUE) runs out of memory with it.
    if (forMenus) openingData_.reset();
}

void Game::skipMenus() {
    loader_.finish();
    leaveBoot(true);
    leaveSequence();
    if (courseId_ < 0) select(0, 0);
    screen_ = kSetup;
    mode_ = kTimeAttack;
}

void Game::skipBoot() {
    loader_.finish();
    leaveBoot(true);
    leaveSequence();
    toMenu();
    toScreen(kTop);
}

void Game::startNamcoLogo() {
    loader_.finish();
    leaveBoot();
    leaveSequence();
    toMenu(false);
    audio_.music.play(-1, 0);
    screen_ = kNamcoLogo;
    screenFrame_ = 0;
    namcoLogo_ = std::make_unique<NamcoLogo>();
    if (!namcoLogo_->start(disc_, r_)) {
        startOpening();
        return;
    }
    auto sound = std::make_shared<Bank>();
    if (sound->load(disc_, kLogoBank) && sound->waves.size() >= 2) {
        logoSound_ = sound;
        logoVoices_[0] = audio_.voices.play(logoSound_, 0, kLogoPitch, 65535, 127, true);
        logoVoices_[1] = audio_.voices.play(logoSound_, 1, kLogoPitch, 65535, 0, true);
    }
    logoHeard_ = audio_.voices.mixed();
    // While the logo plays, the opening is read and decoded, then sent to the GPU.
    prepareOpening();
}

// Reads the opening on the loading thread; openingFrame() does the rest.
void Game::prepareOpening() {
    if (!openingData_) openingData_ = std::make_shared<OpeningData>();
    opening_ = std::make_unique<OpeningSequence>();
    // The renderer's course and cars become the opening's.
    courseId_ = -1;
    model_ = -1;
    OpeningSequence* o = opening_.get();
    std::shared_ptr<OpeningData> data = openingData_;
    loader_.add({[this, o, data] { return o->prepare(disc_, data); }, {}});
    loader_.poll();
}

// Each frame until the opening begins: a piece of it to the GPU. On the opening's own screen
// (black until then) it begins once all is there.
void Game::openingFrame() {
    if (!opening_ || opening_->begun()) return;
    if (!loader_.poll()) {
        // Unreadable: on to the title, as before.
        if (screen_ == kOpening) startTitle();
        return;
    }
    if (loader_.busy() || !opening_->prepared()) {
        if (!loader_.busy() && screen_ == kOpening) startTitle();
        return;
    }
    const bool logoGone = !namcoLogo_ || !namcoLogo_->spinning();
    if (logoGone && namcoLogo_) namcoLogo_->handOverDynamic();
    const bool all = opening_->upload(r_, logoGone);
    if (screen_ == kOpening && all && !opening_->begin(r_, audio_.music)) startTitle();
}

void Game::startOpening() {
    // A prepared opening is kept through leaving the logo.
    std::unique_ptr<OpeningSequence> ready = std::move(opening_);
    if (ready && namcoLogo_) namcoLogo_->handOverDynamic();
    leaveBoot();
    leaveSequence();
    toMenu(false);
    screen_ = kOpening;
    screenFrame_ = 0;
    if (ready) {
        opening_ = std::move(ready);
        courseId_ = -1;
        model_ = -1;
    } else {
        loader_.finish();
        prepareOpening();
    }
    openingFrame();
}

void Game::startTitle() {
    loader_.finish();
    leaveBoot();
    leaveSequence();
    toMenu(false);
    echo(kMenuEcho);  // F_299738, the title's start: the menus' narration is heard with it
    audio_.music.play(-1, 0);
    screen_ = kTitle;
    screenFrame_ = 0;
    title_ = std::make_unique<TitleScreen>();
    if (!title_->start(disc_, r_)) {
        title_.reset();
        leaveBoot(true);
        toMenu();
        toScreen(kTop);
    }
}

void Game::leaveSequence() {
    if (intro_) { intro_->stop(r_); intro_.reset(); }
    if (ending_) { ending_->stop(r_); ending_.reset(); }
}

void Game::sequenceFrame() {
    if (screen_ == kNamcoLogo && namcoLogo_) {
        openingFrame();
        // Like the opening, the logo keeps to what is heard: its sound.
        const uint64_t heard = audio_.voices.mixed() - logoHeard_;
        const int steps = heard > 0 ? std::clamp(int(heard * 60 / Mixer::kRate) - namcoLogo_->frame(), 0, 30) : 1;
        for (int i = 0; i < steps && !namcoLogo_->finished(); ++i) namcoLogo_->step();
        if (namcoLogo_->finished()) startOpening();
    } else if (screen_ == kOpening && opening_) {
        if (!opening_->begun()) {
            openingFrame();
            return;
        }
        // The picture keeps to the music, as on the PS2, where neither falls behind: frames
        // lost to a slow one are made up here, and a picture ahead of the music waits for it.
        // Until the music is heard (and if it never is) it goes a frame a step.
        const double heard = audio_.music.heard();
        const int steps = heard > 0 ? std::clamp(int(heard * 60) - opening_->frame(), 0, 30) : 1;
        for (int i = 0; i < steps && !opening_->finished(); ++i) opening_->step(false, r_);
        if (opening_->finished()) startTitle();
    } else if (screen_ == kIntro && intro_) {
        intro_->step(r_);
        if (intro_->finished()) {
            leaveSequence();
            audio_.music.play(kMenuTune.file, float(kMenuTune.level) / 65536 * kMusicLevel);
            toDifficulty();
        }
    } else if (screen_ == kEnding && ending_) {
        ending_->step(r_);
        if (ending_->frame() == 14100) audio_.music.play(-1, 0);
        if (ending_->finished()) {
            // F_281f58 again with the flag down: menu 20 (0x1e2f0b0 was left at 0).
            leaveSequence();
            audio_.music.play(kMenuTune.file, float(kMenuTune.level) / 65536 * kMusicLevel);
            toReport();
        }
    }
}

void Game::toScreen(Screen s) {
    screen_ = s;
    screenFrame_ = 0;
    if (s == kTop) figureMotion_ = figureClock_ % Figure::kMotions, figureFrame_ = 0;
}

void Game::toModes(Screen s) {
    toScreen(s);
    modeChoice_ = modeState_ = modeCounter_ = 0;
    modeFade_ = 128;
    modeRefused_ = modeRefusedFor_ = 0;
}

// What the original's two mode screens count each frame: SELECT GAME MODE's black lifts by
// 4 of 128 while it comes in, its picture held at the start; then the picture runs, every
// second frame one of its 60.
void Game::modesFrame() {
    ++menuFrame_;
    if (screen_ > kTitle) ++figureClock_;
    // The main menu's figure goes through its motions in turn (F_236538).
    if (screen_ == kTop && ++figureFrame_ >= menus_.figureFrames(figureMotion_)) {
        figureMotion_ = (figureMotion_ + 1) % Figure::kMotions;
        figureFrame_ = 0;
    }
    if (screen_ != kModes && screen_ != kRaceModes) return;
    if (modeRefusedFor_ > 0 && --modeRefusedFor_ == 0) modeRefused_ = 0;  // 0x1e2f058 from -210
    if (screen_ == kModes && modeState_ == 0) {
        modeFade_ -= 4;
        if (modeFade_ <= 0) modeState_ = 1;
        modeCounter_ = 0;
    }
    // A race mode taken: the black rises by 4 of 128 a frame over all of SELECT RACE MODE, from
    // the frame it is taken (F_25a210); the frame after it is whole, the next screen begins.
    if (screen_ == kRaceModes && modeState_ == 2) {
        if (modeOut_ == 128) {
            if (mode_ == kGrandPrix) toGp();
            else if (mode_ == kTimeAttack) toTaClass();
            else if (mode_ == kFreeRun) toCourses(true);
            else if (mode_ == kDuel) toDuel();
            else if (mode_ == kTrial || mode_ == kPacMan) {
                // F_283130 and F_283418 set the course themselves: SUNNY BEACH and PARK TOWN, by day.
                pendingCourse_ = mode_ == kTrial ? 0 : 2;
                pendingTime_ = 0;
                toCarSelect();
            } else toScreen(kSetup);
            return;
        }
        // Its name, said on the first frame of the black (F_2751a8: 470 + 2 * its message).
        if (modeOut_ == 0) se(550 + 2 * mode_);
        modeOut_ += 4;
    }
    if (modeCounter_ != 0x77) ++modeCounter_;
}

// Each race mode's screens (27-33, F_281f58 to F_283418) count their frames from SELECT RACE
// MODE, which ends any narration and holds the count at 0 (F_2751a8); at the mode's frame the
// narration is said, if the mode is still at its first choice (0x1e2f044's states before it).
// GRAND PRIX's first state is all of SELECT GRAND PRIX (F_281f58): its classes, its GP (where a
// game with STANDARD alone begins) and its rounds.
void Game::narrationFrame() {
    if (screen_ == kRaceModes) {
        stopVoice();
        voiceAt_ = 0;
        return;
    }
    if (voiceAt_ < 0 || state_ != Menu) return;
    struct Says { Mode mode; int frame, id; bool stop; };
    static const Says kSays[] = {
        {kGrandPrix, 60, 551, false}, {kDuel, 30, 553, true}, {kTimeAttack, 30, 555, true},
        {kFreeRun, 60, 559, true},    {kTrial, 60, 561, true}, {kPacMan, 20, 563, true},
    };
    ++voiceAt_;
    for (const Says& k : kSays) {
        if (k.mode != mode_ || voiceAt_ != k.frame) continue;
        const bool first = mode_ == kGrandPrix   ? screen_ == kGpSelect
                           : mode_ == kDuel      ? screen_ == kDuelSelect && dsState_ < 2
                           : mode_ == kTimeAttack ? screen_ == kTaClass && taState_ < 2
                           : mode_ == kFreeRun   ? screen_ == kPickCourse
                                                 : screen_ == kLoading || screen_ == kCarSelect;
        if (first) {
            if (k.stop) stopVoice();
            voice(k.id);
        }
    }
    if (voiceAt_ >= 60) voiceAt_ = -1;  // said, or not at all
}

void Game::toCourses(bool first) {
    toScreen(kPickCourse);
    pickState_ = pickPage_ = pickPageWas_ = pickCount_ = pickPageCount_ = 0;
    pickIn_ = pickFade_ = 0x80;
    pickOut_ = 0;
    pickKeys_ = {};
    pickChosen_ = false;
    if (first) pickAt_ = 0;
    pickWas_ = pickAt_;
}

// As the original's F_279800, before the screen is drawn: the black lifts by 4 of 0x80 a
// frame, the counts held; then up and down move the choice (F_24d868, round past the ends),
// or else, once the page has shown 18 frames, left and right turn it; the choice is taken or
// left only 18 frames after it moved, and the screen goes black again by 4 a frame. Then the
// drawing counts its frames.
void Game::coursesFrame() {
    if (screen_ != kPickCourse) return;
    const Input in = pickKeys_;
    pickKeys_ = {};
    const int n = int(pickList_.size());
    pickFade_ = 0;
    if (pickState_ == 0) {
        pickCount_ = pickPageCount_ = 18;
        pickIn_ -= 4;
        pickFade_ = pickIn_;
        if (pickIn_ == 0) { pickIn_ = 0x80; pickState_ = 1; }
    }
    if (pickState_ == 1) {
        if (pickCount_ >= 18 && n >= 2 && (in.down || in.up)) {
            pickWas_ = pickAt_;
            pickAt_ = in.down ? (pickAt_ == n - 1 ? 0 : pickAt_ + 1) : (pickAt_ == 0 ? n - 1 : pickAt_ - 1);
            pickCount_ = 0;
            beep(kMove);
        } else if (mode_ != kFreeRun && pickPageCount_ >= 18 && (in.right || in.left)) {
            pickPageWas_ = pickPage_;
            pickPage_ = in.right ? (pickPage_ == 3 ? 0 : pickPage_ + 1) : (pickPage_ == 0 ? 3 : pickPage_ - 1);
            pickPageCount_ = 0;
            beep(kPage);
        }
    }
    auto live = [&] { return pickCount_ >= 18 && pickState_ == 1; };
    if (pickState_ == 2 || (live() && (in.accept || in.start))) {
        if (pickState_ == 1) beep(kChoose);
        pickOut_ += 4;
        pickFade_ = pickOut_;
        pickState_ = 2;
        if (pickOut_ == 0x80) {
            pickOut_ = 0;
            pendingCourse_ = pickList_[size_t(pickAt_)] % 7;
            pickChosen_ = true;
            toTimeOfDay();
            return;
        }
    }
    if (pickState_ == 3 || (live() && in.back)) {
        if (pickState_ == 1) beep(kBack);
        pickOut_ += 4;
        pickFade_ = pickOut_;
        pickState_ = 3;
        if (pickOut_ == 0x80) {
            pickOut_ = 0;
            if (mode_ == kTimeAttack) {
                toTaClass();
                return;
            }
            // Back to SELECT RACE MODE, coming in again, at FREE RUN.
            toRaceMode(mode_);
            return;
        }
    }
    ++pickCount_;
    ++pickPageCount_;
}

// SELECT GRAND PRIX, from its start: the original's F_265800 with its black at the top.
void Game::toGp() {
    toScreen(kGpSelect);
    gpState_ = gpCount_ = gpMoved_ = gpOut_ = gpClass_ = 0;
    gpFadeState_ = 0;
    gpIn_ = 0x80;
    gpGoing_ = 0;
    gpKeys_ = {};
    gpView_ = {};
}

// As the original's F_265800, then the counting of F_262508 (its drawing is Menus::grandPrix):
// while the black lifts the classes are held at the first; once the rounds have been taken 60
// frames the black falls again, and the GP begins with the car.
void Game::gpFrame() {
    if (screen_ != kGpSelect) return;
    const Input in = gpKeys_;
    gpKeys_ = {};
    const bool accept = in.accept || in.start;
    Menus::GrandPrix& v = gpView_;
    v.fade = 0;
    if (gpFadeState_ == 0) {
        gpIn_ -= 4;
        v.fade = gpIn_;
        if (gpIn_ == 0) { gpIn_ = 0x80; gpFadeState_ = 1; }
        gpOut_ = gpClass_ = gpState_ = gpMoved_ = 0;
    }
    if (gpFadeState_ == 2 || gpOut_ == 60) {
        gpGoing_ += 4;
        v.fade = gpGoing_;
        gpFadeState_ = 2;
        if (gpGoing_ == 0x80) {
            gpGoing_ = 0;
            gpAt_ = 0;
            toCarSelect();
            return;
        }
    }
    const bool live = gpFadeState_ == 1;
    // F_262508: EXTRA's GP n is shut until n Grand Prix are won in turn (0x1e2b9be); the
    // classes after STANDARD number 0x1e2b9bf.
    auto locked = [&](int series) { return !gpPlayable(series + 1) || saved_.gpProgress < series + 1; };
    const int classes = std::clamp(int(saved_.gpClasses), 0, kGpClasses);
    v.classCount = -1;
    switch (gpState_) {
    case 0:
    case 1:
        // The classes; with none but STANDARD, its GP at once (as if taken at 160).
        if (gpState_ == 0 && classes == 0) {
            gpClass_ = 0;
            gpInfo_ = 6 + difficulty_;
            gpMoved_ = 18;
            gpState_ = 2;
            gpCount_ = 160;
            gpSeries_ = 0;
            goto standardGp;
        }
        v.view = 0;
        v.guide = 2;
        if (live && in.back) {
            beep(kBack);
            if (gpState_ == 0) {
                // Back to SELECT RACE MODE, at GRAND PRIX.
                toRaceMode(kGrandPrix);
                return;
            }
            gpState_ = gpCount_ = 0;
        }
        gpInfo_ = gpCount_ < 60 ? 1 : gpClass_ + 2;
        if (gpState_ == 1 || (gpCount_ >= 20 && live && accept)) {
            if (gpState_ == 0) { beep(kChoose); gpState_ = 1; gpCount_ = 100; }
            // Its GP, once "CLASS" is in, or at once when asked.
            if (gpCount_ == 160 || (gpCount_ != 100 && live && accept)) { gpMoved_ = 18; gpState_ = 2; gpCount_ = 160; gpSeries_ = 0; }
            v.classCount = gpCount_;
        }
        if (gpState_ == 0 && (in.up || in.down)) {
            gpClass_ = (gpClass_ + (in.down ? 1 : 0) + (in.up ? classes : 0)) % (classes + 1);
            gpMoved_ = 0;
            beep(kMove);
        }
        ++gpMoved_;
        if (gpCount_ != 80) ++gpCount_;
        break;
    case 2:
    case 3:
    standardGp:
        // The class's GP; EXTRA's message is said again once the series has turned or the
        // notice of one shut has been shown 120 frames.
        v.view = 2;
        v.guide = gpClass_ == 1 ? 2 : 12;
        // Each GP's message is the difficulty's (F_262508: 0x1e2b9bd + 6, 11 * series + it + 13).
        if (gpClass_ == 0) gpInfo_ = 6 + difficulty_;
        else if (gpClass_ == 1) { if (gpTimer_++ == 0) gpInfo_ = 11 * gpSeries_ + difficulty_ + 13; }
        else gpInfo_ = 50;
        if (gpState_ == 3 || (gpCount_ >= 181 && accept)) {
            const int gp = gpClass_ == 0 ? 0 : gpClass_ == 2 ? 5 : gpSeries_ + 1;
            if (gpState_ == 2 && gp == 4) openSecondEngines();
            // Its cars: none had of its grade (the original shuts such a GP until one is).
            const int off = gp == 0 ? 0 : gp == 4 ? 2 : 1;
            bool any = gp == 0;
            for (int i = 0; i < 6; ++i) any |= saved_.carState[i * 3 + off] >= 1;
            if ((gpClass_ == 1 && locked(gpSeries_)) || (gpState_ == 2 && !any)) {
                se(kRefused);
                gpInfo_ = 5;
                gpTimer_ = -120;
            } else {
                if (gpState_ == 2) {
                    gpCount_ = 300;
                    gp_ = gpClass_ == 0 ? 0 : gpClass_ == 2 ? 5 : gpSeries_ + 1;
                    gpState_ = 3;
                }
                if (gpCount_ == 400 || (accept && gpCount_ >= 321)) { gpCount_ = 400; gpState_ = 4; }
            }
        }
        if (live && in.back) {
            beep(kBack);
            gpCount_ = gpState_ = 0;
            // No classes to go back to: SELECT RACE MODE, at GRAND PRIX (F_24d790(26, 4)).
            if (classes == 0) {
                toRaceMode(kGrandPrix);
                return;
            }
        }
        ++gpMoved_;
        if (gpCount_ != 299) ++gpCount_;
        if (gpCount_ == 301) beep(kWhoosh);
        // EXTRA's series turn, round past the ends, once its GP is in.
        if (gpClass_ == 1 && gpState_ == 2 && gpCount_ >= 220) {
            if (in.down) { gpDir_ = 1; gpMoved_ = 0; gpTimer_ = 0; gpSeries_ = (gpSeries_ + 1) % 4; beep(kMove); }
            if (in.up) { gpMoved_ = 0; gpDir_ = -1; gpSeries_ = (gpSeries_ + 3) % 4; gpTimer_ = 0; beep(kMove); }
        }
        break;
    default: {
        // Its rounds. Down goes on to the next; each round's message is said once it is in.
        v.view = 4;
        v.guide = gp_ == 4 ? 12 : 18;
        if (gpOut_ > 0 || accept) {
            if (gpOut_ == 0) beep(kOpen);
            gpState_ = 5;
            ++gpOut_;
        }
        if (gpOut_ == 0 && in.back) { beep(kBack); gpCount_ = 160; gpState_ = 2; gpTimer_ = -1; }
        ++gpCount_;
        if (gpCount_ == 520) beep(kRound);
        if (gpCount_ >= 500)
            for (int k = 0; k < (gp_ == 4 ? 1 : 4); ++k) {
                const int at = gp_ == 4 ? (gpCount_ + 1120 < 1701 ? 0 : 1700) : Menus::roundPhase(gpCount_, k);
                if (at % 500 == 70 && k == 0 && gpState_ == 4) beep(kRound);
                if (at < 1581) continue;
                if (gpClass_ == 0) gpInfo_ = k + 9;
                else if (gpClass_ == 2) gpInfo_ = k + 51;
                else if (gpRow(gp_) == 6) {
                    // The seventh row's: its course (the reversed for GP 3) and time are written
                    // over the first event's bytes, where the message reads them (0x1e2dc40).
                    gpInfo_ = 11 * gpSeries_ + k + 20;
                    saved_.events[0].a = uint8_t(gpLate_[k].course + (gp_ == 3 ? 7 : 0));
                    saved_.events[0].b = uint8_t(gpLate_[k].time);
                } else gpInfo_ = 11 * gpSeries_ + k + 16;
            }
        if (in.down && gpCount_ % 500 < 421) gpCount_ = gpCount_ - gpCount_ % 500 + 420;
        break;
    }
    }
    v.count = gpCount_;
    v.moved = gpMoved_;
    v.out = gpOut_;
    v.cls = gpClass_;
    v.classes = classes;
    v.series = gpSeries_;
    v.dir = gpDir_;
    for (int k = 0; k < 4; ++k) v.locked[k] = locked(k);
    v.gp = gp_;
    v.row = gpRow(gp_);
    v.difficulty = difficulty_;
    v.frame = menuFrame_;
    v.info = gpInfo_;
}

void Game::toTaClass() {
    toScreen(kTaClass);
    taState_ = taCount_ = taMoved_ = taClass_ = 0;
    taIn_ = taFade_ = 0x80;
    taOut_ = 0;
    taInfo_ = 2;
    taClassChosen_ = false;
    taKeys_ = {};
}

// Time Attack's SELECT T.A. CLASS (F_2827f8 state 0, F_280840): fade in, choose among
// STANDARD / EXTRA / DUEL, then fade out to SELECT COURSE (or back to SELECT RACE MODE).
void Game::taClassFrame() {
    if (screen_ != kTaClass) return;
    const Input in = taKeys_;
    taKeys_ = {};
    const bool accept = in.accept || in.start;
    taFade_ = 0;
    if (taState_ == 0) {
        taIn_ -= 4;
        taFade_ = taIn_;
        if (taIn_ == 0x7c) {
            taMoved_ = 0;
            taClass_ = 0;
            taInfo_ = 2;
        }
        if (taIn_ == 0) {
            taIn_ = 0x80;
            taState_ = 1;
        }
    } else if (taState_ == 1) {
        if (in.up || in.down) {
            taClass_ = (taClass_ + (in.down ? 1 : kTaClasses - 1)) % kTaClasses;
            taMoved_ = 0;
            taInfo_ = taClass_ + 2;
            beep(kMove);
        }
        if (accept) {
            beep(kChoose);
            if (carList().empty()) se(kRefused);  // no car of the class had
            else taState_ = 2;
        } else if (in.back) {
            beep(kBack);
            toRaceMode(kTimeAttack);
            return;
        }
    } else {
        taOut_ += 4;
        taFade_ = taOut_;
        if (taOut_ == 0x80) {
            taOut_ = 0;
            taClassChosen_ = true;
            toCourses(true);
            return;
        }
    }
    ++taMoved_;
    if (taCount_ != 80) ++taCount_;
}

void Game::toTimeOfDay() {
    toScreen(kTimeOfDay);
    todState_ = todAt_ = todWas_ = 0;
    todCount_ = 20;
    todIn_ = todFade_ = 0x80;
    todOut_ = 0;
    todKeys_ = {};
}

// Free Run's SELECT Time of Day (F_279a90): fade in, move left/right over the course's
// available times of day, then fade out to SELECT Car Class (or back to SELECT COURSE).
// Time Attack has it too (this port's own, #73); its class is chosen already, so the car is next.
void Game::timeOfDayFrame() {
    if (screen_ != kTimeOfDay) return;
    const Input in = todKeys_;
    todKeys_ = {};
    const bool accept = in.accept || in.start;
    const uint8_t* row = disc_.table(0x304068 + uint32_t(36 * (pendingCourse_ % 7)));
    const int timeCount = row ? std::clamp(int(row[18]), 1, 3) : 1;
    todFade_ = 0;
    if (todState_ == 0) {
        todIn_ -= 4;
        todFade_ = todIn_;
        if (todIn_ == 0) {
            todIn_ = 0x80;
            todState_ = 1;
        }
    } else if (todState_ == 1) {
        if (todCount_ >= 20 && timeCount >= 2 && (in.left || in.right)) {
            todWas_ = todAt_;
            todAt_ = (todAt_ + (in.right ? 1 : timeCount - 1)) % timeCount;
            todCount_ = 0;
            beep(kMove);
        }
        if (todCount_ >= 20 && accept) {
            beep(kChoose);
            pendingTime_ = row ? row[19 + todAt_] : 0;
            todState_ = 2;
        } else if (todCount_ >= 20 && in.back) {
            beep(kBack);
            todState_ = 3;
        }
    } else {
        todOut_ += 4;
        todFade_ = todOut_;
        if (todOut_ == 0x80) {
            todOut_ = 0;
            if (todState_ == 3) toCourses(false);
            else if (mode_ == kTimeAttack) toCarSelect();
            else toCarClass();
            return;
        }
    }
    ++todCount_;
}

void Game::toCarClass() {
    toScreen(kCarClass);
    ccGarage_ = false;
    ccClasses_ = mode_ == kDuel ? 2 : kTaClasses;
    ccState_ = ccClass_ = ccWas_ = 0;
    ccCount_ = 20;
    ccIn_ = ccFade_ = 0x80;
    ccOut_ = 0;
    ccKeys_ = {};
}

// Free Run's SELECT Car Class (F_2806e8): fade in, move up/down over STANDARD / EXTRA / DUEL,
// then fade out to SELECT YOUR CAR (or back to SELECT Time of Day).
void Game::carClassFrame() {
    if (screen_ != kCarClass) return;
    const Input in = ccKeys_;
    ccKeys_ = {};
    const bool accept = in.accept || in.start;
    ccFade_ = 0;
    if (ccState_ == 0) {
        ccIn_ -= 4;
        ccFade_ = ccIn_;
        if (ccIn_ == 0x7c) {
            ccClass_ = ccWas_ = 0;
            ccCount_ = 20;
        }
        if (ccIn_ == 0) {
            ccIn_ = 0x80;
            ccState_ = 1;
        }
    } else if (ccState_ == 1) {
        if (ccCount_ >= 20 && (in.up || in.down)) {
            ccWas_ = ccClass_;
            ccClass_ = (ccClass_ + (in.down ? 1 : ccClasses_ - 1)) % ccClasses_;
            ccCount_ = 0;
            beep(kMove);
        }
        if (accept) {
            // A class of which the team has no car is refused (565), as the original leaves it out.
            bool any = false;
            if (ccGarage_) {
                for (int i = ccClass_ == 2 ? 18 : ccClass_; i < (ccClass_ == 2 ? kCarCount : 18); i += ccClass_ == 2 ? 1 : 3) any |= saved_.has(i);
            } else {
                int& c = mode_ == kDuel ? duelClass_ : freeClass_;
                const int was = c;
                c = ccClass_;
                any = !carList().empty();
                if (!any) c = was;
            }
            beep(kChoose);
            if (any) ccState_ = 2;
            else se(kRefused);
        } else if (in.back) {
            beep(kBack);
            ccState_ = 3;
        }
    } else {
        ccOut_ += 4;
        ccFade_ = ccOut_;
        if (ccOut_ == 0x80) {
            ccOut_ = 0;
            if (ccGarage_ && ccState_ == 2) toGarageView(Menus::kShowCar, ccClass_);
            else if (ccGarage_) toGarage();
            else if (ccState_ == 2) toCarSelect();
            else if (mode_ == kDuel) toDuel();
            else toTimeOfDay();
            return;
        }
    }
    ++ccCount_;
}

void Game::toDuel() {
    toScreen(kDuelSelect);
    dsList_.clear();
    for (int k = 0; k < kDuels; ++k)
        if (saved_.duelState[k] >= 2) dsList_.push_back(k);
    dsAt_ = dsWas_ = 0;
    dsState_ = 0;
    dsCount_ = 18;
    dsIn_ = dsFade_ = 0x80;
    dsOut_ = 0;
    dsKeys_ = {};
}

// DUEL's SELECT DUEL (F_27f8e8): black lifting by 4 a frame, the choice back at the first; up
// and down move it round past the ends once 18 frames have passed since it moved, as the
// choice is taken or left; then black again. A duel goes on to its SELECT Car Class (F_2806e8
// with two classes), the BATTLE ROYAL straight to SELECT YOUR CAR with the duel cars.
void Game::duelFrame() {
    if (screen_ != kDuelSelect) return;
    const Input in = dsKeys_;
    dsKeys_ = {};
    dsFade_ = 0;
    if (dsState_ == 0) {
        dsCount_ = 18;
        dsIn_ -= 4;
        dsFade_ = dsIn_;
        if (dsIn_ == 0x7c) dsAt_ = dsWas_ = 0;
        if (dsIn_ == 0) {
            dsIn_ = 0x80;
            dsState_ = 1;
        }
    } else if (dsState_ == 1) {
        if (dsCount_ >= 18 && dsList_.size() > 1 && (in.up || in.down)) {
            const int n = int(dsList_.size());
            dsWas_ = dsAt_;
            dsAt_ = (dsAt_ + (in.down ? 1 : n - 1)) % n;
            dsCount_ = 0;
            beep(kMove);
        }
        if (dsCount_ >= 18 && (in.accept || in.start)) {
            beep(kChoose);
            dsState_ = 2;
        } else if (dsCount_ >= 18 && in.back) {
            beep(kBack);
            dsState_ = 3;
        }
    } else {
        dsOut_ += 4;
        dsFade_ = dsOut_;
        if (dsOut_ == 0x80) {
            dsOut_ = 0;
            if (dsState_ == 3 || dsList_.empty()) {
                toRaceMode(kDuel);
                return;
            }
            duel_ = dsList_[size_t(dsAt_)];
            const uint8_t* row = disc_.table(kDuelCourses + uint32_t(8 * duel_));
            pendingCourse_ = row ? int(u32(row)) % 7 : 0;
            pendingTime_ = row ? int(u32(row + 4)) : 0;
            if (duel_ == 4) toCarSelect();
            else toCarClass();
            return;
        }
    }
    ++dsCount_;
}

void Game::raceCourse(int& course, int& time) const {
    if (mode_ == kGrandPrix) {
        course = gpRound(gp_, 0).course;
        time = gpRound(gp_, 0).time;
    } else {
        course = pendingCourse_;
        time = mode_ == kTimeAttack || mode_ == kFreeRun || mode_ == kDuel || mode_ == kTrial || mode_ == kPacMan ? pendingTime_ : -1;
    }
}

// As the race would have it: in the paint chosen, with the course's paints.
void Game::readShowroomCar(int item) {
    const Look look = lookOf(carItems_[size_t(item)].carId[0]);
    auto c = std::make_shared<Car>();
    auto ok = std::make_shared<bool>(false);
    loader_.add({[=] { *ok = c->load(disc_, look.model, look.livery, look.rims, 0, line_, look.colours.data(), look.number); return true; },
                 [=] {
                     if (!*ok || item >= int(showroomCars_.size())) return true;  // without it, no car stands there
                     ShowroomCar& s = showroomCars_[size_t(item)];
                     r_.setCar(*c, kShowroomSlot + item);
                     s.wheelY = f32(&c->info[0x60]) - c->wheelPos[0].y;
                     s.midZ = (f32(&c->info[0x28]) + f32(&c->info[0x48])) * 0.5f;
                     strip(*c);
                     s.car = std::move(*c);
                     s.look = look;
                     return true;
                 }});
}

// Before the screen comes in, NOW LOADING while all it shows is read: its room, the course
// the car is chosen for (whose paints the cars wear), each car and its engines.
// F_2693e0's list, by what the team has (0x1e2ba08): a Grand Prix's standard cars are all
// there, its others once had at all (state 1); elsewhere only those had everywhere (2).
// F_262248 for the GP of the EXTRA series' second engines: each EXTRA car with which a Grand
// Prix was won (state 2) brings its second engine, if not had, to the Grand Prix (state 1).
void Game::openSecondEngines() {
    for (int i = 0; i < 6; ++i)
        if (saved_.carState[i * 3 + 1] == 2 && saved_.carState[i * 3 + 2] == 0) saved_.carState[i * 3 + 2] = 1;
}

bool Game::hasCar(int off) const {
    for (int i = 0; i < 6; ++i)
        if (saved_.has(i * 3 + off)) return true;
    return false;
}

std::vector<Game::ShowroomItem> Game::carList() const {
    std::vector<ShowroomItem> l;
    auto at = [&](int car, int least) { return saved_.carState[car] >= least; };
    auto standard = [&](int off, int least) {
        for (int i = 0; i < 6; ++i)
            if (at(i * 3 + off, least)) l.push_back({{i * 3 + off, 0}, 1});
    };
    auto special = [&] {
        for (int i = 18; i < kCarCount; ++i)
            if (at(i, 2)) l.push_back({{i, 0}, 1});
    };
    // Time Attack and Free Run: an EXTRA car with its engines had, the second once had too.
    auto both = [&] {
        for (int i = 0; i < 6; ++i)
            if (at(i * 3 + 1, 2)) l.push_back({{i * 3 + 1, i * 3 + 2}, at(i * 3 + 2, 2) ? 2 : 1});
    };
    if (mode_ == kGrandPrix) {
        if (gpClass_ == 0) standard(0, 0);
        else standard(gp_ == 4 ? 2 : 1, 1);
    } else if (mode_ == kTimeAttack || mode_ == kFreeRun) {
        const int cls = mode_ == kTimeAttack ? taClass_ : freeClass_;
        if (cls == 0) standard(0, 2);
        else if (cls == 1) both();
        else special();
    } else if (mode_ == kPacMan) {
        l.push_back({{22, 0}, 1});  // F_2693e0: mode 5 has PAC-MAN alone
    } else if (mode_ == kTrial || (mode_ == kDuel && duel_ < 4)) {
        // A duel's standard cars, or (as a 99 Trial's) the EXTRA ones with their first engine.
        standard(mode_ == kDuel && duelClass_ == 0 ? 0 : 1, 2);
    } else if (mode_ == kDuel) {
        special();  // the BATTLE ROYAL's
    } else {
        standard(0, 2);
        both();
        special();
    }
    return l;
}

void Game::toCarSelect() {
    if (!menus_.ready()) { toScreen(kSetup); return; }
    const uint8_t* entries = disc_.table(0x303848);
    const uint8_t* engines = disc_.table(0x303b88);
    if (!entries || !engines) { toScreen(kSetup); return; }

    carItems_ = carList();
    if (carItems_.empty()) { se(kRefused); toModes(kRaceModes); return; }  // none had
    loader_.finish();
    r_.clearCars(1);
    r_.clearEngines();
    showroomCars_.assign(carItems_.size(), {});

    if (!showroomLoaded_)
        loader_.add({[this] { return showroom_.load(disc_); }, [this] {
                         r_.setShowroom(showroom_);
                         showroomLoaded_ = true;
                         return true;
                     }});
    int course = 0, time = 0;
    raceCourse(course, time);
    loadCourseStep(course, time);
    for (int i = 0; i < int(carItems_.size()); ++i) readShowroomCar(i);
    for (int i = 0; i < int(carItems_.size()); ++i)
        for (int e = 0; e < carItems_[size_t(i)].engines; ++e) {
            // The engine's first byte names its model: the four ghosts share one.
            const int engine = engines[size_t(u16(entries + uint32_t(carItems_[size_t(i)].carId[e]) * 12 + 2)) * 46];
            auto part = std::make_shared<Car::Part>();
            auto tex = std::make_shared<Page>();
            auto ok = std::make_shared<bool>(false);
            loader_.add({[=] { *ok = Car::loadEngine(disc_, engine, *part, *tex); return true; },
                         [=] { if (*ok) r_.setEngine(*part, *tex, i * 2 + e); return true; }});
        }
    // F_2693e0, on the black's first frame, before its loading: the music stops, the narration
    // ends, and sounds 650 and 700 (banks 987 and 989) play a side each through F_29fb80, as
    // the logo's do; 0x1e2f060 counts from 0.
    audio_.music.play(-1, 0);
    stopVoice();
    for (int k = 0; k < 2; ++k) {
        audio_.voices.release(showroomSound_[k]);
        if (showroomBanks_[k]) showroomSound_[k] = audio_.voices.play(showroomBanks_[k], 0, kLogoPitch, 65535, k ? 0 : 127, true);
    }
    showroomCount_ = 0;
    showroomOn_ = true;
    toLoading([this] { startCarSelect(); });
}

// F_2693e0 at the end of each frame, F_266440 (the course intro) at the start of its: the
// count rises, and at the recording's end what was held of the car select's tune is heard.
void Game::showroomFrame() {
    if (!showroomOn_ || (screen_ != kLoading && screen_ != kCarSelect && screen_ != kCourseIntro)) return;
    if (showroomCount_ < 0x7ffffffe) ++showroomCount_;
    if (showroomCount_ == kShowroomFrames && audio_.music.file() == kCarTune.file) audio_.music.start();
}

void Game::stopShowroom() {
    for (Voice& v : showroomSound_) audio_.voices.release(v);
    showroomOn_ = false;
}

void Game::startCarSelect() {
    csAt_ = 0;
    csEngAt_ = 0;
    for (int i = 0; i < int(carItems_.size()); ++i)
        for (int e = 0; e < carItems_[size_t(i)].engines; ++e)
            if (carItems_[size_t(i)].carId[e] == carId_) { csAt_ = i; csEngAt_ = 0; }

    csPhase_ = 0;
    csCount_ = 0;
    csConfirmCount_ = 0;
    csTransAnim_ = manual_ ? 16 : 0;
    csFadeState_ = kCsIntro;
    csFade_ = 128;
    csSceneFade_ = 128;
    csOut_ = 0;
    csInfo_ = 63;
    csGuide_ = 1;
    csCamZ_ = float(csAt_) * 200.f - 1800.f;
    csCamPitch_ = -kPi * 0.5f;
    csCamDistOff_ = -73.6f;
    csKeys_ = {};
    toScreen(kCarSelect);
    // F_2693e0 state 6, its loading done: the tune (5) is made ready but held while the
    // recording plays (F_2a0838 with 1). Past the recording's end (state 7 with the flag set
    // at 984), F_2a0838 with 0: heard at once.
    if (audio_.music.file() != kCarTune.file)
        audio_.music.play(kCarTune.file, float(kCarTune.level) / 65536 * kMusicLevel, true, 0, showroomCount_ < kShowroomFrames);
}

void Game::carSelectFrame() {
    if (screen_ != kCarSelect || carItems_.empty()) return;
    loader_.poll();  // the cars in another paint; one that cannot be read is not shown
    const Input in = csKeys_;
    csKeys_ = {};
    const bool accept = in.accept || in.start;
    const int n = int(carItems_.size());
    const uint8_t* entries = disc_.table(0x303848);
    const uint8_t* engines = disc_.table(0x303b88);
    if (!entries || !engines) return;

    auto entryBody = [&](int e) { return int(u16(entries + uint32_t(e) * 12)); };
    auto entryEngine = [&](int e) { return int(u16(entries + uint32_t(e) * 12 + 2)); };

    // Confirm transitions and fades.
    if (csFadeState_ == kCsFadeBack) {
        csOut_ += 4;
        csFade_ = csOut_;
        if (csOut_ >= 128) {
            loader_.finish();
            r_.clearCars(1);
            r_.clearEngines();
            showroomCars_.clear();
            if (mode_ == kGrandPrix) toGp();
            else if (mode_ == kFreeRun || (mode_ == kDuel && duel_ < 4)) toCarClass();
            else if (mode_ == kDuel) toDuel();
            else if (mode_ == kTrial || mode_ == kPacMan) {
                toRaceMode(mode_);
            } else toTimeOfDay();
        }
        return;
    }
    if (csFadeState_ == kCsFadeRace) {
        ++csCount_;
        ++csOut_;
        csCamDistOff_ = ease(csOut_, 120, 150.f) - 32.f;
        csFade_ = csOut_ <= 60 ? csOut_ * 127 / 60 : 128;
        if (csOut_ >= 80) {
            const int chosen = carItems_[size_t(csAt_)].carId[csEngAt_];
            // F_2693e0: the car chosen, and whether a win with it may yet give it (0x1e2ba2b/c).
            saved_.newCar = chosen;
            saved_.newCarFlag = saved_.carState[chosen] < 2 ? 0 : -1;
            csFadeState_ = kCsLive;
            csOut_ = 0;
            // The car shown is the one raced, when it is in the paint chosen; the others go.
            loader_.cancel();
            const ShowroomCar& shown = showroomCars_[size_t(csAt_)];
            if (shown.look == lookOf(chosen)) {
                r_.moveCar(kShowroomSlot + csAt_, 0);
                car_ = std::move(showroomCars_[size_t(csAt_)].car);
                model_ = shown.look.model;
                look_ = shown.look;
            }
            r_.clearCars(1);
            r_.clearEngines();
            showroomCars_.clear();
            int course = 0, time = 0;
            raceCourse(course, time);
            if (mode_ == kGrandPrix || mode_ == kDuel || mode_ == kTrial || mode_ == kPacMan) {
                if (mode_ == kGrandPrix) {
                    gpAt_ = 0;
                    chances_ = 3;  // F_281f58
                    gpLaps_ = gpLapTable_[gp_];
                }
                introThenRace(course, chosen, time, true, [this] { keep(); });
            } else {
                entries_.clear();
                introThenRace(course, chosen, time, false, [this] { keep(); });
            }
        }
        return;
    }

    const int curEntry = carItems_[size_t(csAt_)].carId[csEngAt_];
    const int curBody = entryBody(curEntry);
    const int curEngine = entryEngine(curEntry);

    if (csFadeState_ == kCsFadeConfirm) {
        ++csCount_;
        csOut_ += 4;
        csFade_ = csOut_;
        if (csOut_ >= 128) {
            csPhase_ = 3;
            csConfirmCount_ = 0;
            csCamPitch_ = -0.2f;
            csCamDistOff_ = -32.f;
            csCamZ_ = float(csAt_) * 200.f - 1800.f;
            csInfo_ = 65;
            csGuide_ = 12;
            csFadeState_ = kCsConfirmIn;
            csOut_ = 128;
        }
        return;
    }
    if (csFadeState_ == kCsFadeTrans) {
        ++csCount_;
        csOut_ += 4;
        csFade_ = csOut_;
        if (csOut_ >= 128) {
            csPhase_ = 2;
            csCamPitch_ = -0.2458f;
            csCamDistOff_ = 12.4f;
            csFadeState_ = kCsTransIn;
            csOut_ = 128;
        }
        return;
    }

    if (csPhase_ == 3) {
        ++csCount_;
        csCamDistOff_ = -32.f;
        csInfo_ = 65;
        csGuide_ = 12;
        if (csFadeState_ == kCsConfirmIn) {
            csOut_ -= 4;
            csFade_ = std::max(0, csOut_);
            if (csOut_ <= 0) csFadeState_ = kCsConfirmLive;
        } else if (csFadeState_ == kCsConfirmLive) {
            if (accept) { beep(kChoose); csFadeState_ = kCsFadeRace; csOut_ = 0; }
            else if (in.back) { beep(kBack); csFadeState_ = kCsFadeTrans; csOut_ = 0; }
        }
        return;
    }

    // Phases 0..2: intro & main showroom.
    ++csCount_;
    if (csFadeState_ == kCsIntro) {
        csFade_ = csCount_ < 60 ? (60 - csCount_) * 127 / 60 : 0;
        if (csCount_ >= 60) { csFadeState_ = kCsLive; csFade_ = 0; }
    } else if (csFadeState_ == kCsTransIn) {
        csOut_ -= 4;
        csFade_ = std::max(0, csOut_);
        if (csOut_ <= 0) { csFadeState_ = kCsLive; csFade_ = 0; }
    }
    if (csCount_ < 90) csSceneFade_ = 128;
    else if (csSceneFade_ > 0) csSceneFade_ = std::max(0, csSceneFade_ - 4);

    if (csCount_ < 90) {
        csCamPitch_ = -kPi * 0.5f;
        csCamDistOff_ = -73.6f;
    } else if (csCount_ < 180) {
        csCamDistOff_ = ease(csCount_ - 90, 70, 86.f) - 73.6f;
        csCamPitch_ = ease(csCount_ - 90, 70, 1.565f) - kPi * 0.5f - ease(csCount_ - 160, 20, 0.03f);
    } else if (csCount_ < 810) {
        csCamPitch_ = 1.565f - kPi * 0.5f - 0.03f - ease(csCount_ - 270, 540, 0.21f);
    }

    const float goalZ = csPhase_ == 0 ? float(csAt_) * 200.f - 1800.f : float(csAt_ + csEngAt_) * 200.f - 1800.f;
    csCamZ_ += (goalZ - csCamZ_) / (csCount_ < 270 ? 20.f : 8.f);

    if (csPhase_ == 0) {
        csInfo_ = csCount_ < 270 ? 63 : curBody + 1;
        csGuide_ = 1;
        if (csFadeState_ == kCsLive && csCount_ >= 270) {
            if (in.left && csAt_ > 0) { --csAt_; beep(kTick); }
            else if (in.right && csAt_ + 1 < n) { ++csAt_; beep(kTick); }
            if (in.next) {
                // Each car again in the next pattern, the nearest first; until then, as it was.
                saved_.design.pattern = (saved_.design.pattern + 1) % Car::kVariants;
                loader_.cancel();
                for (int d = 0; d < n; ++d) {
                    if (csAt_ - d >= 0) readShowroomCar(csAt_ - d);
                    if (d && csAt_ + d < n) readShowroomCar(csAt_ + d);
                }
                beep(kMove);
            }
            if (accept) {
                csEngAt_ = 0;
                csPhase_ = 1;
                beep(kChoose);
            } else if (in.back) {
                beep(kBack);
                // F_2693e0 as back is taken: the recording ends (F_29fc78) and the menus' tune (4)
                // comes back, unless it plays.
                stopShowroom();
                if (audio_.music.file() != kMenuTune.file) audio_.music.play(kMenuTune.file, float(kMenuTune.level) / 65536 * kMusicLevel);
                csFadeState_ = kCsFadeBack;
                csOut_ = 0;
            }
        }
    } else if (csPhase_ == 1) {
        const int ne = carItems_[size_t(csAt_)].engines;
        csInfo_ = curEntry + 22;
        csGuide_ = ne >= 2 ? 1 : 12;
        if (csFadeState_ == kCsLive) {
            if (ne >= 2 && in.left && csEngAt_ > 0) { --csEngAt_; beep(kTick); }
            else if (ne >= 2 && in.right && csEngAt_ + 1 < ne) { ++csEngAt_; beep(kTick); }
            if (accept) { csTransAnim_ = manual_ ? 16 : 0; csPhase_ = 2; beep(kChoose); }
            else if (in.back) { csPhase_ = 0; beep(kBack); }
        }
    } else if (csPhase_ == 2) {
        const int transType = int(int8_t(engines[size_t(curEngine) * 46 + 36]));
        csInfo_ = transType * 2 + 49 + (manual_ ? 1 : 0);
        csGuide_ = 2;
        if (csFadeState_ == kCsLive) {
            if (in.up && manual_) { manual_ = false; beep(kMove); }
            else if (in.down && !manual_) { manual_ = true; beep(kMove); }
            if (accept) { beep(kChoose); csFadeState_ = kCsFadeConfirm; csOut_ = 0; }
            else if (in.back) { csPhase_ = 1; beep(kBack); }
        }
        if (manual_ && csTransAnim_ < 16) ++csTransAnim_;
        else if (!manual_ && csTransAnim_ > 0) --csTransAnim_;
    }
}

// SELECT RACE MODE's choices (F_2751a8, 0x1e2b9e0): GRAND PRIX, TIME ATTACK and FREE RUN from
// the first, the others once open; never the PYLON CHALLENGE, which nothing opens.
std::vector<Game::Mode> Game::raceModes() const {
    std::vector<Mode> m{kGrandPrix};
    if (saved_.duelsOpen()) m.push_back(kDuel);
    m.push_back(kTimeAttack);
    m.push_back(kFreeRun);
    if (saved_.trialOpen) m.push_back(kTrial);
    if (saved_.pacOpen) m.push_back(kPacMan);
    m.push_back(kModeExit);
    return m;
}

Game::Mode Game::raceMode() const {
    const std::vector<Mode> m = raceModes();
    return m[std::min(size_t(modeChoice_), m.size() - 1)];
}

// SELECT RACE MODE coming in again, at `mode` (at the first if it is not offered).
void Game::toRaceMode(Mode mode) {
    toModes(kRaceModes);
    const std::vector<Mode> m = raceModes();
    const auto at = std::find(m.begin(), m.end(), mode);
    if (at != m.end()) modeChoice_ = int(at - m.begin());
}

void Game::notice(uint32_t words, Screen after) {
    notice_ = words;
    after_ = after;
    toScreen(kMessage);
}

void Game::menu(const Input& in) {
    auto move = [&](int& at, int count) {
        const int to = (at + (in.down ? 1 : 0) + (in.up ? count - 1 : 0)) % count;
        if (to != at) { at = to; beep(kMove); }
    };
    const bool ok = in.accept || in.start;
    switch (screen_) {
    case kNamcoLogo:
        if (ok && namcoLogo_ && namcoLogo_->frame() >= 15) startOpening();
        break;
    case kOpening:
        if (ok && opening_ && opening_->frame() >= 15) startTitle();
        break;
    case kTitle:
        // F_24efc0 state 1: only START leaves, with the decide sound, after a fade out.
        if (title_) {
            const bool was = title_->startedLeaving();
            title_->step(in.start, audio_.voices);
            if (!was && title_->startedLeaving()) beep(kChoose);
            if (title_->accepted()) {
                leaveBoot(true);
                toMenu();
                toScreen(kTop);
            } else if (title_->timedOut()) {
                startOpening();
            }
        }
        break;
    case kTop: {
        move(topChoice_, Menus::kTopItems);
        if (!ok) break;
        const bool on[Menus::kTopItems] = {true, teamReady_, false, !savePath_.empty(), true};
        if (!on[topChoice_]) { beep(kChoose); se(kRefused); break; }
        beep(kChoose);
        if (topChoice_ == Menus::kNewEntry) { menus_.resetPanel(); toIntro(); }
        // Both go to the STATUS REPORT (screen 20, state 3), as the original's table 0x329d80 and
        // F_2af5e8's success do.
        else if (topChoice_ == Menus::kContinue) { restore(); menus_.resetPanel(); toReport(); }
        else if (topChoice_ == Menus::kLoad) { menus_.resetPanel(); toSaveFiles(true, kTop, kReport); }
        else { optionsFrom_ = kTop; toOptions(0); }
        break;
    }
    case kIntro:
        if (in.start) {
            leaveSequence();
            audio_.music.play(kMenuTune.file, float(kMenuTune.level) / 65536 * kMusicLevel);
            toDifficulty();
        }
        break;
    case kEnding:
        if (in.start) {  // cut short, it goes where its end does: the STATUS REPORT
            leaveSequence();
            audio_.music.play(kMenuTune.file, float(kMenuTune.level) / 65536 * kMusicLevel);
            toReport();
        }
        break;
    case kModes:
        if (modeState_ != 1) break;
        if (modeCounter_ >= 20 && (in.left || in.right)) {
            modeChoice_ = (modeChoice_ + (in.right ? 1 : kFactory_ - 1)) % kFactory_;
            modeCounter_ = 0;
            beep(kMove);
        }
        if (ok && modeChoice_ == kSave && savePath_.empty()) beep(kChoose), se(kRefused);
        else if (ok) {
            beep(kChoose);
            if (modeChoice_ == kRace) toModes(kRaceModes);
            else if (modeChoice_ == kOption) { optionsFrom_ = kModes; toOptions(0); }
            else if (modeChoice_ == kSave) toSaveFiles(false, kModes, kModes);
            else if (modeChoice_ == kDesign) toDesign();
            else if (modeChoice_ == kGarage) toGarage();
            else if (modeChoice_ == kRecord) toRecord();
            else toScreen(kTop);
        } else if (in.back) {
            beep(kBack);
            if (modeChoice_ != kFactoryExit) { modeChoice_ = kFactoryExit; modeCounter_ = 0; }
            else toScreen(kTop);
        }
        break;
    case kRaceModes: {
        const int items = int(raceModes().size());
        if (modeState_ == 0 && modeCounter_ >= 20) modeState_ = 1;
        if (modeState_ != 1) break;
        if (modeCounter_ >= 20 && (in.left || in.right)) {
            modeChoice_ = (modeChoice_ + (in.right ? 1 : items - 1)) % items;
            modeCounter_ = 0;
            modeRefused_ = modeRefusedFor_ = 0;
            beep(kMove);
        }
        const Mode m = raceMode();
        // EXIT goes back to SELECT GAME MODE as it is, at RACE, without coming in again.
        auto leave = [&] { toModes(kModes); modeState_ = 1; };
        if (ok && m == kModeExit) { beep(kChoose); leave(); }
        else if (ok && m == kGrandPrix && !gpRead_) { se(kRefused); beep(kChoose); }
        // F_2751a8: TIME ATTACK and FREE RUN want a standard car had everywhere (a Grand Prix won
        // with it), the 99 TRIAL an EXTRA one; else 565 and the message saying so (39, 49).
        else if (ok && !hasCar(0) && (m == kTimeAttack || m == kFreeRun)) { se(kRefused); beep(kChoose); modeRefused_ = 39; modeRefusedFor_ = 210; }
        else if (ok && m == kTrial && !hasCar(1)) { se(kRefused); beep(kChoose); modeRefused_ = 49; modeRefusedFor_ = 210; }
        else if (ok) { beep(kChoose); mode_ = m; modeState_ = 2; modeOut_ = 0; }
        else if (in.back) {
            beep(kBack);
            if (m != kModeExit) { modeChoice_ = items - 1; modeCounter_ = 0; }
            else leave();
        }
        break;
    }
    case kMessage:
        if (ok || in.back) { beep(kBack); toScreen(after_); }
        break;
    case kGpSelect:
    case kTaClass:
    case kPickCourse:
    case kTimeOfDay:
    case kCarClass:
    case kDuelSelect:
    case kCarSelect:
    case kCourseIntro:
    case kDifficulty:
    case kSaveAsk:
    case kSaveFiles:
    case kEntry:
    case kWelcome:
    case kReport:
    case kFmTime:
    case kOptions:
    case kGarageList:
    case kGarageView:
    case kRecordView:
    case kDesignList:
    case kPaintShop:
    case kNumberEntry:
    case kAward:
    case kResult:
    case kReplays:
    case kPresent:
        // Taken by its frame.
        for (Input* k : {&pickKeys_, &gpKeys_, &taKeys_, &todKeys_, &ccKeys_, &dsKeys_, &csKeys_, &ciKeys_, &nkKeys_, &fmKeys_, &opKeys_}) {
            k->accept |= in.accept, k->start |= in.start, k->back |= in.back;
            k->up |= in.up, k->down |= in.down, k->left |= in.left, k->right |= in.right;
            k->next |= in.next;
        }
        if (in.key >= 0) opKeys_.key = in.key;
        nkKeys_.heldLeft = in.heldLeft, nkKeys_.heldRight = in.heldRight;
        nkKeys_.heldUp = in.heldUp, nkKeys_.heldDown = in.heldDown;
        nkKeys_.nearer = in.nearer, nkKeys_.farther = in.farther, nkKeys_.raise = in.raise, nkKeys_.lower = in.lower;
        break;
    case kLoading:
        break;  // nothing is taken while the disc is read
    case kSetup: {
        if (saveFailed_) { saveFailed_ = false; notice(kSaveFailed, kSetup); break; }
        // A Grand Prix's courses are its own; a time attack's was chosen before.
        const bool gp = mode_ == kGrandPrix, fixed = gp || (mode_ == kTimeAttack && pickChosen_);
        int c = fixed ? courseId_ : courseId_ + (in.right ? 1 : 0) - (in.left ? 1 : 0), k = carId_ + (in.down ? 1 : 0) - (in.up ? 1 : 0);
        if (in.next) saved_.design.pattern = (saved_.design.pattern + 1) % Car::kVariants;
        if (c != courseId_ || k != carId_ || in.next) { select(c, k); beep(kMove); }
        if (in.gearbox) { v_.engine.manual = manual_ = !manual_; beep(kMove); }
        if (in.back && menus_.ready()) {
            beep(kBack);
            if (gp) toGp();
            else if (mode_ == kTimeAttack) toCourses(false);
            else toModes(kRaceModes);
        }
        else if (ok && gp) { beep(kChoose); if (!startGp()) { toMenu(); notice(kDataError, kSetup); } }
        else if (ok) { beep(kChoose); startDrive(); }
        break;
    }
    }
}

// The next song open.
void Game::stepSong(int by) {
    do song_ = (song_ + by + kSongCount + 2) % (kSongCount + 2);
    while (!songOpen());
}

bool Game::songOpen() const { return song_ < 1 || song_ > kSongCount || songNumber(song_) <= saved_.songsOpen; }

// The course intro's choice: off, by chance (till then the course's own), or a song.
void Game::introSong() { song_ = ciBgm_ == 0 ? kSongCount + 1 : ciBgm_ == 1 ? 1 + kCourseSong[ciCourse_] : songNumber(ciBgm_ - 1); }

std::string Game::songName() const {
    return song_ > kSongCount ? "OFF" : song_ ? kSongs[song_ - 1].name : std::string("AUTO");
}

// The team as the menus show it.
Menus::Team Game::team() const {
    Menus::Team t{name_, saved_.design.number, uint32_t(std::max(0, int(saved_.metres))), {}};
    // F_274638: a stripe for each colour the pattern shows, each 30 brighter.
    static const int kStripe[3][3] = {{0, 1, 0}, {0, 0, 1}, {0, 1, 2}};
    const TeamDesign& d = saved_.design;
    for (int k = 0; k < 3; ++k) {
        const uint8_t* c = d.colours[d.set][kStripe[d.pattern][k]];
        t.stripes[k] = uint32_t(uint8_t(c[0] + 30)) << 24 | uint32_t(uint8_t(c[1] + 30)) << 16 | uint32_t(uint8_t(c[2] + 30)) << 8 | 0x80;
    }
    return t;
}

void Game::menuHud() {
    {
        Menus::InfoData d;
        d.team = name_;
        d.metres = uint32_t(std::max(0, int(saved_.metres)));
        d.chances = chances_;
        d.car = saved_.design.number;
        d.event = screen_ == kReport ? rpEvent_ : screen_ == kGpSelect ? 1 : 0;  // the GP select reads 0x1e2dc40
        d.events = &saved_.events[0].a;
        d.eventBytes = int(sizeof saved_.events);
        menus_.infoData(d);
    }
    switch (screen_) {
    case kFmTime:
    case kOptions:
        drawOptions();
        break;
    case kGarageList:
    case kDesignList:
        list_.frame = menuFrame_;
        list_.fade = fa_.fade;
        menus_.factoryList(list_);
        break;
    case kGarageView: {
        const int id = showing_.empty() ? 0 : showing_[size_t(showAt_)];
        const uint8_t* e = disc_.table(0x303848 + uint32_t(12 * id));
        const int info = show_ == Menus::kShowCar ? (e ? int(u16(e)) : 0) + 12 : show_ == Menus::kShowEngine ? id + 35
                       : show_ == Menus::kShowTrophy ? id + 8 * difficulty_ + 65 : id + 89;
        menus_.garageView(show_, showing_.size() < 2, fa_.fade, info);
        if (garageDemo_) menus_.loadingText(garageDemoCount_);  // F_27ac28 states 20, 24, 25
        break;
    }
    case kRecordView:
        rec_.frame = menuFrame_;
        rec_.fade = fa_.fade;
        menus_.record(rec_, saved_, name_);
        break;
    case kPaintShop:
        ds_.frame = menuFrame_;
        ds_.fade = fa_.fade;
        ds_.design = saved_.design;
        menus_.design(ds_);
        break;
    case kAward:
        aw_.subtitle = awSubtitle_;
        aw_.fade = fa_.fade;
        menus_.award(aw_);
        break;
    case kReplays:
        rv_.fade = fa_.fade;
        menus_.replays(rv_);
        break;
    case kResult:
        resultHud();
        break;
    case kNumberEntry:
        num_.frame = menuFrame_;
        num_.fade = fa_.fade;
        menus_.number(num_);
        break;
    case kTop:
        menus_.top(screenFrame_, topChoice_, figureMotion_, figureFrame_);
        break;
    case kModes:
    case kRaceModes: {
        const Menus::Team team = this->team();
        Menus::Modes m;
        m.counter = modeCounter_;
        m.frame = menuFrame_;
        if (screen_ == kModes) {
            const uint32_t k = uint32_t(modeChoice_);
            m.title = disc_.text(kSelectMode);
            m.name = disc_.text(kFactoryNames + 8 * k);
            m.notes[0] = disc_.text(kFactoryNotes + 56 * k);
            m.notes[1] = disc_.text(kFactoryNotes2 + 44 * k);
            m.clip = modeChoice_;
            m.fade = modeState_ == 0 ? modeFade_ : 0;
            m.info = 32 + modeChoice_;
        } else {
            // EXIT is the original's eighth, after its seven modes, before them in its tables.
            const Mode mode = raceMode();
            const uint32_t k = mode == kModeExit ? 0 : uint32_t(mode) + 1;
            m.title = disc_.text(kSelectRaceMode);
            m.name = disc_.text(kExitName + 16 * k);
            m.notes[0] = disc_.text(kExitNote + 56 * k);
            m.notes[1] = disc_.text(kModeNotes2 + 44 * k);
            m.clip = mode == kModeExit ? 6 : mode + 7;
            m.swap = mode == kModeExit;
            m.info = modeRefused_ ? modeRefused_ : 40 + mode;
            m.out = modeState_ == 2 ? modeOut_ : 0;
        }
        menus_.modes(m, team);
        break;
    }
    case kDifficulty: {
        Menus::Difficulty v;
        v.count = dfAnim_;
        v.at = dfAt_;
        v.was = dfWas_;
        v.frame = menuFrame_;
        v.fade = dfFade_;
        v.info = dfInfo_;
        menus_.difficulty(v);
        break;
    }
    case kEntry: {
        Menus::Entry v = en_;
        v.frame = menuFrame_;
        v.fade = enFade_;
        menus_.entry(v);
        break;
    }
    case kWelcome:
        menus_.welcome(wcFrame_, menuFrame_, wcOut_);
        break;
    case kReport:
        menus_.statusReport(rpCount_, menuFrame_, rpDrawFade_, team(), rpMessage_, rpPage_);
        break;
    case kPresent:
        if (present_.part == 1 || present_.part == 2) {
            Menus::Present v;
            v.engine = present_.part == 2;
            v.body = present_.body;
            v.engineId = present_.engine;
            v.frame = present_.shown;
            v.fade = std::max(present_.fadeIn, present_.fadeOut);
            v.demo = present_.demo;
            menus_.presentation(v);
        }
        break;
    case kSaveAsk: {
        Menus::SaveAsk v;
        v.yes = saYes_;
        v.frame = menuFrame_;
        v.fade = saFade_;
        v.info = kSaveGameDataMessage;
        menus_.saveAsk(v);
        break;
    }
    case kSaveFiles: {
        Menus::SaveFiles v;
        v.load = sfLoad_;
        v.at = sfAt_;
        v.count = sfCount_;
        v.fade = sfFade_;
        v.busy = sfState_ == 3;
        v.shown = filesShown();
        v.dim = v.shown && (sfState_ == 2 || (sfState_ == 3 && !sfLoad_) || sfState_ == 4 || sfState_ == 6);
        v.ask = sfAsk_;
        v.promptCount = sfPrompt_;
        const std::string spin(1, "|\\-/"[sfTimer_ / 4 % 4]);
        auto spun = [&](uint32_t a) { std::string t = disc_.text(a); const size_t at = t.find("%c"); if (at != std::string::npos) t.replace(at, 2, spin); return t; };
        if (sfState_ == 7) v.prompt = {{disc_.text(kCreateArea), -1, 89}, {disc_.text(kOnThisCard), -1, 109}};
        else if (sfState_ == 8) v.prompt = {{spun(kNowCreating), 200, 69}, {disc_.text(kDoNotTurnOff), -1, 89}, {disc_.text(kMemoryCardLine), -1, 109}};
        else if (sfState_ == 2) v.prompt = {{disc_.text(kOverwrite), -1, 109}};
        else if (sfState_ == 3 && !sfLoad_) v.prompt = {{spun(kNowSaving), 200, 109}};
        else if (sfState_ >= 4 && sfState_ != 5 && sfState_ <= 6)
            v.prompt = {{disc_.text(sfOk_ ? (sfLoad_ ? kLoadComplete : kSaveComplete) : (sfLoad_ ? kLoadFailed : kSaveFailedWord)), -1, 109}};
        v.info = sfInfo_;
        for (int k = 0; k < kSaveSlots; ++k) v.files[k] = slots_[k];
        menus_.saveFiles(v);
        break;
    }
    case kMessage:
        menus_.message(disc_.text(after_ == kSetup ? kSelectMode : kMainMenuWord), disc_.text(notice_));
        break;
    case kGpSelect:
        menus_.grandPrix(gpView_, team());
        break;
    case kTaClass: {
        Menus::TaClass v;
        v.count = taCount_;
        v.moved = taMoved_;
        v.cls = taClass_;
        v.classes = kTaClasses;
        v.frame = menuFrame_;
        v.fade = taFade_;
        v.info = taInfo_;
        menus_.taClass(v, team());
        break;
    }
    case kPickCourse: {
        Menus::Courses v;
        v.list = pickList_;
        v.at = pickAt_, v.was = pickWas_, v.page = pickPage_, v.pageWas = pickPageWas_;
        v.count = pickCount_, v.pageCount = pickPageCount_, v.frame = menuFrame_, v.fade = pickFade_;
        v.freeRun = mode_ == kFreeRun;
        // The records shown are of the class of the car last chosen.
        const int k = pickList_[size_t(pickAt_)] % 7, cls = recordClass();
        v.rival = saved_.rivalLeads(cls, pickList_[size_t(pickAt_)]);
        for (int i = 0; i < SaveData::kTop; ++i) {
            v.laps[i] = {saved_.lapRank[cls][k][i].name, saved_.lapRank[cls][k][i].ms};
            v.totals[i] = {saved_.totalRank[cls][k][i].name, saved_.totalRank[cls][k][i].ms};
        }
        std::copy(fastest_[cls][k], fastest_[cls][k] + 3, v.sectors);
        menus_.courses(v);
        break;
    }
    case kTimeOfDay: {
        Menus::TimeOfDay v;
        v.course = pendingCourse_;
        v.at = todAt_;
        v.was = todWas_;
        v.count = todCount_;
        v.fade = todFade_;
        v.info = 26;
        menus_.timeOfDay(v, team());
        break;
    }
    case kCarClass: {
        Menus::CarClass v;
        v.count = ccCount_;
        v.cls = ccClass_;
        v.was = ccWas_;
        v.classes = ccClasses_;
        v.frame = menuFrame_;
        v.fade = ccFade_;
        v.info = mode_ == kDuel ? 11 : 20;  // F_2824a8 and F_282d78 give the message
        v.part = mode_ == kDuel ? 2 : 4;
        if (ccGarage_) v.info = ccClass_ + 9, v.part = 11;  // F_27ac28
        menus_.carClass(v, team());
        break;
    }
    case kDuelSelect: {
        if (dsList_.empty()) break;
        Menus::DuelSelect v;
        v.list = dsList_;
        v.at = dsAt_;
        v.was = dsWas_;
        v.count = dsCount_;
        v.frame = menuFrame_;
        v.fade = dsFade_;
        v.info = dsList_[size_t(dsAt_)] + 2;
        v.won = saved_.duelState[dsList_[size_t(dsAt_)]] == 3;
        for (int k = 0; k < kDuels; ++k) {
            const uint8_t* row = disc_.table(kDuelCourses + uint32_t(8 * k));
            v.course[k] = row ? int(u32(row)) % 7 : 0;
        }
        menus_.duel(v, team());
        break;
    }
    case kCarSelect: {
        if (carItems_.empty()) break;
        const ShowroomItem& item = carItems_[size_t(csAt_)];
        Menus::CarSelect v;
        v.phase = csPhase_;
        v.count = csCount_;
        v.transAnim = csTransAnim_;
        v.fade = csFade_;
        v.entry = item.carId[csEngAt_];
        if (csPhase_ == 0) {
            v.prevEntry = csAt_ > 0 ? carItems_[size_t(csAt_ - 1)].carId[0] : -1;
            v.nextEntry = csAt_ + 1 < int(carItems_.size()) ? carItems_[size_t(csAt_ + 1)].carId[0] : -1;
        } else {
            v.prevEntry = item.engines >= 2 && csEngAt_ > 0 ? item.carId[csEngAt_ - 1] : -1;
            v.nextEntry = item.engines >= 2 && csEngAt_ + 1 < item.engines ? item.carId[csEngAt_ + 1] : -1;
        }
        v.numItems = int(carItems_.size());
        v.numEngines = item.engines;
        v.manual = manual_;
        v.fadePanel = csFadeState_ == kCsIntro || csFadeState_ == kCsFadeRace || csFadeState_ == kCsFadeBack;
        v.sceneFade = csPhase_ == 0 && csCount_ >= 90 ? csSceneFade_ : 0;
        v.info = csInfo_;
        v.guide = csGuide_;
        menus_.carSelect(v);
        break;
    }
    case kLoading:
        if (loadPlain_) menus_.loadingText(loadCount_);
        else menus_.loading(loadCount_);
        break;
    case kCourseIntro: {
        Menus::CourseIntro v;
        v.frame = ciFrame_;
        v.bgm = ciBgm_;
        v.bgmWas = ciBgmWas_;
        v.songs = saved_.songsOpen;
        v.bgmCount = ciBgmCount_;
        v.bgmBarFrame = ciBgmBar_;
        v.course = ciCourse_;
        v.time = ciTime_;
        v.mode = originalMode();
        v.duel = duel_;
        v.gp = gp_;
        v.round = gpAt_;
        v.taClass = taClass_;
        v.fade = ciFade_;
        v.reverse = ciReverse_;
        v.hasLogo = ciHasLogo_;
        menus_.courseIntro(v);
        break;
    }
    case kNamcoLogo:
    case kOpening:
    case kTitle:
        break;
    case kIntro:
        if (intro_) intro_->draw(r_);
        break;
    case kEnding:
        if (ending_) ending_->draw(r_);
        break;
    case kSetup:
        break;
    }
}

void Game::update(const Input& in, float seconds) {
    if (seconds > 0) fps_ += (1 / seconds - fps_) * 0.05f;
    if (in.camera && replay_) replayView_ = (replayView_ + 1) % 3;
    else if (in.camera && !radio_) cam_ ^= 1;
    if (radio_ && state_ != Menu) {
        // The DJ's buttons, taken by the run's next frame.
        Input& k = fmKeys_;
        k.accept |= in.accept, k.start |= in.start, k.back |= in.back;
        k.up |= in.up, k.down |= in.down, k.left |= in.left, k.right |= in.right;
        if (in.key >= 0) k.key = in.key;
    } else if (replay_ && state_ != Paused) {
        if (in.start && !replayOut_) replayOut_ = 1;
        if (in.next && !replayOut_) saveReplay();
    } else if (state_ == PreRace) {
        if ((in.start || in.accept) && !preRaceSkipping_ && preRaceFrame_ >= 30) {
            preRaceSkipping_ = true;
            preRaceWhite_ = 1;
            preRaceAudioTimer_ = 110;
        }
    } else if (state_ == Menu) {
        menu(in);
    } else if (state_ == Paused) {
        // Taken by its next frame.
        Input& k = pauseKeys_;
        k.accept |= in.accept, k.start |= in.start, k.up |= in.up, k.down |= in.down;
    } else if (state_ == Finished) {
        // Nothing is taken until the wait after the finish is over (F_2126a8).
    } else if (in.start) {
        resume_ = state_;
        openPause();
        state_ = Paused;
    }
    // The simulation always runs at 60 Hz; a late frame catches up, within reason.
    if (in.drive.shift) shift_ = in.drive.shift;
    acc_ = std::min(acc_ + seconds, 4 * kStep);
    while (acc_ >= kStep * 0.5f) {
        Controls c = in.drive;
        c.shift = shift_;
        shift_ = 0;
        step(c);
        if (state_ == Paused) {
            audio_.voices.setLevel(0);
            if (pause_.state() != Pause::kOver) audio_.music.setFade(0);
        }
        audio_.voices.commit();
        acc_ -= kStep;
    }
}

// The original projects 448 half-height lines, at 530 units while driving: 49 degrees.
Camera Game::viewFrom(Vec3 eye, Vec3 at, Vec3 up, float zoom) const {
    Camera c;
    c.fovY = 2 * std::atan(112 / (zoom * 0.46f));
    c.eye = toView(eye);
    c.at = toView(at);
    c.up = toView(up);
    return c;
}

Camera Game::camera() const {
    Camera c;
    const Vec3 ahead{0, 0, 1};
    if (state_ == Menu && screen_ == kCarSelect) {
        const float yaw = csCount_ < 270 ? -kPi * 0.5f : wrapPi(float(csCount_ - 270) / 3.f * (kPi / 180.f) - kPi * 0.5f);
        const float cp = std::cos(csCamPitch_), sp = std::sin(csCamPitch_), cy = std::cos(yaw), sy = std::sin(yaw);
        // RotY(yaw) * RotX(pitch) in PS2 disc space (Y down, Z forward), converted to metres.
        auto spin = [&](Vec3 v) -> Vec3 {
            const Vec3 rx{v.x, v.y * cp - v.z * sp, v.y * sp + v.z * cp};
            return {rx.x * cy + rx.z * sy, rx.y, -rx.x * sy + rx.z * cy};
        };
        const Vec3 base{0, 0, csCamZ_ / 16.f};
        const Vec3 eye = base + spin(Vec3{0, -8.f, -87.6f + csCamDistOff_} * (1 / 16.f));
        const Vec3 fwd = spin({0, 0, 1});
        const Vec3 up = spin({0, -1, 0});
        return viewFrom(eye, eye + fwd * 10.f, up, 512.f);
    }
    if (state_ == Menu && (screen_ == kGarageView || screen_ == kPaintShop || screen_ == kAward)) return stageCamera();
    if (state_ == Menu) {
        const Vec3 mid = toView(v_.pos + v_.toWorld * Vec3{0, 0.3f, 0});
        c.eye = mid + Vec3{std::sin(orbit_) * 5.2f, 1.5f, std::cos(orbit_) * 5.2f};
        c.at = mid + Vec3{0, 0.55f, 0};
        c.fovY = 0.7f;
        return c;
    }
    if (state_ == PreRace) {
        const View w = cameras_.introView(preRaceFrame_, v_, road_);
        const Vec3 f = norm(w.at - w.eye), right = norm(cross({0, 1, 0}, f)), down = cross(f, right);
        return viewFrom(w.eye, w.at, down * -std::cos(w.roll) + right * std::sin(w.roll), w.zoom);
    }
    // Going the wrong way, the original's replay stays behind the car.
    if ((replay_ || radio_) && replayView_ < 2 && !(v_.alongRoad != road_.reverse && v_.speed > 5)) {
        const View w = cameras_.view(replayView_, v_, road_);
        if (w.zoom > 1) {
            const Vec3 f = norm(w.at - w.eye), right = norm(cross({0, 1, 0}, f)), down = cross(f, right);
            return viewFrom(w.eye, w.at, down * -std::cos(w.roll) + right * std::sin(w.roll), w.zoom);
        }
    }
    const bool inside = cam_ && !replay_ && !radio_;
    const Mat3 m = inside ? v_.toWorld : bodyToWorld(view_);
    const Vec3 eye = v_.pos + (inside ? m * Vec3{0, 0, v_.nose - 1} + Vec3{0, -0.35f, 0} : m * Vec3{0, -1.2f, v_.tail - reach_});
    return viewFrom(eye, eye + m * ahead * 10, m * Vec3{0, -1, 0}, 530);
}

// Seen from before the car, and more the straighter they point at the camera.
void Game::drawHeadlights(const Camera& c) {
    if (model_ >= int(sizeof kFlares / sizeof kFlares[0]) || lamps_[kHeadLamp] <= 0) return;
    const float facing = -dot(norm(c.at - c.eye), toView(v_.toWorld.z));
    if (facing < 0.5f) return;
    const FlareAt& f = kFlares[model_];
    const float flare = lamps_[kHeadLamp] * (facing - 0.5f) / (model_ == 16 ? 6 : 1), star = lamps_[kHeadLamp] * std::pow(facing, 16.f);
    for (float side : {1.f, -1.f})
        r_.drawHeadlight(toView(v_.pos + v_.toWorld * (Vec3{f.x * side, f.y, f.z} * (1 / 16.f) - v_.centre)), f.nearer / 16, flare, star);
}

// The presentation's (F_228de0 from F_2272e0, its car drawn as a race's): the same flare and
// star, by the full beam's light (row 0, 0x1de4d80 = .8 of 0x1ddf730); `world` places the
// model, `toWorld` turns it as a race car's.
void Game::presentFlares(const Camera& c, const Mat4& world, const Mat3& toWorld, int car, float full) {
    const int model = modelOf(car);
    if (model >= int(sizeof kFlares / sizeof kFlares[0]) || full <= 0) return;
    const float facing = -dot(norm(c.at - c.eye), toView(toWorld.z));
    if (facing < 0.5f) return;
    const FlareAt& f = kFlares[model];
    const float flare = full * (facing - 0.5f) / (model == 16 ? 6 : 1), star = full * std::pow(facing, 16.f);
    const float* m = world.m;
    for (float side : {1.f, -1.f}) {
        const Vec3 v = Vec3{f.x * side, -f.y, -f.z} * (1 / 16.f);  // the model's axes
        const Vec3 at{m[0] * v.x + m[4] * v.y + m[8] * v.z + m[12], m[1] * v.x + m[5] * v.y + m[9] * v.z + m[13],
                      m[2] * v.x + m[6] * v.y + m[10] * v.z + m[14]};
        r_.drawHeadlight(at, f.nearer / 16, flare, star);
    }
}

// The disc stores what is visible from every 50 m of road in eight directions,
// baked for 4:3. A wide screen also sees into the neighbouring directions.
void Game::visibleBlocks() {
    blocks_.clear();
    std::fill(mark_.begin(), mark_.end(), uint8_t(0));
    const Camera c = camera();
    const int near = state_ == PreRace ? road_.nearest(toView(c.eye)) : road_.find(toView(c.eye), v_.point);
    const int section = course_.sectionOf(near, int(road_.points.size()));
    const Vec3 d = c.at - c.eye;
    const int octant = int(std::floor(std::atan2(d.x, -d.z) / (kPi / 4) + 0.5f));
    for (int k = -1; k <= 1; ++k)
        for (uint16_t b : course_.visible[size_t(section) * 8 + size_t((octant + k + 16) & 7)])
            if (!mark_[b]) { mark_[b] = 1; blocks_.push_back(b); }
}

CarPose Game::poseOf(const Vehicle& v, int model, const float* lamps, float popup) const {
    CarPose p;
    const Mat3& m = v.toWorld;
    p.world = basis(toView(m.x), toView(m.y) * -1, toView(m.z) * -1, toView(v.pos - m * v.centre));
    p.steer = -v.frontAngle;
    for (int i = 0; i < 4; ++i) {
        p.spin[i] = v.wheel[i].spin;
        p.lift[i] = v.wheelLift(i);
    }
    std::copy(lamps, lamps + kLamps, p.lamps);
    p.popup = popup;
    // Its shadow is cast straight down from a plane that leans with the wheels.
    const Vehicle::Wheel* w = v.wheel;
    const float rise = model == 14 ? 0.08f : model >= 16 ? 0.16f : 0.03f;
    const float left = (w[0].travel + w[2].travel) / 2, right = (w[1].travel + w[3].travel) / 2;
    const float front = (w[0].travel + w[1].travel) / 2, rear = (w[2].travel + w[3].travel) / 2;
    p.shadowPlane = basis({1, (left - right) / (w[1].arm.x - w[0].arm.x), 0}, {0, 1, 0}, {0, (front - rear) / (w[0].arm.z - w[2].arm.z), 1},
                          {0, rise - rear - w[0].top.y, 0});
    p.shadowDepth = road_.ground(v.pos, {0, 1, 0}, v.point).distance + 0.7f;
    p.light = ambience_.light(road_, v.point, v.place);
    p.reflection = ambience_.reflection(road_, v.point, v.place, road_.reverse ? -v.metres : v.metres);
    return p;
}

// Only those in front of the camera and inside the haze are drawn.
void Game::drawRivals(const Camera& view) {
    const Vec3 look = norm(view.at - view.eye);
    const float far = ambience_.fogFar + 10;
    for (size_t i = 0; i < rivals_.size(); ++i) {
        const Vehicle& v = rivals_[i].car;
        const Vec3 d = toView(v.pos) - view.eye;
        const float ahead = dot(d, look);
        if (ahead < -6 || dot(d, d) > far * far) continue;
        r_.drawCar(poseOf(v, rivals_[i].model, rivalLamps_[i].data(), rivalPopup_[i]), 1 + rivalCar_[i]);
    }
}

void Game::draw() {
    drawFrame();
    const float light = saved_.settings.light();
    if (light == 1) return;
    // All of it once more, times `light`: twice the picture by half of that.
    const float w = float(r_.width()), h = float(r_.height());
    const Vec3 at[4] = {{0, 0, 0}, {w, 0, 0}, {w, h, 0}, {0, h, 0}};
    const uint32_t c = 0x80808000u | uint32_t(light * 64 + 0.5f);
    const uint32_t colours[4] = {c, c, c, c};
    r_.beginHud();
    r_.hudFan(at, colours, 4, Renderer::kBlendMul);
    r_.endHud();
}

void Game::drawFrame() {
    const Camera view = camera();
    if (state_ == Menu && screen_ == kCarSelect) {
        r_.begin(view, frame_, true);
        if (csPhase_ == 0 && csCount_ < 90) {
            r_.endEffects();
            r_.beginHud();
            hud();
            r_.endHud();
            return;
        }
        auto showLight = [](float d0, float a) {
            CarLight l;
            const Vec3 dir[3] = {{0.1f, 1.f, 0.1f}, {1.f, 0.3f, -1.f}, {-0.2f, 0.4f, -0.1f}};
            const Vec3 col[3] = {{d0, d0, d0}, {0.15f, 0.15f, 0.1f}, {0.1f, 0.1f, 0.1f}};
            for (int k = 0; k < 3; ++k) { l.to[k] = toView(norm(dir[k]) * -1); l.colour[k] = col[k]; }
            l.ambient = {a, a, a};
            return l;
        };
        const CarLight litCar = showLight(0.9f, 0.4f), litMir = showLight(0.3f, 0.1f), litEng = showLight(0.9f, 0.15f);
        const int n = int(carItems_.size());
        if (csPhase_ == 0 || csPhase_ == 3) {
            const int from = csPhase_ == 3 ? csAt_ : std::max(0, csAt_ - 2);
            const int to = csPhase_ == 3 ? csAt_ : std::min(n - 1, csAt_ + 2);
            for (int i = from; i <= to; ++i) {
                const float z = (-1800.f + float(i) * 200.f) / 16.f;
                r_.drawSpotlight(toView({0, 0, z}), 4 * 13.6f / 16.f);
            }
            for (int i = from; i <= to; ++i) {
                if (i >= int(showroomCars_.size()) || showroomCars_[size_t(i)].look.model < 0) continue;
                const int slot = kShowroomSlot + i;
                const float z = (-1800.f + float(i) * 200.f) / 16.f;
                const ShowroomCar& sl = showroomCars_[size_t(i)];
                CarPose p;
                p.world = basis({0, 0, 1}, {0, 1, 0}, {-1, 0, 0}, {-sl.midZ, sl.wheelY, -z});
                p.light = litCar;
                p.reflection = {0, 0, 0, 1, 2, false};
                p.envMap = 1;
                r_.drawCar(p, slot);
                if (std::abs(i - csAt_) <= 1) {
                    p.mirrored = true;
                    p.light = litMir;
                    r_.drawCar(p, slot);
                }
            }
        } else {
            const int ne = csAt_ < n ? carItems_[size_t(csAt_)].engines : 0;
            for (int i = 0; i < ne; ++i) {
                const float z = (-1800.f + float(csAt_ + i) * 200.f) / 16.f;
                r_.drawSpotlight(toView({0, 0, z}), 4 * 13.6f / 16.f);
            }
            for (int i = 0; i < ne; ++i) {
                const float z = (-1800.f + float(csAt_ + i) * 200.f) / 16.f;
                const Mat4 rot = basis({0, 0, 1}, {0, 1, 0}, {-1, 0, 0}, {});
                const Mat4 world = basis({0, 0, 0.28f}, {0, 0.28f, 0}, {-0.28f, 0, 0}, toView({0, -17.f / 16.f, z}));
                r_.drawEngine(world, rot, litEng, 1.f, csAt_ * 2 + i);
            }
        }
        if (csPhase_ < 3) {
            const int baseArch = int(csCamZ_ / 150.f);
            for (int s2 = 0; s2 < 15; ++s2) {
                const float archZ = float((s2 + baseArch) * 150 - 1050);
                const int dist = std::abs(int((archZ - csCamZ_) / 8.4f));
                if (dist < 128) r_.drawArch(-archZ / 16.f, float(dist / 2) / 128.f);
            }
        }
        r_.endEffects();
        r_.beginHud();
        hud();
        r_.endHud();
        return;
    }
    if (state_ == Menu && (screen_ == kGarageView || screen_ == kPaintShop || screen_ == kAward)) { drawStage(view); return; }
    if (state_ == Menu && screen_ == kPresent) { drawPresent(); return; }
    if (state_ == Menu && (screen_ == kNamcoLogo || screen_ == kOpening || screen_ == kTitle)) {
        if (screen_ == kNamcoLogo && namcoLogo_) namcoLogo_->draw(r_);
        else if (screen_ == kOpening && opening_ && opening_->begun()) opening_->draw(r_);
        else if (screen_ == kOpening) { r_.begin(view, frame_, true); r_.endEffects(); }  // black while it loads
        else if (screen_ == kTitle && title_) {
            r_.begin(view, frame_, true);
            r_.endEffects();
            title_->draw(r_);
        }
        return;
    }
    // The menus before the course and car stand on their own, on black.
    if (state_ == Menu && screen_ == kCourseIntro) {
        if (ciFrame_ >= 461) r_.drawCourseIntro();
        else r_.begin(view, frame_, true);
        r_.endEffects();
        r_.beginHud();
        hud();
        r_.endHud();
        const int n = int(courseIntro_.spline.size());
        if (n > 0) r_.finishCourseIntro((ciSpline_ + n - (ciReverse_ ? -1 : 1)) % n, ciReverse_);
        return;
    }
    const bool alone = state_ == Menu && screen_ != kSetup;
    const bool cubes = state_ == Menu && screen_ == kSaveFiles && filesShown();
    if (cubes) drawCubes();
    else r_.begin(view, frame_, alone);
    if (alone) {
        if (!cubes) r_.endEffects();
        r_.beginHud();
        hud();
        r_.endHud();
        return;
    }
    visibleBlocks();
    r_.drawCourse(blocks_);
    r_.drawBoards(boards_.show);
    if (!radio_ && (cam_ == 0 || state_ == Menu || state_ == PreRace || replay_)) {
        r_.drawCar(poseOf(v_, model_, lamps_, popup_));
        drawHeadlights(view);
    }
    if (state_ != Menu) drawRivals(view);
    if (state_ != Menu && !radio_) effects_.draw(r_, v_);
    course_.watchGlares(view.eye, norm(view.at - view.eye), r_.glareReach(), blocks_);
    r_.drawGlares(blocks_);
    r_.endEffects();
    r_.beginHud();
    hud();
    r_.endHud();
}

void Game::raceHud() {
    if (radio_) { fmHud(); return; }
    if (replay_) {
        static const char* const kViews[] = {"Normal", "Race Analysis", "Car View"};
        display_.replay(replayFrame_, std::max(1, lap_), laps(), kViews[replayView_], replayNote());
        if (replayIn_) display_.cover((replayFromBlack_ ? 0u : 0xffffff00u) | uint32_t(replayIn_ * 127 / 120));
        if (replayOut_) display_.cover(uint32_t(std::min(replayOut_, 120) * 127 / 120));
        return;
    }
    if (mode_ != kFreeRun) {
        Hud::Times t;
        t.lap = std::max(1, lap_);
        t.laps = laps();
        std::copy(lapMs_, lapMs_ + 3, t.lapTime);
        if (state_ != Finished && lap_ > 0) t.lapTime[std::min(lap_, 3) - 1] = milliseconds(time_);
        if (total_ > 0) t.total = milliseconds(total_);
        t.record = records_[recordClass()][courseId_];
        if (!rivals_.empty()) {
            t.place = state_ == Finished ? finishPlace_ : place_;
            t.cars = int(rivals_.size()) + 1;
        }
        if (timeCount_ > 0) t.left = timeShown_ + 999;  // the original's HUD value, whole seconds rounded up
        display_.times(t);
        if (rivals_.empty()) {
            display_.map({v_.pos, v_.rot.y});
        } else {
            // On the map, the first of the rivals: the leader, or leading, the second.
            const Vehicle* other = nullptr;
            for (const Rival& r : rivals_)
                if (!other || r.car.distCm > other->distCm) other = &r.car;
            const Hud::Place o{other->pos, other->rot.y};
            display_.map({v_.pos, v_.rot.y}, &o);
        }
    }
    display_.meter({v_.engine.tacho, v_.engine.gear, int(v_.kmh()), manual_, lamps_[kHeadLamp] > 0});
    if (mode_ != kFreeRun) {
        // A Grand Prix shows the Pac-Man section display, behind first; otherwise the sector-time panel.
        // On that count, on the first lap before its first section line, the race information.
        if (overShown_ >= 0) display_.gameOver(timeShown_, overShown_);
        else if (!rivals_.empty()) {
            if (!showsGaps()) {}  // a duel and Pac-Man: the countdown only
            else if (mode_ == kGrandPrix && sectorFrame_ >= 0 && lap_ == 1 && nextGate_[0] == 0) display_.raceInfo(gpRace_[gp_][gpAt_].qualify, sectorFrame_);
            else if (sectorFrame_ >= 0) display_.section(gapMs_, name_, false, sectorFrame_);
            else display_.section(leadMs_, name_, true, leadFrame_);
        } else
            display_.sector(sector_, sectorFrame_);
        display_.wrongWay(wrongFrame_);
    }
    const State s = state_ == Paused ? resume_ : state_;
    if (s == Countdown || s == Race) display_.countdown(countdownFrame_);
    else if (s == Finished && timeUpFrame_ >= 0) display_.timeUp(timeUpFrame_);
    if (state_ == Paused) display_.pause(pause_);
    // F_2126a8: the last 120 frames of the wait go white after a finish, black out of time.
    const int wait = timeUpFrame_ >= 0 ? timeUpFrame_ : finishFrame_;
    if (wait > kTimeUpFrames - 120) display_.cover((timeUpFrame_ >= 0 ? 0u : 0xffffff00u) | uint32_t((wait - (kTimeUpFrames - 120)) * 127 / 120));
}

void Game::hud() {
    const float W = float(r_.width()), H = float(r_.height()), s = H / 544;
    const uint32_t white = 0xffffffff, amber = 0xffb400ff, dim = 0x00000090;
    char b[64];
    if (state_ == Menu && (screen_ == kIntro || screen_ == kEnding)) {
        menuHud();
        return;
    }
    if (state_ == Menu && screen_ != kSetup) {
        menuHud();
    } else if (state_ == Menu) {
        r_.rect(0, H - 92 * s, W, 92 * s, dim);
        r_.text(30 * s, 24 * s, 5 * s, "RIDGE RACER V REVIVAL", white);
        std::snprintf(b, sizeof b, "< %s >  %.1f KM", kCourses[courseId_].name, double(road_.lengthCm) * 1e-5);
        r_.text(30 * s, H - 78 * s, 4 * s, b, amber);
        std::snprintf(b, sizeof b, "CAR %d/%d  GRADE %d  TYPE %d  %s", carId_ + 1, kCarCount, carId_ < 18 ? carId_ % 3 + 1 : 1, saved_.design.pattern + 1, manual_ ? "MT" : "AT");
        r_.text(30 * s, H - 38 * s, 3 * s, b, white);
        const std::string song = song_ ? songName() : "AUTO " + std::string(kSongs[kCourseSong[courseId_]].name);
        r_.text(W - 30 * s - float(song.size() + 5) * 12 * s, H - 78 * s, 2 * s, "SONG " + song, white);
        if (mode_ == kGrandPrix) {
            std::snprintf(b, sizeof b, "GP %d  RACE %d/%d  %d LAPS", gp_ + 1, gpAt_ + 1, gpRaces(gp_), gpLaps_);
            r_.text(W - 30 * s - float(std::strlen(b)) * 12 * s, H - 38 * s, 2 * s, b, amber);
        } else {
            r_.text(W - 30 * s - 23 * 12 * s, H - 38 * s, 2 * s, mode_ == kFreeRun ? "FREE RUN" : "TIME ATTACK", amber);
        }
    } else if (state_ == PreRace) {
        if (preRaceFrame_ < 30) {
            const uint32_t a = uint32_t((30 - preRaceFrame_) * 255 / 30);
            r_.rect(0, 0, W, H, a);
        }
        if (preRaceWhite_ > 0) {
            const uint32_t a = uint32_t(std::min(255, preRaceWhite_ * 255 / 120));
            r_.rect(0, 0, W, H, 0xffffff00u | a);
        }
        return;
    } else if (display_.ready()) {
        raceHud();
    } else if (replay_) {
        if (frame_ / 30 % 2 == 0) r_.text(24 * s, 20 * s, 5 * s, "REPLAY", amber);
        r_.text(W - 200 * s, 20 * s, 4 * s, clock(result_), white);
        r_.text(24 * s, H - 30 * s, 2 * s, "TRIANGLE: CAMERA   X: END", white);
    } else {
        std::snprintf(b, sizeof b, "%3d", int(v_.kmh()));
        r_.text(W - 206 * s, H - 84 * s, 8 * s, b, white);
        r_.text(W - 56 * s, H - 34 * s, 2 * s, "KM/H", white);
        std::snprintf(b, sizeof b, "%d", v_.engine.gear + 1);
        r_.text(W - 252 * s, H - 68 * s, 6 * s, b, amber);
        r_.rect(W - 252 * s, H - 20 * s, 220 * s, 8 * s, dim);
        r_.rect(W - 252 * s, H - 20 * s, 220 * s * clampf(v_.engine.rpm / spec_.maxRpm, 0, 1), 8 * s, v_.engine.rpm > v_.spec.shiftUp[v_.engine.gear] ? 0xff3020ff : amber);
        if (mode_ != kFreeRun) {
            std::snprintf(b, sizeof b, "LAP %d/%d", std::max(1, lap_), laps());
            r_.text(24 * s, 20 * s, 4 * s, b, white);
            if (!rivals_.empty()) {
                std::snprintf(b, sizeof b, "POS %d/%d", state_ == Finished ? finishPlace_ : place_, int(rivals_.size()) + 1);
                r_.text(24 * s, 60 * s, 4 * s, b, amber);
            }
            r_.text(W - 200 * s, 20 * s, 4 * s, clock(time_), white);
            if (best_ > 0) r_.text(W - 200 * s, 56 * s, 3 * s, clock(best_), amber);
        }
        if (state_ == Countdown) {
            std::snprintf(b, sizeof b, "%d", std::min(3, int(std::ceil(countdown_))));
            r_.text(W / 2 - 30 * s, H / 3, 12 * s, b, amber);
        } else if (state_ == Race && total_ < 1) {
            r_.text(W / 2 - 66 * s, H / 3, 12 * s, "GO!", white);
        } else if (state_ == Finished) {
            r_.text(W / 2 - 140 * s, H / 3, 8 * s, "FINISH", white);
            r_.text(W / 2 - 110 * s, H / 3 + 76 * s, 5 * s, clock(total_), amber);
        } else if (state_ == Paused) {
            r_.rect(0, 0, W, H, dim);
            r_.text(W / 2 - 110 * s, H / 3, 6 * s, "PAUSED", white);
            r_.text(W / 2 - 190 * s, H / 3 + 70 * s, 3 * s, "START: RESUME   X: QUIT", white);
        }
    }
    if (showStats) {
        std::snprintf(b, sizeof b, "%.1f FPS  %d DRAWS  %d TRI", double(fps_), r_.stats.draws, r_.stats.triangles);
        r_.text(24 * s, 60 * s, 2 * s, b, 0x80ff80ff);
    }
    if (state_ == Countdown && cameFromPreRace_) {
        if (countdownFrame_ < 24) {
            const uint32_t a = uint32_t((24 - countdownFrame_) * 255 / 24);
            r_.rect(0, 0, W, H, 0xffffff00u | a);
        } else {
            cameFromPreRace_ = false;
        }
    }
}

int Game::introLogoIndex() const {
    if (mode_ == kGrandPrix) return 5 * difficulty_ + gp_;  // F_27d6ac: 0x1e2b9bd * 5 + 0x1e2b98a
    // F_27d6ac by mode: a duel's 16, a time attack's 17, a 99 Trial's 19, a free run's 20,
    // Pac-Man's 21.
    if (mode_ == kTimeAttack) return 17;
    if (mode_ == kDuel) return 16;
    if (mode_ == kTrial) return 19;
    if (mode_ == kPacMan) return 21;
    return 20;
}

int Game::introDefaultSpline() const {
    static const int kSplines[14] = {20, 20, 162, 59, 162, 59, 151, 20, 59, 59, 627, 283, 283, 1186};
    const int idx = (ciReverse_ ? 7 : 0) + ciCourse_;
    if (const uint8_t* tbl = disc_.table(0x32adb0)) return int(u32(tbl + size_t(idx) * 4));
    return kSplines[idx];
}

int Game::introDefaultBgm() const {
    static const int kSongsTbl[52] = {
        6, 12, 8, 7, 10, 9, 14, 11, 13, 12, 15, 7, 8, 6, 13, 9, 7, 6, 6, 6, 14, 11, 10, 6, 7, 8,
        10, 12, 13, 8, 19, 10, 8, 6, 11, 10, 6, 14, 12, 9, 11, 13, 6, 8, 6, 9, 6, 12, 6, 6, 7, 6,
    };
    // F_266200's row by mode: a duel's from 24, a 99 Trial's 29, Pac-Man's 30; EXTRA's first
    // three GPs on the seventh row as a single race's (F_265c50).
    const int s3 = mode_ == kGrandPrix && gpRow(gp_) != 6 ? gp_ * 4 + gpAt_ : mode_ == kDuel ? duel_ + 24 : mode_ == kTrial ? 29 : mode_ == kPacMan ? 30 : ciCourse_ * 3 + ciTime_ + 31;
    int v = kSongsTbl[std::min(51, std::max(0, s3))];
    if (const uint8_t* tbl = disc_.table(0x30a328)) v = int(int32_t(u32(tbl + size_t(std::min(51, std::max(0, s3))) * 4)));
    return std::min(15, std::max(0, v - 4));
}

// ---- NOW LOADING ----

void Game::loadCourseStep(int course, int time) {
    course = (course + kCourseCount) % kCourseCount;
    if (!Ambience::validTime(course, time)) time = Ambience::defaultTime(course);
    const bool reverse = backwards();
    if (course == courseId_ && time == courseTime_ && reverse == road_.reverse) return;
    auto c = std::make_shared<CourseRead>();
    if (course == courseId_ && time == courseTime_) {
        loader_.add({[=] { return readWay(*c, course, time, reverse); }, [=] { useWay(*c); return true; }});
        return;
    }
    // Its pictures go to the GPU a few a frame, after the rest.
    loader_.add({[=] { return readCourse(*c, course, time, reverse); }, [=] {
                     useCourse(*c, true);
                     for (size_t i = 0; i < course_.textures.pages.size(); i += kPagesAFrame) loader_.add({{}, [this] { r_.addCoursePages(kPagesAFrame); return true; }});
                     loader_.add({{}, [this] {
                                      r_.addCoursePages(int(course_.textures.pages.size()));
                                      for (Page& p : course_.textures.pages) std::vector<uint32_t>().swap(p.px);
                                      return true;
                                  }});
                     return true;
                 }});
}

void Game::loadRaceThen(int course, int car, int time, bool rivals, std::function<void()> then) {
    loader_.cancel();
    // Out of the race, if from one: nothing steps the cars being replaced, nothing of it is
    // heard; the race itself is set up once all is read.
    state_ = Menu;
    replay_ = false;
    if (!radio_) fmFrom_ = -1;
    rivals_.clear();
    sound_.reset(audio_.voices);
    echo(kRaceEcho);  // F_299ca0, as the race is read
    if (rivals) {
        newSeeds();
        gpResult_ = kGpRacing;
        finishPlace_ = 0;
    }
    car = (car + kCarCount) % kCarCount;
    loadCourseStep(course, time);
    {
        // Read again for each race, as F_298ff0 does: the takes are picked afresh.
        auto voices = std::make_shared<RaceVoices>();
        const int mode = mode_;
        const bool last = lastGpRace();
        loader_.add({[=] { readRaceVoices(*voices, mode, time, last); return true; }, [=] { useRaceVoices(*voices); return true; }});
    }
    auto k = std::make_shared<CarRead>();
    const Look look = lookOf(car);
    loader_.add({[=] { return readCar(*k, car, look); }, [=] { return useCar(*k); }});
    if (rivals) {
        // The table, then each rival's car read and sent to the GPU in a step of its own.
        auto r = std::make_shared<RivalsRead>();
        loader_.add({[=] { return readRivals(*r); }, [=] {
                         for (size_t k = 0; k < r->looks.size(); ++k)
                             loader_.add({[=] { return readRivalCar(*r, k); }, [=] {
                                              useRivalCar(*r, k);
                                              return true;
                                          }});
                         loader_.add({{}, [=] {
                                          useRivals(*r);
                                          return true;
                                      }});
                         return true;
                     }});
    }
    toLoading([=] {
        if (rivals) {
            menus_.resetPanel();
            state_ = Countdown;  // so that the race is set up with its rivals
            resetRace();
        } else {
            toMenu(false);
        }
        then();
        if (!radio_ && !watching_) startDrive();  // the radio's run and a replay begin in `then`
    });
}

// SELECT YOUR CAR's choice, or a Grand Prix's next race: the course introduction first, then
// NOW LOADING while the race is read, then the race.
void Game::introThenRace(int course, int car, int time, bool rivals, std::function<void()> then) {
    // The disc is read here: nothing else may be reading it.
    loader_.finish();
    // Out of the race, if from one: nothing of it is stepped or heard behind the introduction.
    state_ = Menu;
    replay_ = false;
    rivals_.clear();
    sound_.reset(audio_.voices);
    said_.clear();
    stopVoice();
    course = (course + kCourseCount) % kCourseCount;
    int shown = time;
    if (!Ambience::validTime(course, shown)) shown = Ambience::defaultTime(course);
    afterIntro_ = [=] { loadRaceThen(course, car, time, rivals, then); };
    toCourseIntro(course, shown);
}

void Game::toLoading(std::function<void()> then) {
    state_ = Menu;
    toScreen(kLoading);
    loadCount_ = 0;
    loadPlain_ = false;
    loaded_ = std::move(then);
}

void Game::loadingFrame() {
    if (screen_ != kLoading) return;
    ++loadCount_;
    if (!loader_.poll()) {
        loader_.finish();
        r_.addCoursePages(int(course_.textures.pages.size()));  // any not yet sent, for the screens after
        entries_.clear();
        rivals_.clear();
        stopShowroom();
        if (watching_) { stopWatching(true); return; }
        toMenu();
        notice(kDataError, kSetup);
        return;
    }
    if (loader_.busy()) return;
    const std::function<void()> then = std::move(loaded_);
    loaded_ = nullptr;
    if (then) then();
}

void Game::toCourseIntro(int course, int time) {
    state_ = Menu;
    ciCourse_ = course;
    ciTime_ = time;
    screen_ = kCourseIntro;
    ciFrame_ = 0;
    ciFade_ = 0;
    ciBgmCount_ = 12;
    ciBgmBar_ = 0;
    ciStarting_ = false;
    ciReverse_ = backwards();
    ciKeys_ = {};

    if (courseIntro_.load(disc_, ciCourse_, ciReverse_)) r_.setCourseIntro(courseIntro_);
    Page logo;
    ciHasLogo_ = loadIntroLogo(disc_, introLogoIndex(), logo);
    if (ciHasLogo_) menus_.setIntroLogo(logo);

    ciSpline_ = introDefaultSpline();
    ciBgm_ = ciBgmWas_ = introDefaultBgm();
    introSong();

    if (audio_.music.file() != kCarTune.file)
        audio_.music.play(kCarTune.file, float(kCarTune.level) / 65536 * kMusicLevel, true, 0);
    else
        audio_.music.setPair(0);
    audio_.music.setFade(1.f);
}

void Game::courseIntroFrame() {
    if (state_ != Menu || screen_ != kCourseIntro) { ciKeys_ = {}; return; }
    const Input in = ciKeys_;
    ciKeys_ = {};

    ++ciFrame_;
    if (ciFrame_ == 460) {
        // F_265c50: the recording, if it still plays, ends, and the held tune is heard (F_2a0a80).
        if (showroomOn_ && showroomCount_ < kShowroomFrames + 1) {
            for (Voice& v : showroomSound_) audio_.voices.release(v);
            audio_.music.start();
        }
        audio_.music.setPair(1);
        ciBgmBar_ = 0;
    }
    if (ciFrame_ >= 461) {
        const int n = int(courseIntro_.spline.size());
        if (n > 0) ciSpline_ = (ciSpline_ + n - (ciReverse_ ? -1 : 1)) % n;
        ++ciBgmBar_;
        if (ciBgmCount_ < 60) ++ciBgmCount_;
        // F_24d868: off, by chance, and the songs open; past those, off.
        const int songs = saved_.songsOpen + 2;
        if (ciBgm_ > songs) { ciBgm_ = ciBgmWas_ = 0; introSong(); }
        if (!ciStarting_) {
            const int delta = (in.right || in.down) ? 1 : (in.left || in.up) ? -1 : 0;
            if (delta != 0) {
                ciBgmWas_ = ciBgm_;
                ciBgm_ = (ciBgm_ + delta + songs) % songs;
                ciBgmCount_ = 0;
                beep(kTick);  // F_27ac28: F_24d868's sound 3
                introSong();
            }
        }
    }

    const bool ok = in.accept || in.start;
    if (!ciStarting_ && ok) {
        beep(kChoose);
        if (ciFrame_ < 380) ciFrame_ = 420;
        else ciStarting_ = true;
    }

    if (ciStarting_) {
        ciFade_ = std::min(128, ciFade_ + 4);
        audio_.music.setFade(1.f - float(ciFade_) / 128.f);
        if (ciFade_ >= 128) {
            if (ciBgm_ == 1) song_ = songNumber(1 + int(uint32_t(frame_ * 1103515245u + 12345u) >> 16) % saved_.songsOpen);
            r_.clearCourseIntro();
            // F_266440 at its end: the music stops (F_2a0ac0) and so does the recording (F_29fc78).
            stopShowroom();
            audio_.music.play(-1, 0);
            audio_.music.setFade(1.f);
            // Then the race is read behind NOW LOADING, and begins.
            std::function<void()> next = std::move(afterIntro_);
            afterIntro_ = nullptr;
            if (next) next();
            else startDrive();
        }
    }
}

// ---- NEW ENTRY and the save files ----

// SELECT DIFFICULTY, as F_285390 runs it before F_2837c8 draws it: the black lifts by 4 a
// frame while "Select difficulty." is said; from the 90th frame the choice's own message;
// from the 61st, up and down move the choice once it has slid in (18 frames). Taken, the
// difficulty is 2 less the choice (0x1e2b9bd).
void Game::toDifficulty(int at) {
    toScreen(kDifficulty);
    dfState_ = 0;
    dfCount_ = 0;
    dfAnim_ = 18;
    dfAt_ = dfWas_ = at;
    dfIn_ = dfFade_ = 0x80;
    dfOut_ = 0;
    dfInfo_ = 5;
    nkKeys_ = {};
}

void Game::difficultyFrame() {
    if (screen_ != kDifficulty) return;
    const Input in = nkKeys_;
    nkKeys_ = {};
    ++menuFrame_;
    if (dfAnim_ < 0x7fff) ++dfAnim_;
    if (++dfCount_ == 90) dfInfo_ = 8 - dfAt_;
    dfFade_ = 0;
    if (dfState_ == 0) {
        dfInfo_ = 5;
        dfIn_ -= 4;
        dfFade_ = dfIn_;
        if (dfIn_ <= 0) dfState_ = 1;
    } else if (dfState_ == 1) {
        if (dfCount_ >= 61 && dfAnim_ >= 18 && (in.up || in.down)) {
            dfWas_ = dfAt_;
            dfAt_ = (dfAt_ + (in.down ? 1 : 2)) % 3;
            dfAnim_ = 0;
            dfInfo_ = 8 - dfAt_;
            beep(kMove);
        } else if (in.accept || in.start) {
            beep(kChoose);
            dfState_ = 2;
        } else if (in.back) {
            beep(kBack);
            dfState_ = 3;
        }
    } else {
        dfOut_ += 4;
        dfFade_ = dfOut_;
        if (dfOut_ >= 0x80) {
            if (dfState_ == 3) { toScreen(kTop); return; }
            difficulty_ = 2 - dfAt_;
            toEntry(0);
        }
    }
}

// Screen 19, as F_285548 runs it. 0: the names as they were, or the original's own; then
// TEAM NAME ENTRY (1) and DRIVER NAME ENTRY (2), each begun with no letter typed, so that the
// first letter typed replaces the name shown; SELECT TEAM PAINT (3), left and right once the
// paint has slid in (20 frames); START YOUR TEAM AS: (4), OK on to SAVE DATA?, NO back to the
// team's name. The black comes in on entering and after OK or NO.
void Game::toEntry(int state) {
    if (state == 0) {
        toScreen(kEntry);
        en_ = Menus::Entry();
        enTeamWas_ = name_;
        enDriverWas_ = driver_;
        en_.team = name_.empty() ? disc_.text(kDefaultName) : name_;
        en_.driver = driver_.empty() ? disc_.text(kDefaultDriver) : driver_;
        enIn_ = enFade_ = 0x80;
        state = 1;
    }
    en_.state = state;
    en_.column = en_.row = en_.scroll = 0;
    en_.info = state == 1 ? kTeamNameMessage : state == 2 ? kDriverNameMessage : state == 3 ? kPaintMessage : kConfirmMessage;
    enLen_ = 0;
    enOut_ = 0;
    nkKeys_ = {};
}

// F_284bb0: the grid's 14 columns and the column of BS, OK and EXIT beside its last three
// rows; up and down past the edge scroll its eight rows four at a time. A letter is added
// (a space only after another letter); BS, or back, takes the last off, or the whole name
// when none was typed; START goes to OK. OK with no name, or one that begins with a space,
// is refused. Its sounds: 10 a move, 4 a letter, 5 BS, EXIT and back; 2 the name taken, 565
// and 2 one refused; START's move to OK, none. 1: taken; -1: EXIT.
int Game::nameKeys(const Input& in) {
    Menus::Entry& e = en_;
    std::string& name = e.state == 1 ? e.team : e.driver;
    const size_t most = e.state == 1 ? 16 : 8;
    int done = 0;
    const int last = e.row >= 1 && e.row <= 3 ? 14 : 13;
    auto rub = [&] {
        if (enLen_ > 0) name.resize(size_t(--enLen_));
        else name.clear();
    };
    auto ok = [&] {
        if (name.empty() || name[0] == ' ') { se(kRefused); beep(kChoose); return 0; }
        beep(kChoose);
        return 1;
    };
    if (in.right) { beep(kPage); e.column = e.column == last ? 0 : e.column + 1; }
    else if (in.left) { beep(kPage); e.column = e.column == 0 ? last : e.column - 1; }
    else if (in.up) {
        beep(kPage);
        if (e.row == 0) {
            if (e.scroll) --e.scroll;
            else e.row = 3, e.scroll = 4;
        } else {
            if (e.column == 14 && e.row == 1) e.column = 13;
            --e.row;
        }
    } else if (in.down) {
        beep(kPage);
        if (e.row == 3) {
            if (e.scroll == 4) e.scroll = e.row = 0;
            else ++e.scroll;
        } else ++e.row;
    } else if (in.accept && !in.start) {
        if (e.column == 14) {
            if (e.row == 1) { beep(kErase); rub(); }
            else if (e.row == 2) done = ok();
            else { beep(kErase); done = -1; }
        } else {
            const uint8_t* letters = disc_.table(kNameLetters);
            const char c = letters ? char(letters[(e.scroll + e.row) * 14 + e.column]) : ' ';
            if (c == ' ' && enLen_ == 0) { se(kRefused); beep(kChoose); }
            else {
                beep(kType);
                if (size_t(enLen_) < most) { name.resize(size_t(enLen_)); name += c; ++enLen_; }
            }
        }
    } else if (in.back) {
        beep(kErase);
        if (e.column == 14 && e.row == 3) done = -1;
        else rub();
    }
    if (in.start && !done) {
        if (e.column == 14 && e.row == 2) done = ok();
        else e.column = 14, e.row = 2;
    }
    if (done) e.column = e.row = e.scroll = 0;
    return done;
}

void Game::entryFrame() {
    if (screen_ != kEntry) return;
    const Input in = nkKeys_;
    nkKeys_ = {};
    ++menuFrame_;
    Menus::Entry& e = en_;
    enFade_ = 0;
    if (enIn_ > 0) {
        enIn_ -= 4;
        enFade_ = std::max(enIn_, 0);
        return;
    }
    if (enOut_ > 0) {
        enOut_ += 4;
        enFade_ = std::min(enOut_, 0x80);
        if (enOut_ < 0x80) return;
        enOut_ = 0;
        if (e.design) { toDesign(); return; }
        if (e.state == 4 && e.yes) {
            // The team: the disc's records, the first course and car, its difficulty and names.
            name_ = e.team;
            teamEntered_ = true;
            driver_ = e.driver;
            teamPaint_ = e.paint;
            const Settings settings = saved_.settings;  // the player's, not the team's
            saved_ = SaveData();
            saved_.settings = settings;
            if (!songOpen()) song_ = 0;
            saved_.difficulty = difficulty_;
            saved_.paint = teamPaint_;
            fillTeam();
            discRecords();
            select(0, 0);
            keep();
            toSaveAsk();
        } else toEntry(1);
        enIn_ = enFade_ = 0x80;
        return;
    }
    if (e.state <= 2) {
        const int r = nameKeys(in);
        if (e.design && r) {
            // F_28ed28, states 1 and 2: back from the first leaves the names as they were.
            if (r == 1 && e.state == 1) toEntry(2);
            else if (r == 1) { name_ = e.team; driver_ = e.driver; teamEntered_ = true; keep(); enOut_ = 4; }
            else if (e.state == 1) enOut_ = 4;
            else { e.driver = driver_.empty() ? disc_.text(kDefaultDriver) : driver_; toEntry(1); }
            if (e.state < 3) e.info = e.state + 7;
        } else if (r == 1) {
            if (e.state == 1) toEntry(2);
            else { e.count = 20; e.at = e.was = 0; toEntry(3); }
        } else if (r == -1) {
            if (e.state == 1) { name_ = enTeamWas_; toDifficulty(2 - difficulty_); }
            else { e.driver = enDriverWas_.empty() ? disc_.text(kDefaultDriver) : enDriverWas_; toEntry(1); }
        }
    } else if (e.state == 3) {
        if (e.count < 0x7fff) ++e.count;
        if (e.count >= 20 && (in.left || in.right)) {
            e.was = e.at;
            e.at = (e.at + (in.right ? 1 : 3)) % 4;
            e.count = 0;
            beep(kMove);
        } else if (in.accept) {
            beep(kChoose);
            e.paint = e.at;
            e.yes = true;
            toEntry(4);
        } else if (in.back) {
            beep(kBack);
            toEntry(2);
        }
    } else {
        if (in.left || in.right) { e.yes = !e.yes; beep(kMove); }
        else if (in.accept) { beep(kChoose); enOut_ = 4; enFade_ = 4; }
    }
}

// SAVE GAME DATA?: YES goes on to SELECT SAVE FILE, NO into the factory without saving.
void Game::toSaveAsk() {
    toScreen(kSaveAsk);
    saState_ = 0;
    saIn_ = saFade_ = 0x80;
    saOut_ = 0;
    saYes_ = true;
    nkKeys_ = {};
}

void Game::saveAskFrame() {
    if (screen_ != kSaveAsk) return;
    const Input in = nkKeys_;
    nkKeys_ = {};
    ++menuFrame_;
    saFade_ = 0;
    if (saState_ == 0) {
        saIn_ -= 4;
        saFade_ = saIn_;
        if (saIn_ <= 0) saState_ = 1;
    } else if (saState_ == 1) {
        if (in.left || in.right) { saYes_ = !saYes_; beep(kMove); }
        else if (in.accept) { beep(kChoose); saState_ = saYes_ ? 2 : 3; }
    } else {
        saOut_ += 4;
        saFade_ = saOut_;
        if (saOut_ >= 0x80) {
            if (saState_ == 2) toSaveFiles(false, kSaveAsk, kWelcome);
            else { teamReady_ = true; toWelcome(); }
        }
    }
}

// Screen 20, state 10: WELCOME until the button, then the black and the factory.
void Game::toWelcome() {
    toScreen(kWelcome);
    wcFrame_ = wcOut_ = 0;
    wcLeaving_ = false;
    teamReady_ = true;
    nkKeys_ = {};
}

void Game::welcomeFrame() {
    if (screen_ != kWelcome) return;
    const Input in = nkKeys_;
    nkKeys_ = {};
    ++menuFrame_;
    ++wcFrame_;
    if (!wcLeaving_ && in.accept) { beep(kPage); wcLeaving_ = true; }
    if (!wcLeaving_) return;
    wcOut_ += 4;
    if (wcOut_ >= 0x80) toModes(kModes);
}

// Screen 20, state 3 (F_24fec4): the information's part 10, its first message.
// Menu 20's state 0: with a new car (0x1e2ba2b at 1), what its presentation needs is read
// behind NOW LOADING first (states 1 and 2).
void Game::toReport() {
    // State 0: the menus' tune (track 4) first.
    if (audio_.music.file() != kMenuTune.file) audio_.music.play(kMenuTune.file, float(kMenuTune.level) / 65536 * kMusicLevel);
    if (saved_.newCarFlag == 1 && menus_.ready()) {
        loader_.finish();
        readPresent();
        toLoading([this] { reportScreen(); });
        loadPlain_ = true;
        return;
    }
    reportScreen();
}

void Game::reportScreen() {
    toScreen(kReport);
    rpState_ = 4;
    rpTalking_ = false;
    rpMessage_ = 1;
    rpPage_ = rpEvent_ = rpDrawFade_ = 0;
    nkKeys_ = {};
}

// State 4 (F_24fef0): the black lifts, the menus' tune is made sure of and, once it has gone,
// the DJ's "status report" (564); the button then tells the next page or line: the team's
// name, its distance, a heading, each event since the last report, and the end (61). State
// 5 (F_250068): the button empties the history and goes on to SELECT GAME MODE.
void Game::reportFrame() {
    if (screen_ != kReport) return;
    const Input in = nkKeys_;
    nkKeys_ = {};
    ++menuFrame_;
    rpDrawFade_ = 0;
    if (rpState_ == 4) {
        if (!rpTalking_) {
            // F_25a2d0: 2 at its first step, 1 once clear.
            rpFade_ -= 4;
            rpDrawFade_ = rpFade_;
            int r = 0;
            if (rpFade_ == 0) { rpFade_ = 128; r = 1; }
            else if (rpFade_ == 124) r = 2;
            if (r == 1) { rpTalking_ = true; se(564); }
            if (r == 2) {
                if (audio_.music.file() != kMenuTune.file) audio_.music.play(kMenuTune.file, float(kMenuTune.level) / 65536 * kMusicLevel);
                rpAt_ = -3;
                rpCount_ = rpEvent_ = 0;
                if (saved_.eventCount == 0) saved_.addEvent(58, 0, 0, 0);
            }
        }
        if (rpTalking_ && in.accept) {
            beep(kPage);
            if (menus_.infoMore()) {
                ++rpPage_;
            } else {
                if (++rpAt_ == 0) rpAt_ = 1;
                int next = rpMessage_;
                if (rpAt_ == -2 || rpAt_ == -1) next = rpAt_ + 4;
                else if (rpAt_ - 1 == saved_.eventCount) { next = 61; rpState_ = 5; rpEvent_ = 0; }
                else {
                    menus_.infoAgain();
                    rpEvent_ = rpAt_;
                    next = saved_.events[std::clamp(rpAt_ - 1, 0, SaveData::kEvents - 1)].type;
                }
                // F_251300 begins the pages again only for another message.
                if (next != rpMessage_) rpPage_ = 0;
                rpMessage_ = next;
            }
        }
    } else if (rpState_ == 5 && rpTalking_ && in.accept) {
        beep(kChoose);
        audio_.voices.silence();
        rpAt_ = 0;
        saved_.clearEvents();
        menus_.resetPanel();
        // State 6 on, with the new car (or engine) read.
        if (saved_.newCarFlag == 1 && (present_.carRead || present_.engineRead)) { toPresent(); return; }
        toModes(kModes);
        return;
    }
    if (++rpCount_ == 80) beep(kRound);
}

// F_24d458 (from F_214678 as a race is left): the player's distance, but not in a VS race or
// RIDGE CITY FM's run, is added to the team's; past 999 km once, event 55; past 3,000 km with
// two Grand Prix won in turn (0x1e2b9be >= 2), PAC-MAN's car (event 56); past 765 km, more of
// RIDGE CITY FM's songs (52).
void Game::countDriven() {
    if (drivenCounted_) return;
    drivenCounted_ = true;
    if (radio_ || replay_) return;
    saved_.drive(uint32_t(std::max(0.f, v_.metres)));
}

void Game::readSlots() {
    for (int k = 0; k < kSaveSlots; ++k) {
        SaveData s;
        Menus::SaveFiles::File& f = slots_[k];
        f = {};
        f.used = saveSlot(k).load(s);
        if (!f.used) continue;
        f.team = s.team[0] ? std::string(s.team) : disc_.text(kDefaultName);
        f.difficulty = s.difficulty;
        f.metres = uint32_t(s.metres);
        // As RECORD counts them (F_286c50).
        for (int i = 0; i < kCarCount; ++i)
            if (s.has(i)) {
                ++f.engines;
                f.cars += i % 3 != 2;
            }
    }
}

void Game::leaveTo(Screen s) {
    if (s == kModes) {
        toModes(kModes);
        if (audio_.music.file() != kMenuTune.file) audio_.music.play(kMenuTune.file, float(kMenuTune.level) / 65536 * kMusicLevel);
    } else if (s == kEnding) toEnding();
    else if (s == kAward) toAwardAsk();
    else if (s == kSaveAsk) toSaveAsk();
    else if (s == kWelcome) toWelcome();
    else if (s == kReport) toReport();
    else toScreen(s);
}

// SELECT SAVE FILE / SELECT LOAD FILE: up and down choose of the three, once the choice has
// slid 18 frames; a file to be saved over is asked about first.
void Game::toSaveFiles(bool load, Screen back, Screen done) {
    toScreen(kSaveFiles);
    sfLoad_ = load;
    sfBack_ = back;
    sfDone_ = done;
    sfState_ = 0;
    sfAt_ = lastSlot_;
    sfCount_ = 18;
    sfIn_ = sfFade_ = 0x80;
    sfOut_ = sfTimer_ = 0;
    sfAsk_ = -1;
    sfOk_ = false;
    sfInfo_ = kCardChecking;
    readCubes();
    readSlots();
    nkKeys_ = {};
}

void Game::saveFilesFrame() {
    if (screen_ != kSaveFiles) return;
    const Input in = nkKeys_;
    nkKeys_ = {};
    const bool ok = in.accept || in.start;
    if (sfCount_ < 0x7fff) ++sfCount_;
    loader_.poll();  // the cubes
    if (filesShown()) turnCubes();
    if (sfPrompt_ < 0x7fff && sfState_ != 3) ++sfPrompt_;
    if (sfState_ == 8) ++sfTimer_;
    sfFade_ = 0;
    switch (sfState_) {
    case 0:
        if (loader_.busy()) { sfFade_ = 0x80; break; }
        sfIn_ -= 4;
        sfFade_ = sfIn_;
        if (sfIn_ > 0) break;
        // Saving with none of the three files there is a card without this game's data: the
        // original asks to make room for it first.
        if (!sfLoad_ && !slots_[0].used && !slots_[1].used && !slots_[2].used) { sfState_ = 7; sfAsk_ = 0; sfPrompt_ = 0; sfInfo_ = kCardCreate; }
        else { sfState_ = 1; sfInfo_ = sfLoad_ ? kCardPickLoad : kCardPickSave; }
        break;
    case 7:
        if (in.left || in.right) { sfAsk_ ^= 1; beep(kMove); }
        else if (ok && sfAsk_ == 0) { beep(kChoose); sfAsk_ = -1; sfState_ = 8; sfPrompt_ = sfTimer_ = 0; sfInfo_ = kCardSaving; }
        else if (ok) { beep(kBack); sfAsk_ = -1; sfState_ = 5; }
        break;
    case 8:
        if (++sfTimer_ < 90) break;
        sfState_ = 1;
        sfCount_ = 18;
        sfInfo_ = kCardPickSave;
        break;
    case 1:
        if (sfCount_ >= 18 && (in.up || in.down)) {
            sfAt_ = (sfAt_ + (in.down ? 1 : kSaveSlots - 1)) % kSaveSlots;
            sfCount_ = 0;
            sfInfo_ = sfLoad_ ? kCardPickLoad : kCardPickSave;
            beep(kMove);
        } else if (ok && sfLoad_ && !slots_[sfAt_].used) {
            se(kRefused);
            sfInfo_ = kCardEmpty;
        } else if (ok) {
            beep(kChoose);
            if (sfLoad_) { sfState_ = 3; sfTimer_ = 0; sfInfo_ = kCardChecking; }
            else if (slots_[sfAt_].used) { sfState_ = 2; sfAsk_ = 0; sfPrompt_ = 0; sfInfo_ = kCardAskOver; }
            else { sfState_ = 3; sfTimer_ = sfPrompt_ = 0; sfInfo_ = kCardSaving; }
        } else if (in.back) {
            beep(kBack);
            sfState_ = 5;
        }
        break;
    case 2:
        if (in.left || in.right) { sfAsk_ ^= 1; beep(kMove); }
        else if (ok && sfAsk_ == 0) { beep(kChoose); sfAsk_ = -1; sfState_ = 3; sfTimer_ = sfPrompt_ = 0; sfInfo_ = kCardSaving; }
        else if (ok || in.back) { beep(kBack); sfAsk_ = -1; sfState_ = 1; sfInfo_ = kCardPickSave; }
        break;
    case 3:
        ++sfPrompt_;
        // Written after a second, as the original's card takes its time; it has all three
        // files read before it shows them.
        if (++sfTimer_ < (sfLoad_ ? 1 : 60)) break;
        if (sfLoad_) {
            SaveData s;
            sfOk_ = saveSlot(sfAt_).load(s);
            if (sfOk_) {
                useSave(s);
                restore();
                teamReady_ = true;
                lastSlot_ = sfAt_;
            }
            sfInfo_ = sfOk_ ? kCardLoaded : kCardLoadFailed;
        } else {
            keep();
            sfOk_ = saveSlot(sfAt_).save(saved_);
            if (sfOk_) {
                savedRead_ = teamReady_ = true;
                lastSlot_ = sfAt_;
            }
            readSlots();
            sfInfo_ = sfOk_ ? kCardSaved : kCardSaveFailed;
        }
        sfState_ = 4;
        sfPrompt_ = 0;
        break;
    case 4:
        if (ok || in.back) {
            beep(kChoose);
            if (sfOk_) sfState_ = 6;
            else { sfState_ = 1; sfInfo_ = sfLoad_ ? kCardPickLoad : kCardPickSave; }
        }
        break;
    default:
        sfOut_ += 4;
        sfFade_ = sfOut_;
        if (sfOut_ >= 0x80) leaveTo(sfState_ == 6 ? sfDone_ : sfBack_);
        break;
    }
}

}  // namespace rrv
