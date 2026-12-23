// RIDGE CITY FM: OPTIONS' radio, the original's screen 11 (F_291ef8). Its time of day is
// chosen (F_291cf8), then the rivals run a course on their own (race type 8 with 0x1dbe52c
// set: F_218fb0, F_219200) while the DJ (F_2a5378) plays the disc's songs and talks between
// them. Each function below keeps the original's order of what it does.
#include <algorithm>
#include <cstdio>
#include <cstdlib>
#include <cstring>

#include "data/bytes.h"
#include "game/game.h"

namespace rrv {

namespace {
// F_2a3a80's programs (0x311298), 20 bytes each: the track, the first words' clip
// (8015 on), the frames of the song, the talks after it, what opens it.
constexpr uint32_t kPrograms = 0x311298;
// The songs' names (0x311480), 248 bytes each: +4 the program's number from 1, +8 "Artist / "Title"".
constexpr uint32_t kSongNames = 0x311480;
constexpr int kSongNameCount = 20;
// F_29b4d8's levels of the tracks (0x1e34f58), by track - 1. F_2a0730 takes 39's and 41's
// from the second, 40's from the fifth.
constexpr uint16_t kTrackLevel[23] = {0xffff, 0xffff, 0xd8ef, 0xcb66, 0xc340, 0xb055, 0xd8ef, 0xd2ff, 0xffff, 0xcb58, 0xb4c4, 0xd03e,
                                      0xd34f, 0xa4e4, 0xffff, 0xee48, 0xa5a8, 0xffff, 0xee48, 0xffff, 0xffff, 0xc158, 0xffff};
int trackLevel(int track) {
    if (track >= 1 && track <= 23) return kTrackLevel[track - 1];
    return track == 40 ? kTrackLevel[4] : kTrackLevel[1];
}
// 0x1d72350's groups as they start: the cars (0xb17b), the talk (0x8e23), the music (0xb53b).
constexpr float kGroupLevel[3] = {0xb17b, 0x8e23, 0xb53b};
// F_2a40cc: the talk at four fifths of its level. The port's steady sounds stand at the
// cars' level (0xb17b): the DJ's are played that much under it.
constexpr int kTalkVolume = int(65535.0 * 0x8e23 * 0.8 / 0xb17b);
constexpr int kPairPitch = 0x3b44;           // F_29fb80's
constexpr int kStreamNote = 62 << 8 | 68;    // 0xeb3 (F_2a0568): 44.1 kHz
constexpr int kTalkFile = 1131, kFirstTalk = 8015, kTalks = 70;
constexpr int kFollowFrames = 20 * 60;       // a car is followed so long, then the next (this port's own)
constexpr int kMusicLevelOf = 0xb53b;        // the music group's own level, the port's 1

// F_2a39d0 and F_2a3a08: the next and the one before, over those open.
// (0x1e2dcbc: SaveData::songsOpen).
int programs(int open) { return open == 13 ? 17 : open == 14 ? 18 : 14; }
int nextProgram(int p, int open) { return p + 1 >= programs(open) ? 0 : p + 1; }
int programBefore(int p, int open) { return p - 1 < 0 ? programs(open) - 1 : p - 1; }

// F_2a3878: 0..n-1 in an order of chance.
void shuffle(uint8_t* to, int n) {
    for (int i = 0; i < n; ++i) to[i] = uint8_t(i);
    for (int i = n - 1; i > 0; --i) std::swap(to[i], to[std::rand() % (i + 1)]);
}
}  // namespace

// ---- SELECT TIME OF DAY (screen 11) ----

void Game::toFmTime() {
    toScreen(kFmTime);
    fmState_ = 0;
    fmIn_ = fmFade_ = 0x80;
    fmCount_ = 10;
    fmPressed_ = -1;
    fmKeys_ = {};
    if (opCount_ < 100) opCount_ = 130;  // not by the list
    opState_ = 1;
    optionChoice_ = kRadio;
}

void Game::fmTimeFrame() {
    if (screen_ != kFmTime) return;
    const Input in = fmKeys_;
    fmKeys_ = {};
    fmFade_ = 0;
    ++fmCount_;
    stepOptionCount(fmState_ == 3);
    if (fmState_ == 0) {
        fmIn_ -= 4;
        fmFade_ = fmIn_;
        if (fmIn_ <= 0) fmState_ = 1;
    } else if (fmState_ == 1) {
        if (in.left || in.right) {
            fmTime_ = (fmTime_ + (in.right ? 1 : 2)) % 3;
            fmPressed_ = in.right;
            fmCount_ = 0;
            beep(kMove);
        }
        if (in.accept || in.start) {
            beep(kChoose);
            fmState_ = 2;
            fmIn_ = 0;
        } else if (in.back) {
            beep(kBack);
            fmState_ = 3;
            fmIn_ = 0;
        }
    } else {
        fmIn_ += 4;
        fmFade_ = fmIn_;
        if (fmIn_ >= 0x80) {
            if (fmState_ == 2) startFm();
            else fromOptionPage();
        }
    }
}

// ---- The run ----

// The original's run is always on course 2 (F_213c20). This port's goes to any that has the
// time of day chosen, another each time where there is another, as the original's
// demonstrations go round the courses (F_218e70).
int Game::pickFmCourse() const {
    std::vector<int> can;
    for (int c = 0; c < SaveData::kCourses; ++c)
        if (c != fmCourse_ && Ambience::validTime(c, fmTime_)) can.push_back(c);
    if (can.empty()) return Ambience::validTime(fmCourse_, fmTime_) ? fmCourse_ : kFmCourse;
    return can[size_t(uint32_t(frame_ * 1103515245u + 12345u) >> 16) % can.size()];
}

// Race type 8's table for the course (35 + course on from 104). Two courses' have but one
// car: course 2's eleven run there.
bool Game::readFmRivals(std::vector<uint8_t>& f) {
    auto read = [&](int course) { return disc_.load(kFmRivals + course, f) && f.size() >= 4 + 276 * size_t(kFmCars) && int(u32(f.data())) >= kFmCars; };
    return read(fmCourse_) || read(kFmCourse);
}

// F_291ef8: 0x1dbe53c the time chosen, race type 8, 0x1dbe52c 1. No laps to end it, no
// player's car.
void Game::startFm(int course) {
    if (fmFrom_ < 0) fmFrom_ = courseId_;
    fmCourse_ = Ambience::validTime(course, fmTime_) ? course : pickFmCourse();
    fmMode_ = mode_;
    mode_ = kFreeRun;  // no laps to finish, no time, no records
    radio_ = true;
    for (auto& b : djBanks_) b.reset();
    loadRaceThen(fmCourse_, carId_, fmTime_, true, [this] { fmRun(); });
    // The DJ's (F_2a35b8, read in the show's states 0 to 2): the opening's pair by the time
    // of day, 52-55, 56-59; and the 70 talks of file 1131, 8015 on (F_2a0170).
    auto banks = std::make_shared<std::array<std::shared_ptr<Bank>, 5>>();
    auto engines = std::make_shared<std::vector<CarSound::Engine>>();
    const int time = fmTime_;
    loader_.add({[this, banks, engines, time] {
                     const int files[4] = {time == 2 ? 995 : 991, time == 2 ? 997 : 993, 999, 1001};
                     for (int k = 0; k < 4; ++k) {
                         auto b = std::make_shared<Bank>();
                         if (b->load(disc_, files[k])) (*banks)[size_t(k)] = b;
                     }
                     std::vector<uint8_t> f;
                     auto s = std::make_shared<Bank>();
                     s->first = kFirstTalk;
                     if (disc_.load(kTalkFile, f) && f.size() >= 4 * (kTalks + 2) && u32(f.data()) == kTalks)
                         for (int k = 0; k < kTalks; ++k) {
                             const size_t from = u32(&f[4 * size_t(k + 1)]), to = u32(&f[4 * size_t(k + 2)]);
                             if (from <= to && to <= f.size()) s->addStream(&f[from], to - from, kStreamNote);
                             else s->addStream(nullptr, 0, kStreamNote);
                         }
                     (*banks)[4] = s;
                     // The car the camera follows is heard, and it may be any: all their engines.
                     std::vector<uint8_t> r;
                     if (readFmRivals(r))
                         for (size_t k = 0; k < size_t(kFmCars); ++k) {
                             Rival::Entry e;
                             engines->emplace_back();
                             if (!e.load(&r[4 + 276 * k], 276)) continue;
                             const int m = e.model;
                             CarSound::readEngine(disc_, m < 12 ? m / 2 * 3 + m % 2 : m < 17 ? m + 6 : 23, engines->back());
                         }
                     return true;
                 },
                 [this, banks, engines] {
                     fmEngines_ = std::move(*engines);
                     for (size_t k = 0; k < 5; ++k) djBanks_[k] = (*banks)[k];
                     return true;
                 }});
}

// F_218fb0: racing at once (0x1dbe980 3, no countdown), the replay's cameras (0x1dbf418).
void Game::fmRun() {
    if (rivals_.empty()) { leaveFm(); return; }
    audio_.music.play(-1, 0);
    state_ = Race;
    go_ = true;
    countdownFrame_ = 0;
    replayView_ = 0;
    fmFollow(0);
    const int want = djWant_ < programs(saved_.songsOpen) ? djWant_ : 0;  // another file may have fewer open
    dj_ = Dj{};
    djWant_ = want;
    for (int g = 0; g < 3; ++g) djGroups_[g] = {kGroupLevel[g], kGroupLevel[g], kGroupLevel[g], 0, 0};
    fmKeys_ = {};
}

// The car followed: its place, its engine and a new shot of the cameras.
void Game::fmFollow(int car) {
    const int n = int(rivals_.size());
    fmCar_ = (car + n) % n;
    fmHeld_ = 0;
    v_ = rivals_[size_t(fmCar_)].car;
    view_ = {v_.rot.x, v_.rot.y, 0};
    follow();
    cameras_.reset();
    hearView_ = -1;
    if (size_t(fmCar_) < fmEngines_.size()) sound_.useEngine(audio_.voices, fmEngines_[size_t(fmCar_)]);
}

void Game::fmFrame() {
    const Input in = fmKeys_;
    fmKeys_ = {};
    // L and R, or the time being up, until the DJ says goodbye.
    if (dj_.show != 6 && dj_.out < 0) {
        const int by = in.key == Settings::kR ? 1 : in.key == Settings::kL ? -1 : ++fmHeld_ >= kFollowFrames ? 1 : 0;
        if (by) fmFollow(fmCar_ + by);
    }
    djFrame(in);
    for (DjGroup& g : djGroups_) {
        if (g.at >= g.frames) { g.level = g.to; continue; }
        ++g.at;
        g.level = g.from + (g.to - g.from) * float(g.at) / float(g.frames);
    }
    // F_219200: once the DJ has said goodbye, 120 frames to leaving.
    if (dj_.out >= 0 && --dj_.out < 0) leaveFm();
}

void Game::leaveFm() {
    djStop();
    for (auto& b : djBanks_) b.reset();
    audio_.music.play(-1, 0);
    radio_ = false;
    mode_ = Mode(fmMode_);
    entries_.clear();
    rivals_.clear();
    fmCar_ = 0;
    fmEngines_.clear();
    if (carId_ >= 0) sound_.loadCar(disc_, carId_);  // the player's engine again
    toMenu();
    toOptions(kRadio);
}

// ---- The DJ ----

// F_2a5378, each frame of the run.
void Game::djFrame(const Input& in) {
    Dj& d = dj_;
    ++d.frames;
    // F_2a4448: the words come in over 60 frames, then the panel over 15; and go back so.
    if (d.fadeBy > 0) {
        if (d.fade == 60) {
            if (d.panel < 15) ++d.panel;
            else d.fadeBy = 0;
        } else if ((d.fade += d.fadeBy) >= 60) {
            d.fade = 60;
            d.fadeWords = false;
        }
    } else if (d.fadeBy < 0) {
        if (d.panel > 0) --d.panel;
        else if (d.fade == 0) d.fadeBy = 0;
        else if ((d.fade += d.fadeBy) <= 0) {
            d.fade = 0;
            d.fadeWords = false;
        }
    }
    // F_2a4a58's arrows, swelling when pressed: by 3, 5, 6, 6, 5, 3, 0.
    for (int k = 0; k < 2; ++k)
        if (d.arrow[k] != 0 || d.arrowBy[k] > 0) {
            d.arrow[k] += d.arrowBy[k]--;
            if (d.arrow[k] == 0) d.arrowBy[k] = 0;
        }
    if (d.state == 20) return;  // over: the run leaves
    if (d.state == 0) {
        d.state = 10;
        d.shown = true;
    }
    if (in.back && d.show >= 3) djQuit();
    if (in.start) d.repeat = !d.repeat;
    if (in.up || in.down) d.shown = !d.shown;
    const int got = djShow(djWant_);
    if (got >= 0) {
        djWant_ = got;
        if (in.left) {
            const int p = djSkip(-1);
            if (p >= 0) djWant_ = p;
            d.arrow[0] = 0;
            d.arrowBy[0] = 3;
        }
        if (in.right) {
            const int p = djSkip(1);
            if (p >= 0) djWant_ = p;
            d.arrow[1] = 0;
            d.arrowBy[1] = 3;
        }
    } else if (got == -99) {
        // State 20: the words gone, the talk's level as it was.
        d.state = 20;
        d.on = false;
        d.out = 120;
    }
}

// F_2a4090: the show, by its state (table 0x32ddc0). Below 0 but -99: nothing to change.
int Game::djShow(int want) {
    Dj& d = dj_;
    switch (d.show) {
    case 3:
        // F_2a40cc: the talk at four fifths, the words to come in, the opening's pair, the
        // talks' two orders.
        d.fadeWords = true;
        d.on = true;
        if (d.fade == 0) d.fadeBy = 1;  // F_2a4410
        djPair(50);
        shuffle(d.order[0], 14);
        shuffle(d.order[1], 15);
        d.show = 4;
        return -1;
    case 4:
        if (!djPairing()) d.show = 5;
        return -1;
    case 5:
        return djProgram(want);
    case 6:
        if (djTalking() || djGroups_[2].at < djGroups_[2].frames) return -1;
        audio_.music.play(-1, 0);
        d.show = 0;
        return -99;
    case 7:
        d.wait = 0;
        d.show = 8;
        return -1;
    case 8:
        if (++d.wait < 90) return -1;
        djSay(57 + d.bye % 3);
        ++d.bye;
        d.show = 9;
        return -1;
    case 9:
        if (!djTalking()) d.show = 5;
        return -1;
    default:
        return -1;
    }
}

// F_2a3a80: a program: its song, the station's pair, then the DJ's talk and on to the next.
int Game::djProgram(int want) {
    Dj& d = dj_;
    if (d.prog != want) {
        djStop();
        audio_.music.play(-1, 0);
        djPlay(want);
        return d.prog;
    }
    const uint8_t* e = disc_.table(kPrograms + uint32_t(20 * d.prog));
    if (!e) return d.prog;
    auto field = [&](int k) { return int(u32(e + 4 * k)); };
    ++d.count;
    auto next = [&](int step) {
        d.step = step;
        d.count = 0;
    };
    switch (d.step) {
    case 0:
        // The song begun (F_2a0a60, F_2a0a80): the words in, the music to 16000, the cars out.
        if (d.fade == 0) d.fadeBy = 1;  // F_2a4410
        djFade(2, 16000, 30);
        djFade(0, 0, 30);
        next(1);
        break;
    case 1:
        if (d.count < 120) break;
        djPair(52);
        next(2);
        break;
    case 2:
        if (djPairing()) break;
        djFade(2, kMusicLevelOf, 120);  // 0x1e35ce4: the music's own level
        if (d.fade == 60) d.fadeBy = -1;  // F_2a4428
        next(3);
        break;
    case 3:
        if (d.count < field(2)) break;
        if (d.repeat) {
            djFade(2, 0, 180);
            next(99);
            break;
        }
        djFade(2, 24000, 120);
        djFade(0, int(kGroupLevel[0]), 120);
        next(4);
        break;
    case 4:
        if (d.count < 120) break;
        djSay(kFirstTalk + field(1));
        next(5);
        break;
    case 6:
        if (d.count < 40) break;
        djSay(8025 + std::rand() % 12);
        next(7);
        break;
    case 8:
        if (d.count < 10) break;
        d.talks = field(3);
        next(12);
        break;
    case 9:
        djSay(8052 + d.order[0][d.orderAt[0]]);
        d.orderAt[0] = (d.orderAt[0] + 1) % 14;
        next(10);
        break;
    case 11:
    case 17:
        if (d.count < (d.step == 11 ? 20 : 50)) break;
        next(d.step + 1);
        break;
    case 12:
        djSay(8037 + d.order[1][d.orderAt[1]]);
        d.orderAt[1] = (d.orderAt[1] + 1) % 15;
        next(13);
        break;
    case 14:
        if (d.count < 20) break;
        next(--d.talks ? 9 : 15);
        break;
    case 15:
        djSay(8066 + std::rand() % 19);
        next(16);
        break;
    case 5:
    case 7:
    case 10:
    case 13:
    case 16:
        if (!djTalking()) next(d.step + 1);
        break;
    case 18:
        djFade(2, 0, 180);
        djSay(57 + d.bye % 3);
        ++d.bye;
        next(19);
        break;
    case 19:
        if (d.count >= 180 && !djTalking()) next(20);
        break;
    case 20:
        djPlay(nextProgram(d.prog, saved_.songsOpen));
        break;
    case 99:
        // Repeated: the song again from its start, under the same words.
        if (d.count < 180) break;
        djFade(2, 0, 0);
        audio_.music.play(-1, 0);
        djPlay(d.prog);
        break;
    default:
        break;
    }
    return d.prog;
}

// F_2a3a48: the program's track, from its start.
void Game::djPlay(int prog) {
    Dj& d = dj_;
    const uint8_t* e = disc_.table(kPrograms + uint32_t(20 * prog));
    const int track = e ? int(u32(e)) : 0;
    if (track > 0) audio_.music.play(track - 1, float(trackLevel(track)) / 65536 * float(kMusicLevelOf) / 65536);
    d.prog = prog;
    d.step = 0;
}

// F_2a3f00 (before) and F_2a3e88 (next): only while a program is on or between two.
int Game::djSkip(int by) {
    Dj& d = dj_;
    if (d.prog < 0 || !(d.show == 5 || d.show >= 7)) return d.prog;
    d.show = 7;
    djStop();
    djFade(2, 0, 120);
    djPlay(by < 0 ? programBefore(d.prog, saved_.songsOpen) : nextProgram(d.prog, saved_.songsOpen));
    return d.prog;
}

// F_2a3750: goodbye (56), the music out over 180 frames.
void Game::djQuit() {
    Dj& d = dj_;
    if (d.show < 2 || d.show == 6) return;
    djStop();
    djFade(2, 0, 180);
    djSay(56);
    d.show = 6;
    d.prog = -1;
}

void Game::djSay(int id) {
    audio_.voices.release(djVoice_);
    const int bank = id >= kFirstTalk ? 4 : id >= 56 ? 3 : id >= 52 ? 2 : id - 50;
    const std::shared_ptr<const Bank>& b = djBanks_[size_t(std::clamp(bank, 0, 4))];
    if (!b || id < b->first || id >= b->first + int(b->waves.size())) return;
    djVoice_ = audio_.voices.play(b, id - b->first, Mixer::kPlain, kTalkVolume, 64, true, true);
}

// F_29fb80: two recordings, one a side (the first on the left), at 0x3b44.
void Game::djPair(int first) {
    for (Voice& v : djPairVoice_) audio_.voices.release(v);
    for (int k = 0; k < 2; ++k) {
        const std::shared_ptr<const Bank>& b = first == 50 ? djBanks_[size_t(k)] : djBanks_[2];
        const int id = first + k;
        if (!b || id < b->first || id >= b->first + int(b->waves.size())) continue;
        djPairVoice_[k] = audio_.voices.play(b, id - b->first, kPairPitch, kTalkVolume, k ? 0 : 127, true, true);
    }
}

void Game::djStop() {
    audio_.voices.release(djVoice_);
    for (Voice& v : djPairVoice_) audio_.voices.release(v);
}

bool Game::djTalking() const { return audio_.voices.sounding(djVoice_); }
bool Game::djPairing() const { return audio_.voices.sounding(djPairVoice_[0]) || audio_.voices.sounding(djPairVoice_[1]); }

// F_294460: a group's level to `level` over `frames` (at once for none).
void Game::djFade(int group, int level, int frames) {
    DjGroup& g = djGroups_[group];
    g.from = g.level;
    g.to = float(level);
    g.frames = std::max(frames, 0);
    g.at = 0;
    if (g.frames == 0) g.level = g.to;
}

// The groups to the mixer: the cars' to the effects' level, the music's to its fade.
void Game::djLevels() {
    audio_.voices.setLevel(djGroups_[0].level / 65536);
    audio_.music.setFade(djGroups_[2].level / kMusicLevelOf);
}

// F_2a50d8's words over the run.
void Game::fmHud() {
    const Dj& d = dj_;
    if (!d.on) return;
    Menus::Radio r;
    r.shown = d.shown;
    r.prog = d.prog;
    r.repeat = d.repeat;
    r.words = d.fadeWords ? float(d.fade) / 60 : 1;
    r.logo = float(d.fade) / 60;
    r.logoOut = d.fadeBy <= 0;
    r.help = float(d.panel) / 15;
    r.frame = d.frames;
    r.arrow[0] = d.arrow[0];
    r.arrow[1] = d.arrow[1];
    if (d.prog >= 0)
        for (int k = 0; k < kSongNameCount; ++k) {
            const uint8_t* e = disc_.table(kSongNames + uint32_t(248 * k));
            if (!e || int(u32(e + 4)) != d.prog + 1) continue;
            // "Artist / "Title"", as F_25c398 parts it.
            const std::string s(reinterpret_cast<const char*>(e + 8), strnlen(reinterpret_cast<const char*>(e + 8), 240));
            const size_t cut = s.find(" / ");
            r.artist = s.substr(0, cut);
            if (cut != std::string::npos) {
                std::string t = s.substr(cut + 3);
                if (!t.empty() && t.front() == '"') t.erase(0, 1);
                if (!t.empty() && t.back() == '"') t.pop_back();
                r.title = t;
            }
            break;
        }
    menus_.radio(r);
}

}  // namespace rrv
