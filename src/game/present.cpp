// The new car's and engine's presentation (issue #57): the original's menu screen 20, states
// 0-2 (read behind NOW LOADING before the STATUS REPORT) and 6-9 (after it), with F_27f318.
// The car is seen through camera shots (file 838 + body) that cross-fade into one another,
// its lamps lit on cue; the engine through its own (file 859 + engine), from black to black.
// Each shot moves a light of its own over the mirroring strips (F_228318, shotLight), the full
// beam flares as in a race (F_228de0) and pop-up lamps rise with its length. GARAGE plays one
// part of it on START (F_27ac28 states 20-27). Left out: state 8's reading again of the menus'
// sounds; the car's words (state 6) are read with the rest, behind NOW LOADING. Not known: how
// bright the original's light pass is (the GS colour of those strips is not decoded); the
// model's own share of mirror is used, as for the engine, and the map is clamped at its edges.
#include <algorithm>
#include <cmath>
#include <cstdio>

#include "data/bytes.h"
#include "game/ease.h"
#include "game/game.h"
#include "game/ps2math.h"

namespace rrv {

namespace {
constexpr uint32_t kCarEntries = 0x303848;
constexpr int kCarShots = 838, kEngineShots = 859, kEngineModels = 586, kVoiceBanks = 933;
constexpr int kNewCar = 750, kNewCarMore = 751, kNewEngine = 752;  // F_2a0170's, in the car's bank
constexpr float kMusicLevel = 0xb53b / 65536.f;
constexpr int kPresentTrack = 2, kPresentLevel = 0xd8ef;  // F_2a0838(3): R5.ALL's track 3
constexpr int kMenuTrack = 3, kMenuLevel = 0xcb66;        // its track 4, the menus'
constexpr int kStageSlot = 16, kCarCount = 27;            // the showroom's first car slot

// F_2297b8.
float wrapAngle(float a) {
    while (a < -3.14159274f) a += 6.28318548f;
    while (a > 3.14159274f) a -= 6.28318548f;
    return a;
}
}  // namespace

// F_229748 / F_22a0c0: 240 bytes a shot; the number of them in the first's third word.
std::vector<Game::Shot> Game::readShots(const std::vector<uint8_t>& f) {
    std::vector<Game::Shot> v;
    if (f.size() < 12) return v;
    const int n = int(u32(&f[8]));
    for (int k = 0; k < n && size_t(k + 1) * 240 <= f.size(); ++k) {
        const uint8_t* r = &f[size_t(k) * 240];
        Game::Shot s;
        s.frames = int(int32_t(u32(r)));
        s.advance = int(int32_t(u32(r + 4)));
        for (int i = 0; i < 25; ++i) {
            s.from[i] = f32(r + 16 + 4 * i);
            s.to[i] = f32(r + 128 + 4 * i);
        }
        v.push_back(s);
    }
    return v;
}

// F_229a80 / F_22a420: the shot `t` frames in, its two ends weighed by how far through it
// is (F_229700, no further than its end); the turns wrapped as F_229818 takes them.
Game::ShotAt Game::shotAt(const Shot& s, int t) {
    const float w = std::min(1.f, s.frames ? float(t) / float(s.frames) : 1.f);
    float p[25];
    for (int i = 0; i < 25; ++i) p[i] = s.from[i] * (1 - w) + s.to[i] * w;
    ShotAt a;
    a.offset = {p[0], p[1], p[2]};
    a.look = {wrapAngle(p[4]), wrapAngle(p[5]), wrapAngle(p[6])};
    a.at = {p[8], p[9], p[10]};
    a.turn = {wrapAngle(p[12]), wrapAngle(p[13]), wrapAngle(p[14])};
    a.lightAt = {p[16], p[17], p[18]};
    a.lightTurn = {wrapAngle(p[20]), wrapAngle(p[21]), wrapAngle(p[22])};
    a.lightSize = p[24];
    return a;
}

// F_229818's eye: RotX then RotY (as the car select's, Game::camera) from straight behind,
// `offset` away from the middle; F_220cd0 turns the world back by the angles (RotY, RotX,
// RotZ, each the other way), so the eye looks along its turn's z, its up -y, rolled first.
// The menus see with 512 (F_25aca0), 16 of theirs a metre.
Camera Game::shotCamera(const ShotAt& a) const {
    const float cx = std::cos(a.look.x), sx = std::sin(a.look.x), cy = std::cos(a.look.y), sy = std::sin(a.look.y);
    const float cz = std::cos(a.look.z), sz = std::sin(a.look.z);
    auto spin = [&](Vec3 v, bool roll) -> Vec3 {
        if (roll) v = {v.x * cz - v.y * sz, v.x * sz + v.y * cz, v.z};
        const Vec3 r{v.x, v.y * cx - v.z * sx, v.y * sx + v.z * cx};
        return {r.x * cy + r.z * sy, r.y, -r.x * sy + r.z * cy};
    };
    const Vec3 eye = spin(a.offset, false) * (1 / 16.f);
    Camera c = viewFrom(eye, eye + spin({0, 0, 1}, true) * 10.f, spin({0, -1, 0}, true), 512);
    c.near = 1 / 16.f;  // the menus' nearest, 1 (F_25aca0's 0x1ddf504), for shots that pass along the body
    return c;
}

// The light the shot moves over the car (F_229818, F_22a118): turned about z, y and x as the
// thing is (F_2c93d0) and placed, it takes the world in the menus' units over its size
// (F_224728 scales the parts by 1/size); the mirroring strips read the showroom's map at the
// x and y they come to, + 0.5 (VU0 micro 0x31ce18 at 42: ST = xy + 0.5, then over w).
Mat4 Game::shotLight(const ShotAt& a) {
    const Mat3 m = turnX(turnY(turnZ({}, -a.lightTurn.z), -a.lightTurn.y), -a.lightTurn.x);
    const float k = a.lightSize > 0 ? 16 / a.lightSize : 0;
    return basis(m.x * k, m.y * -k, m.z * -k, a.lightAt);
}

// Reading what the presentation needs, behind NOW LOADING (states 0-2): the car (the team's
// paint) unless only its engine is new, the engine, the shots, the car's bank of words.
void Game::readPresent() {
    present_ = {};
    const int car = saved_.newCar;
    const uint8_t* e = disc_.table(kCarEntries + uint32_t(12 * std::clamp(car, 0, kCarCount - 1)));
    if (!e) return;
    Present& p = present_;
    p.car = car;
    p.body = int(u16(e));
    p.engine = int(u16(e + 2));
    p.engineOnly = car % 3 == 2 && car < 18;  // the second engines of the EXTRA cars
    r_.clearCars(1);
    r_.clearEngines();
    readStage();  // files 744 and 745, what the car and the engine mirror (F_27e238, F_27e3c0)
    if (!p.engineOnly) {
        const Look look = lookOf(car);
        auto c = std::make_shared<Car>();
        auto shots = std::make_shared<std::vector<uint8_t>>();
        auto ok = std::make_shared<bool>(false);
        loader_.add({[=] {
                         *ok = c->load(disc_, look.model, look.livery, look.rims, 0, line_, look.colours.data(), look.number);
                         disc_.load(kCarShots + p.body, *shots);
                         return true;
                     },
                     [=] {
                         if (!*ok) return true;
                         r_.setCar(*c, kStageSlot);
                         present_.wheelY = f32(&c->info[0x60]) - c->wheelPos[0].y;
                         present_.midZ = (f32(&c->info[0x28]) + f32(&c->info[0x48])) * 0.5f;
                         takeCarShots(*shots);
                         strip(*c);
                         present_.carRead = true;
                         return true;
                     }});
    }
    auto part = std::make_shared<Car::Part>();
    auto tex = std::make_shared<Page>();
    auto shots = std::make_shared<std::vector<uint8_t>>();
    auto bank = std::make_shared<Bank>();
    auto ok = std::make_shared<bool>(false);
    const int voices = kVoiceBanks + 2 * int(u16(e + 4));
    loader_.add({[=] {
                     *ok = Car::loadAward(disc_, kEngineModels + 2 * p.engine, *part, *tex);
                     disc_.load(kEngineShots + p.engine, *shots);
                     if (!bank->load(disc_, voices)) bank->waves.clear();
                     return true;
                 },
                 [=] {
                     if (*ok) r_.setEngine(*part, *tex, 0);
                     present_.engineShots = readShots(*shots);
                     present_.bank = bank;
                     present_.engineRead = *ok;
                     return true;
                 }});
}

// The car's shots, and the cues after them: their count, the lamps as they start, then four
// bytes each (the frame, which lamp, how).
void Game::takeCarShots(const std::vector<uint8_t>& shots) {
    present_.carShots = readShots(shots);
    present_.cues.clear();
    const size_t at = present_.carShots.size() * 240;
    if (at + 4 > shots.size()) return;
    const int n = shots[at];
    for (int k = 0; k < 3; ++k) present_.lampStart[k] = shots[at + 1 + size_t(k)];
    for (int i = 0; i < n && at + 8 + size_t(i) * 4 <= shots.size(); ++i) {
        const uint8_t* q = &shots[at + 4 + size_t(i) * 4];
        present_.cues.push_back({int(u16(q)), q[2], q[3]});
    }
}

// F_229748 and F_22a0c0: a part's frames, the car's by how far each shot moves on.
int Game::presentLength() const {
    int n = 0;
    if (present_.part == 1)
        for (const Shot& s : present_.carShots) n += s.advance;
    else
        for (const Shot& s : present_.engineShots) n += s.frames;
    return n;
}

void Game::presentSay(int id) {
    const Present& p = present_;
    audio_.voices.release(voice_);
    if (!p.bank || id < p.bank->first || id >= p.bank->first + int(p.bank->waves.size())) return;
    voice_ = audio_.voices.play(p.bank, id - p.bank->first, Mixer::kPlain, 65535, 64, true);
}

void Game::presentMusic() {
    if (audio_.music.file() != kPresentTrack) audio_.music.play(kPresentTrack, float(kPresentLevel) / 65536 * kMusicLevel);
}

// State 5's decide with a new car: the car first, or the engine alone.
void Game::toPresent() {
    toScreen(kPresent);
    Present& p = present_;
    p.part = p.engineOnly || !p.carRead ? 2 : 1;
    p.frame = 0;
    p.faded = 0;
    p.after = 0;
    p.in = 128;
    p.out = 0;
    nkKeys_ = {};
}

// F_228898 / F_228940: the lamps as the shots begin, at once; F_229b80's cues on their frame;
// F_228a40 each frame after, toward their marks by 32 of 255. The full beam's length (0x24, of
// the model's at 0x2f41f0, here 0 to 1) grows by a sixteenth before its light comes up, and
// goes once its light is down. The flasher (4) no cue sets.
void Game::presentLamps() {
    Present& p = present_;
    PresentLamps& l = p.lamps;
    if (p.frame == 0) {
        l = {};
        l.head = p.lampStart[0];
        l.brake = p.lampStart[1];
        l.aux = p.lampStart[2];
        l.beam = l.head == 2 ? 1.f : 0.f;
        l.hi = l.head == 2 ? 255 : 0;
        l.lo = l.head ? 255 : 0;
        l.tail = l.brake ? 255 : l.head ? 48 : 0;
        l.stop = l.brake ? 255 : 0;
        l.night = l.aux ? 255 : 0;
        return;
    }
    for (const Cue& c : p.cues) {
        if (c.frame != p.frame) continue;
        if (c.lamp == 0) l.head = c.how;
        else if (c.lamp == 1) l.brake = c.how;
        else if (c.lamp == 2) l.aux = c.how;
    }
    auto clamp = [](int v) { return std::clamp(v, 0, 255); };
    if (l.head == 2) {
        if (l.beam < 1) l.beam += 1 / 16.f;
        else l.hi += 32;
    } else {
        if (l.hi != 0) l.hi -= 32;
        else l.beam -= 1 / 16.f;
    }
    l.lo += l.head ? 32 : -32;
    if (l.brake) {
        l.tail += 32;
        l.stop += 32;
    } else {
        if (!l.head) l.tail -= 32;
        else if (l.tail < 48) l.tail = std::min(l.tail + 32, 48);
        else if (l.tail > 48) l.tail = std::max(l.tail - 32, 48);
        l.stop -= 32;
    }
    l.night += l.aux ? 32 : -32;
    l.hi = clamp(l.hi), l.lo = clamp(l.lo), l.tail = clamp(l.tail), l.stop = clamp(l.stop), l.night = clamp(l.night);
    l.beam = std::clamp(l.beam, 0.f, 1.f);
}

// The shots of the frame (F_229b80): the one being shown, from the first whose time
// (its first word) has not run out, each beginning when the one before moves on (its second);
// and, once it has moved on, the next under it while it fades away.
void Game::presentShots(int t, int& cur, int& curAt, int& next, int& nextAt, float& alpha) const {
    const std::vector<Shot>& s = present_.carShots;
    const int n = int(s.size());
    cur = next = -1;
    curAt = nextAt = 0;
    alpha = 1;
    int start = 0, k = 0;
    for (; k < n; ++k) {
        if (!s[size_t(k)].frames) continue;
        if (t < start + s[size_t(k)].frames) break;
        start += s[size_t(k)].advance;
    }
    if (k >= n) return;
    cur = k;
    curAt = t - start;
    const Shot& c = s[size_t(k)];
    if (t < start + c.advance) return;
    int from = start + c.advance, j = k + 1;
    for (; j < n; ++j) {
        if (!s[size_t(j)].frames) continue;
        if (t < from + s[size_t(j)].frames) break;
        from += s[size_t(j)].advance;
    }
    if (c.frames != c.advance) {
        const int over = c.frames - c.advance;
        alpha = float(over - std::max(0, curAt - c.advance)) / float(over);
    }
    if (j >= n) return;
    next = j;
    nextAt = t - from;
}

// F_27f318's parts, then states 7-9: the music down over 120 frames, the menus' sounds
// read again, 120 frames from the end, SELECT GAME MODE.
void Game::presentFrame() {
    if (screen_ != kPresent) return;
    const Input in = nkKeys_;
    nkKeys_ = {};
    Present& p = present_;
    if (p.part == 1) {
        // GARAGE's state 21 says nothing (F_27f318 skips 750 and 751 there).
        if (p.frame == 0) {
            presentMusic();
            if (!p.demo) presentSay(kNewCar);
            p.saidMore = p.demo;
        }
        if (!p.saidMore && !audio_.voices.sounding(voice_)) {
            presentSay(kNewCarMore);
            p.saidMore = true;
        }
        if (in.start || p.frame >= presentLength()) {
            // F_2296e0, F_228898; the part is 2, which GARAGE's state 21 waits for (state 22).
            if (p.demo) { backFromDemo(); return; }
            p.part = 2;
            p.frame = 0;
            return;
        }
        presentLamps();
        p.shown = p.frame;
        ++p.frame;
        return;
    }
    if (p.part == 2) {
        if (p.frame == 0) {
            presentMusic();
            audio_.voices.release(voice_);
            if (!p.demo) presentSay(kNewEngine);  // not in GARAGE's state 26
        }
        // F_25a2d0 until the black has gone (0x1e2f068 at 1); F_25a210 once START is pressed or
        // 32 frames are left, and on until black (2); then the flag is down (F_27f600).
        const int length = presentLength();
        p.fadeIn = p.fadeOut = 0;
        if (p.faded == 0) {
            p.in -= 4;
            p.fadeIn = p.in;
            if (p.in <= 0) { p.in = 128; p.faded = 1; }
        }
        if (p.faded == 2 || in.start || p.frame >= length - 32) {
            p.out += 4;
            p.fadeOut = p.out;
            if (p.out >= 128) {
                p.out = 0;
                saved_.newCarFlag = 0;
                p.faded = 0;
                p.part = 3;
                audio_.voices.release(voice_);
                if (p.demo) backFromDemo();  // GARAGE's state 27
                return;
            }
            p.faded = 2;
        }
        p.shown = std::min(p.frame, std::max(0, length - 1));
        p.frame = p.shown + 1;
        return;
    }
    // States 7-9 (F_298b38(2, 120), the reading, then F_298b58(2, 1)).
    ++p.after;
    if (p.after <= 120) audio_.music.setFade(1 - float(p.after) / 120);
    if (p.after < 121) return;
    audio_.music.setFade(1);
    if (audio_.music.file() != kMenuTrack) audio_.music.play(kMenuTrack, float(kMenuLevel) / 65536 * kMusicLevel);
    r_.clearCars(1);
    r_.clearEngines();
    present_ = {};
    toModes(kModes);
}

// ---- GARAGE's PRESS START FOR DEMO (F_27ac28 states 20-27) ----

// START on the cars' view (state 17): state 20, the car GARAGE shows and its shots (F_27f318
// from 0x1e2f05c = -2, F_27e238), the car's part alone. On the engines' (16): state 24, the
// music stopped and the presentation's held (F_2a0ac0, F_298b58(2, 1), F_2a0838(3, 1)), then
// 25, the engine's shots (from -1, F_27e3c0) and GARAGE's engine (F_22a108, F_22a110), the
// engine's part alone. The view stays behind NOW LOADING meanwhile.
void Game::toGarageDemo() {
    const int at = std::clamp(showAt_, 0, int(showing_.size()) - 1);
    const int car = showing_[size_t(at)];
    const uint8_t* e = disc_.table(kCarEntries + uint32_t(12 * std::clamp(car, 0, kCarCount - 1)));
    if (!e) return;
    beep(kChoose);  // F_29fb60(2)
    present_ = {};
    Present& p = present_;
    p.demo = true;
    p.car = car;
    p.body = int(u16(e));
    p.engine = int(u16(e + 2));
    garageDemoCount_ = 0;
    if (show_ == Menus::kShowCar) {
        garageDemo_ = 20;
        p.carSlot = kShowroomSlot + at;
        if (size_t(at) < showroomCars_.size()) {
            p.wheelY = showroomCars_[size_t(at)].wheelY;
            p.midZ = showroomCars_[size_t(at)].midZ;
            p.carRead = showroomCars_[size_t(at)].look.model >= 0;
        }
        auto shots = std::make_shared<std::vector<uint8_t>>();
        loader_.add({[=] { disc_.load(kCarShots + p.body, *shots); return true; },
                     [=] { takeCarShots(*shots); return true; }});
    } else {
        garageDemo_ = 24;
        p.engineSlot = size_t(at) < showSlot_.size() ? showSlot_[size_t(at)] : 0;
        audio_.music.play(-1, 0);
        audio_.music.setFade(1);
        audio_.music.play(kPresentTrack, float(kPresentLevel) / 65536 * kMusicLevel, true, 0, true);
    }
}

void Game::garageDemoFrame() {
    ++garageDemoCount_;
    Present& p = present_;
    if (garageDemo_ == 24) {
        // F_2a0a60: the held tune is ready here at once.
        garageDemo_ = 25;
        auto shots = std::make_shared<std::vector<uint8_t>>();
        loader_.add({[=] { disc_.load(kEngineShots + p.engine, *shots); return true; },
                     [=] {
                         present_.engineShots = readShots(*shots);
                         present_.engineRead = !present_.engineShots.empty();
                         return true;
                     }});
        return;
    }
    if (!loader_.poll() || loader_.busy()) return;
    const int was = garageDemo_;
    garageDemo_ = 0;
    if (was == 20) {
        // 0x1e2f05c at -1: F_27e178, F_2a0ac0, F_298b58(2, 1); state 21, the car's part.
        if (!p.carRead || p.carShots.empty()) { present_ = {}; return; }
        audio_.music.play(-1, 0);
        audio_.music.setFade(1);
        toPresent();
        p.part = 1;
    } else {
        // 0x1e2f05c at 0: state 26, the engine's part, the held tune heard (F_2a0a80).
        audio_.music.start();
        if (!p.engineRead) { present_ = {}; return; }
        toPresent();
        p.part = 2;
    }
}

// States 22 and 27: the music down over 120 frames (F_298b38(2, 120)), back to the view it
// came from, which fades in (F_25a2d0); the menus' tune once 0x1e2f0a0 is back at 0.
void Game::backFromDemo() {
    audio_.voices.release(voice_);
    present_ = {};
    toScreen(kGarageView);
    fa_ = {};
    nkKeys_ = {};
    garageTune_ = -120;
}

// L27b774: down over the 120 frames, then F_298b58(2, 1) and the menus' tune (F_2a0838(4)).
void Game::tuneAfterDemo() {
    audio_.music.setFade(float(-garageTune_) / 120);
    if (++garageTune_ != 0) return;
    audio_.music.setFade(1);
    if (audio_.music.file() != kMenuTrack) audio_.music.play(kMenuTrack, float(kMenuLevel) / 65536 * kMusicLevel);
}

// F_27e178's light, set as the engine is read and kept for both.
static CarLight presentLight() {
    const Vec3 dir[3] = {{2, 2, -2}, {2, 2, 2}, {-2, 2, -2}};
    const Vec3 col[3] = {{0.5f, 0.5f, 0.4f}, {0.3f, 0.3f, 0.28f}, {0.2f, 0.2f, 0.17f}};
    CarLight l;
    for (int k = 0; k < 3; ++k) { l.to[k] = toView(norm(dir[k]) * -1); l.colour[k] = col[k]; }
    l.ambient = {0.25f, 0.25f, 0.3f};
    return l;
}

// One shot of the car: where it stands and how it is turned (F_201540, from the shot's third
// and fourth), stood on its wheels about its middle as the showroom has it.
void Game::drawPresentCar(const ShotAt& a) {
    const Mat3 m = bodyToWorld(a.turn);
    const Vec3 x = toView(m.x), y = toView(m.y) * -1, z = toView(m.z) * -1;
    CarPose p;
    p.world = basis(x, y, z, toView(a.at * (1 / 16.f)) + y * present_.wheelY + z * present_.midZ);
    p.light = presentLight();
    // F_228318 lays the map over every mirroring strip by the model's own share of it, as the
    // engine's (drawEngine at 1); the showroom's {0, ...} mirrors nothing.
    p.reflection = {1, 1.f, 0, 0, 0, false};
    p.envMap = 1;
    p.projected = true;
    p.projection = shotLight(a);
    const PresentLamps& l = present_.lamps;
    // F_228d38: row 0 the full beam's light, row 4 the dipped.
    p.fullOwn = true;
    p.lamps[kFullLamp] = float(l.hi) / 255;
    p.lamps[kHeadLamp] = float(l.lo) / 255;
    p.lamps[kTailLamp] = float(l.tail) / 255;
    p.lamps[kBrakeLamp] = float(l.stop) / 255;
    p.lamps[kNightLamp] = float(l.night) / 255;
    // F_228318: parts 15 and 16 turned by .24 about x, which moves by 1/16 a frame as a race's.
    p.popup = l.beam;
    r_.drawCar(p, present_.carSlot);
    presentFlares(shotCamera(a), p.world, m, present_.car, float(l.hi) / 255);
}

void Game::drawPresent() {
    Present& p = present_;
    const Camera black = viewFrom({0, 0, -1}, {0, 0, 0}, {0, -1, 0}, 512);
    if (p.part == 1 && !p.carShots.empty()) {
        int cur, curAt, next, nextAt;
        float alpha;
        presentShots(p.shown, cur, curAt, next, nextAt, alpha);
        if (cur < 0) {
            r_.begin(black, frame_, true);
        } else if (next < 0 || alpha >= 1) {
            const ShotAt a = shotAt(p.carShots[size_t(cur)], curAt);
            r_.begin(shotCamera(a), frame_, true);
            drawPresentCar(a);
        } else {
            // The shot going away into a picture of its own, then the next on the screen and
            // the picture over it as much as is left of it (F_229b80's two contexts).
            const ShotAt a = shotAt(p.carShots[size_t(cur)], curAt);
            const ShotAt b = shotAt(p.carShots[size_t(next)], nextAt);
            r_.feedbackBegin(0, true);
            r_.feedbackSettle(1);
            r_.begin(shotCamera(a), frame_, true);
            drawPresentCar(a);
            r_.endEffects();
            r_.feedbackEnd();
            r_.feedbackSettle(1);
            r_.begin(shotCamera(b), frame_, true);
            drawPresentCar(b);
            r_.endEffects();
            r_.feedbackBlit(0, 0, 0, 1, 1, 1, alpha, Renderer::kBlendAlpha);
        }
    } else if (p.part == 2 && !p.engineShots.empty() && p.engineRead) {
        // F_22a520: the shot by each one's own frames, no fading between them; the engine
        // where the shot puts it and turned about z, y and x (F_2c93d0), at its own size.
        const int t = p.shown;
        int k = 0, start = 0;
        const int n = int(p.engineShots.size());
        for (; k < n; ++k) {
            const int f = p.engineShots[size_t(k)].frames;
            if (!f) continue;
            if (t < start + f) break;
            start += f;
        }
        k = std::min(k, n - 1);
        const ShotAt a = shotAt(p.engineShots[size_t(k)], t - start);
        r_.begin(shotCamera(a), frame_, true);
        const Mat3 m = turnX(turnY(turnZ({}, -a.turn.z), -a.turn.y), -a.turn.x);
        const Vec3 x = toView(m.x), y = toView(m.y) * -1, z = toView(m.z) * -1;
        const Mat4 light = shotLight(a);
        r_.drawEngine(basis(x, y, z, toView(a.at * (1 / 16.f))), basis(x, y, z, {}), presentLight(), 1.f, p.engineSlot, 1, &light);  // file 745 (F_27e3c0)
    } else {
        r_.begin(black, frame_, true);
    }
    r_.endEffects();
    r_.beginHud();
    hud();
    r_.endHud();
}

}  // namespace rrv
