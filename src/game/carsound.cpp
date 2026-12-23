#include "game/carsound.h"

#include <algorithm>

#include "data/bytes.h"
#include "data/disc.h"

namespace rrv {
namespace {

constexpr int kCommonBank = 925, kFlags = 1089, kFirstWave = 100;
constexpr int kDefault = Mixer::kPlain, kFull = 65535;

// By car: the bank, from the executable's table at 0x310000 (by machine and grade), and
// the loudness in 100ths that F_29b4d8 gives its sound (PAC-MAN 90, the ghosts 91).
struct EngineBank { int file, level; };
const EngineBank kEngines[] = {
    {1027, 56}, {1015, 56}, {1059, 88}, {1011, 71}, {1021, 62}, {1029, 61}, {1065, 80}, {1031, 55}, {1033, 58},
    {1017, 62}, {1057, 95}, {1035, 60}, {1037, 81}, {1067, 53}, {1069, 57}, {1063, 90}, {1071, 80}, {1039, 60},
    {1073, 100}, {1075, 96}, {1041, 64}, {1043, 60}, {1085, 65}, {1087, 65}, {1087, 65}, {1087, 65}, {1087, 65},
};
const int kSecondSkid[] = {120, 122, 121, 121, 120, 122, 122, 121, 121, 120, 120, 120, 120, 120, 120};
// Seconds an exhaust flames, by model; PAC-MAN and the ghosts have no exhaust.
const float kFlame[] = {0.1f, 0.1f, 0.3f, 0.6f, 0.1f, 0.1f, 0.1f, 0.1f, 0.15f, 0.3f, 0.2f, 0.6f, 0, 1.5f, 0.2f, 0.1f, 0, 0};

int curve(float v, float most) {
    return int(clampf(most - (6 / (5 * v / most + 1) - 1) * most / 5, 0, most));
}

// Adds 128ths of a semitone.
int addFine(int pitch, int more) {
    const int p = std::max(0, std::min(127 * 128 + 127, (pitch >> 8) * 128 + (pitch & 255) + more));
    return p / 128 << 8 | p % 128;
}

int atDistance(float volume, float distance, float k, bool bend) {
    const float d = distance * distance * k;
    if (d > 198) volume = std::min(volume * 198 / d, float(kFull));
    return bend ? curve(volume, float(kFull)) : int(volume);
}
int doppler(int pitch, int by, float scale = 1) { return addFine(pitch, int(float(by) * scale)); }

// An engine's layers are tables on the disc.
int lookUp(const uint8_t* xs, const uint8_t* ys, int x) {
    int i = 1;
    while (i < 11 && x >= s16(xs + i * 2)) ++i;
    const int x0 = s16(xs + i * 2 - 2), x1 = s16(xs + i * 2), y0 = s16(ys + i * 2 - 2), y1 = s16(ys + i * 2);
    return x0 == x1 ? y0 : y0 + (y1 - y0) * (x - x0) / (x1 - x0);
}
constexpr size_t kLayerBytes = 132, kLayers = 16, kSetBytes = kLayerBytes * kLayers;

}  // namespace

struct CarSound::Layer {
    const uint8_t* p;
    Layer(const Bank& b, int set, int i) : p(&b.extra[8 + size_t(set) * kSetBytes + size_t(i) * kLayerBytes]) {}
    int wave() const { return rd<int32_t>(p + 8); }
    int note() const { return s16(p + 0x10); }
    int pitchScale() const { return s16(p + 0x12); }
    bool bySpeed() const { return s16(p + 0x14) != 0; }
    int chance() const { return s16(p + 0x16); }
    int fade() const { return s16(p + 0x18); }
    int delay() const { return s16(p + 0x1a); }
    int afterOther() const { return s16(p + 0x1c); }
    int throttle() const { return u16(p + 0x1e); }
    int direction() const { return u16(p + 0x20); }
    int pitch(int x) const { return lookUp(p + 0x22, p + 0x3a, x); }
    int volume(int x) const { return lookUp(p + 0x52, p + 0x6a, x); }
};

bool CarSound::loadCourse(Disc& disc, int course) {
    std::vector<uint8_t> f;
    flags_.clear();
    if (!disc.load(kFlags + course, f) || f.size() < 8) return false;
    const size_t n = u32(&f[4]);
    if (n > (f.size() - 8) / 4) return false;
    flags_.resize(n);
    for (size_t i = 0; i < n; ++i) flags_[i] = u32(&f[8 + i * 4]);
    return true;
}

bool CarSound::loadCar(Disc& disc, int car) {
    if (!common_) {
        auto b = std::make_shared<Bank>();
        if (!b->load(disc, kCommonBank)) return false;
        common_ = b;
    }
    engineBank_ = nullptr;
    Engine e;
    if (!readEngine(disc, car, e)) return false;
    engineBank_ = e.bank, level_ = e.level, secondSkid_ = e.skid;
    return true;
}

bool CarSound::readEngine(Disc& disc, int car, Engine& to) {
    auto b = std::make_shared<Bank>();
    if (!b->load(disc, kEngines[car].file) || b->extra.size() < 8 + 2 * kSetBytes) return false;
    to = {b, kEngines[car].level, kSecondSkid[car < 18 ? car / 3 : car - 12]};
    return true;
}

void CarSound::useEngine(Mixer& m, const Engine& e) {
    if (!e.bank) return;
    for (int s = 0; s < 2; ++s) {
        counter_[s] = 0;
        for (size_t i = 0; i < kLayers; ++i) { m.release(layer_[s][i]); layer_[s][i] = {}; begun_[s][i] = 0; }
    }
    for (Voice* v : {&skid_[0], &skid_[1], &spinning_, &scrape_, &scratch_}) { m.release(*v); *v = {}; }
    engineBank_ = e.bank, level_ = e.level, secondSkid_ = e.skid;
}

void CarSound::reset(Mixer& m) {
    m.silence();
    // The echoes are left as they are: the original sets them only at the title (F_299738), when
    // a race is read (F_299ca0), at the awards (F_299800) and each frame of a race (F_29eac0).
    set_ = 0;
    for (int s = 0; s < 2; ++s) {
        counter_[s] = 0;
        for (size_t i = 0; i < kLayers; ++i) { layer_[s][i] = {}; begun_[s][i] = 0; }
    }
    for (Voice* v : {&skid_[0], &skid_[1], &spinning_, &road_, &side_, &joint_[0], &joint_[1], &wind_[0], &wind_[1], &around_[0], &around_[1], &scrape_, &scratch_}) *v = {};
    roadWave_ = jointDelay_ = wallTimer_ = wallSide_ = scratchFrames_ = 0;
    lastJoint_ = -1;
    charge_ = 0;
    heardBefore_ = false;
}

int CarSound::random() {
    seed_ = seed_ * 0x41c64e6du + 0x3039u;
    return int(seed_ >> 16 & 0x7fff);
}

CarSound::Heard CarSound::hear(Vec3 at, Vec3 vel, Vec3 ahead, const Ear& ear) const {
    Heard h;
    const Vec3 d = at - ear.eye;
    h.distance = std::sqrt(dot(d, d));
    if (h.distance < 0.01f) return h;
    const float left = angleBetween(std::atan2(d.z, d.x), std::atan2(ear.look.z, ear.look.x));
    h.pan = int(left * 255 / kTwoPi + 64) & 255;
    const Vec3 away = d * (-1 / h.distance);
    const float source = std::min(dot(vel, away), 339.f), listener = std::min(dot(eyeVel_, away), 339.f);
    h.doppler = int(12 * 128 * std::log2((340 - listener) / (340 - source)));
    // Louder from behind.
    const float turn = angleBetween(std::atan2(ahead.z, ahead.x), std::atan2(ear.look.z, ear.look.x));
    const float x = (std::fabs(turn - left) - 0.15f) * 0.8f;
    h.fromBehind = x > 0.7f ? 0.3f : x > 0 ? 1 - x : 1;
    return h;
}

// Starts a lasting sound, or changes it.
void CarSound::keep(Mixer& m, Voice& v, int wave, int pitch, int volume, int pan) {
    if (!m.held(v)) v = m.play(common_, wave - kFirstWave, pitch, volume, pan);
    else { m.set(v, pitch, volume); m.pan(v, pan); }
}

void CarSound::step(Mixer& m, const Vehicle& v, const Road& road, int course, int model, const Ear& ear) {
    if (!common_ || !engineBank_) return;
    eyeVel_ = ear.replay && heardBefore_ && !ear.cut ? (ear.eye - eyeBefore_) * 60 : Vec3{};
    eyeBefore_ = ear.eye;
    heardBefore_ = true;
    Heard h;
    if (ear.replay) h = hear(v.pos, v.vel, v.toWorld.z, ear);
    Heard near = h;  // for all but the engine
    if (near.pan >= 128) near.pan = 255 - near.pan;

    const uint32_t f = flagsAt(v.point);
    m.setEcho(1, int(f & 15) << 11);
    m.setEcho(0, int(f >> 4 & 15) << 11);
    engine(m, v, ear, h);
    skid(m, v, near);
    roadNoise(m, v, course, ear, near);
    joints(m, v, road, near);
    if (!ear.replay) { sideNoise(m, v, road); wind(m, v); }
    ambience(m, v, ear);
    wall(m, v, road, ear);
    backfire(m, v, model, ear, near);
}

void CarSound::engine(Mixer& m, const Vehicle& v, const Ear& ear, const Heard& h) {
    const Bank& b = *engineBank_;
    const int set = v.engine.power > 0.1f ? 1 : 0;
    if (set != set_) {
        for (int i = 0; i < int(kLayers); ++i) {
            begun_[set][i] = 0;
            Voice& old = layer_[set_][i];
            if (m.held(old) && Layer(b, 0, i).wave() == Layer(b, 1, i).wave()) {
                m.release(layer_[set][i]);
                layer_[set][i] = old;
                old = {};
                begun_[set][i] = 1;
            } else m.release(old);
        }
        counter_[set] = 0;
        set_ = set;
    }
    counter_[set] = std::min(counter_[set] + 1, 255);

    int pan = h.pan;
    if (ear.replay) {
        const int middle = pan < 128 ? 64 : 192;
        pan = middle + int(float(pan - middle) * (1 - std::min(h.distance / 400, 1.f)));
    }
    const int most = ear.replay ? 28000 : ear.inside ? 32000 : 30000;
    for (int i = 0; i < int(kLayers); ++i)
        for (int s = 0; s < 2; ++s) {
            const Layer l(b, s, i);
            if (l.wave() < 0) continue;
            const int x = l.bySpeed() ? std::min(400, int(v.kmh() * 400 / 300)) : int(v.engine.rpm);
            const int t = l.pitch(x) * l.pitchScale() / 128;
            const int pitch = doppler((t / 128 + l.note()) << 8 | t % 128, h.doppler);

            float loud = float(l.volume(x));
            if (l.throttle() < 255) loud = float(int(loud * (float(l.throttle()) + float(255 - l.throttle()) * v.engine.power) / 255));
            const int c = counter_[s] - l.delay();
            const int fade = c <= 0 ? 0 : c < l.fade() ? most * c / l.fade() : most;
            loud *= float(curve(float(fade), float(most)) / 127);
            if (l.direction() < 255) loud *= 1 - (1 - h.fromBehind) * float(l.direction()) / 255;
            const int volume = std::min(kFull, atDistance(loud, h.distance, 0.6f, ear.replay) * level_ / 100);

            int& begun = begun_[s][i];
            Voice& voice = layer_[s][i];
            bool starts = false;
            if (s == set && begun != 1) {
                if (begun == 2) starts = true;
                else if (counter_[s] >= l.delay() && counter_[1 - s] >= l.afterOther()) { begun = 1; starts = (random() & 255) <= l.chance(); }
            }
            if (starts) {
                if (volume) {
                    m.release(voice);
                    voice = m.play(engineBank_, l.wave(), pitch, volume, pan);
                    begun = 1;
                } else begun = 2;
            } else if (m.sounding(voice)) {
                if (volume) { m.set(voice, pitch, volume); m.pan(voice, pan); }
                else if (s == set && m.held(voice) && begun == 1 && l.wave() != Layer(b, 1 - s, i).wave()) { m.release(voice); begun = 2; }
            }
        }
}

void CarSound::skid(Mixer& m, const Vehicle& v, const Heard& h) {
    const bool spins = !v.drifting && v.engine.spinLeft != 0;
    float x = 0;
    if (spins) x = clampf(-v.engine.lag / 1000, 0, 1);
    else if (v.drifting && v.rearDown) x = std::min(std::min(std::fabs(v.slip), kHalfPi) / kHalfPi, 0.4f);
    if (spins || (v.drifting && v.rearDown)) {
        const int volume = atDistance(x * kFull, h.distance, 0.65f, true), pitch = doppler(0x4000, h.doppler) - 512;
        keep(m, skid_[0], 116, pitch, volume, h.pan);
        keep(m, skid_[1], secondSkid_, pitch, volume, h.pan);
    } else for (Voice& s : skid_) m.release(s);
    if (spins) keep(m, spinning_, 117, doppler(kDefault, h.doppler), atDistance(kFull, h.distance, 1, true), h.pan);
    else m.release(spinning_);
}

void CarSound::roadNoise(Mixer& m, const Vehicle& v, int course, const Ear& ear, const Heard& h) {
    if (!v.wheelsDown) { m.release(road_); return; }
    int code = 0;
    for (int i = 0; i < 4; ++i) {
        const int s = v.wheel[i].surface;
        if (!s) continue;
        code |= i & 1 ? 0x20 : 0x10;
        code |= s == 2 ? 1 : s == 1 ? 2 : s == 3 ? (course == 6 ? 4 : 3) : 0;
    }
    struct Noise { int wave, times, plus; };
    static const Noise kOn[] = {{107, 4, 20000}, {112, 4, 30000}, {110, 4, 20000}, {113, 4, 20000}, {111, 4, 20000}};
    const Noise n = !code ? Noise{107, 1, 0} : kOn[(code & 15) <= 4 ? code & 15 : 0];
    int volume = atDistance(std::min(20000.f, v.speed * 20000 / 55) / 2, h.distance, 0.65f, true);
    if (!ear.replay) volume /= 2;
    volume = v.speed < 8.3f ? 0 : std::min(kFull, volume * n.times + n.plus);
    const int side = code & 0x30, pan = ear.replay ? h.pan : side == 0x10 ? 96 : side == 0x20 ? 32 : 64;
    if (n.wave != roadWave_) m.release(road_);
    roadWave_ = n.wave;
    keep(m, road_, n.wave, doppler(kDefault, h.doppler, 0.5f), volume, pan);
}

// The echo of what stands beside the road.
void CarSound::sideNoise(Mixer& m, const Vehicle& v, const Road& road) {
    const float fast = std::max(0.f, (v.speed - 20.7f) / 42.6f), lateral = v.place.lateral;
    const float near = clampf((4 - (std::fabs(road.points[size_t(v.point)].half[lateral >= 0]) - std::fabs(lateral))) / 2.5f, 0, 1);
    const bool left = (lateral < 0) != v.alongRoad;
    const int walls = int(flagsAt(v.point) >> (left ? 8 : 10) & 3);
    const int volume = curve(near * 21840 * float(walls) * fast, 50000);
    if (volume <= 0) { m.release(side_); return; }
    keep(m, side_, 106, addFine(kDefault, (int(fast * 10) * 256 - 1280) / 2), volume, left ? 100 : 27);
}

void CarSound::joints(Mixer& m, const Vehicle& v, const Road& road, const Heard& h) {
    const int volume = int(float(atDistance(std::min(float(kFull), 1800 * v.speed), h.distance, 1, true)) * 0.4f);
    const int pitch = doppler(addFine(kDefault, v.speed >= 83 ? 680 : int(20 * v.speed - 300) / 2), h.doppler);
    if (jointDelay_ > 0 && --jointDelay_ == 0 && v.speed >= 14 && volume > 0) joint_[1] = m.play(common_, 125 - kFirstWave, pitch, volume, h.pan);
    int found = -1;
    const int n = int(road.points.size()), ahead = road.wrap(v.point - v.pointBefore), dir = ahead <= n / 2 ? 1 : -1;
    const int count = std::min(dir > 0 ? ahead : n - ahead, 8);
    for (int k = 0; k <= count && found < 0; ++k) {
        const int i = road.wrap(v.pointBefore + dir * k);
        if (flagsAt(i) >> 31) found = i;
    }
    if (found >= 0 && found != lastJoint_ && v.speed >= 14) {
        joint_[0] = m.play(common_, 124 - kFirstWave, pitch, volume, h.pan);
        jointDelay_ = std::max(1, 2 * int(8 / (v.speed / 14)));
    }
    lastJoint_ = found;
}

void CarSound::wind(Mixer& m, const Vehicle& v) {
    const float s = std::max(0.f, v.speed - 27.777f);
    const int volume = int(std::min(float(kFull), 936 * s)) / 2, pitch = kDefault + 1536 + int(std::min(44 * s, 3072.f));
    for (int i = 0; i < 2; ++i) {
        if (m.held(wind_[i])) m.set(wind_[i], pitch, volume);
        else wind_[i] = m.play(common_, 114 - kFirstWave, pitch + i * 128, volume, i ? 32 : 96);
    }
}

void CarSound::ambience(Mixer& m, const Vehicle& v, const Ear& ear) {
    if (!ear.replay) {
        for (int i = 0; i < 2; ++i) {
            if (v.speed < 27.7f) keep(m, around_[i], 126 + i, kDefault, 10000, i ? 0 : 127);
            else m.release(around_[i]);
        }
        return;
    }
    for (int i = 0; i < 2; ++i)
        if (!m.held(around_[i])) around_[i] = m.play(common_, 126 + i - kFirstWave, kDefault, kFull, i ? 0 : 127);
    if (!ear.cut) return;
    const int pitch = kDefault - 768 + random() % 1536, volume = 8000 + random() % 20000, pan = random() % 128;
    for (int i = 0; i < 2; ++i) {
        m.set(around_[i], pitch, volume);
        m.pan(around_[i], i ? 127 - pan : pan);
    }
}

void CarSound::wall(Mixer& m, const Vehicle& v, const Road& road, const Ear& ear) {
    if (wallTimer_ > 0 && --wallTimer_ == 0) m.release(scrape_);
    if (scratchFrames_ > 0 && --scratchFrames_ == 0) m.release(scratch_);
    if (!v.wallHit) return;
    const Road::Point& p = road.points[size_t(v.point)];
    const int side = v.place.lateral < 0 ? -1 : 1;
    float angle = std::fabs(angleBetween(v.heading, p.heading));
    if (angle > kHalfPi) angle = std::fabs(kPi - angle);
    const int hard = int(std::min(float(kFull), (v.speed + 1) * 1400));
    Ear here = ear;
    if (!ear.replay) { here.eye = v.pos; here.look = v.toWorld.z; }
    Heard h = hear(p.pos + p.edge[side < 0 ? 0 : 5], {}, here.look, here);
    if (h.pan >= 128) h.pan = 255 - h.pan;
    const int volume = atDistance(std::min(float(kFull), float(hard) * angle + 20000), h.distance, 0.65f, true);
    if (angle > 0.55f && v.speed > 22) {
        m.release(scratch_);
        scratch_ = m.play(common_, 118 - kFirstWave, kDefault, volume, h.pan);
        scratchFrames_ = 30;
    }
    if (angle < 0.6f || (wallTimer_ && side == wallSide_)) {
        if (!m.held(scrape_)) scrape_ = m.play(common_, 105 - kFirstWave, kDefault, volume, h.pan);
    } else {
        m.play(common_, (hard < 20000 ? 100 : hard <= 39999 ? 101 : 102) - kFirstWave, kDefault, volume, h.pan);
        wallSide_ = side;
    }
    wallTimer_ = 20;
}

void CarSound::backfire(Mixer& m, const Vehicle& v, int model, const Ear& ear, const Heard& h) {
    const float power = v.engine.power;
    if (power > 0.5f) charge_ = std::min(std::max(charge_, 0.f) + Vehicle::kDt, 2.f);
    if (power < 0.1f && charge_ >= 2) {
        const float flame = kFlame[std::max(0, std::min(model, 17))];
        charge_ = -flame;
        int volume = h.distance > 50 ? 0 : std::min(kFull, atDistance(kFull, h.distance, 0.01f, true) + 40000);
        volume = int(float(volume) * (!ear.replay ? 0.6f : ear.seesCar ? 1 : 0.3f));
        const int amount = 255 - std::max(0, std::min(127, int((flame - 0.1f) * 2 * 127)));
        const int wave = h.distance < 15 ? 128 : h.distance < 30 ? 129 : 130;
        if (wave == 128 && !ear.replay) volume = std::max(0, volume - (random() << 15 | random()) % 0xcccc);
        if (volume > 0) m.play(common_, wave - kFirstWave, doppler(wave == 128 ? addFine(kDefault, (amount - 255) * 3) : kDefault, h.doppler), volume, h.pan);
    } else if (charge_ < 0) charge_ = std::min(0.f, charge_ + Vehicle::kDt);
}

}  // namespace rrv
