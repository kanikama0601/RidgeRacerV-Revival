#include "game/save.h"

#include <cstdio>
#include <sys/stat.h>
#include <cstring>
#include <vector>

namespace rrv {
namespace {

constexpr char kMagic[4] = {'R', 'R', 'V', 'S'};
// 1: before the difficulty, read as EASY; 2: before the names; 3: before the distance and
// events; 4: before the team's design, its trophies and what RECORD tells.
constexpr uint32_t kVersion = 9;

// Little endian whatever the machine.
void put(std::vector<uint8_t>& o, uint32_t v) {
    for (int i = 0; i < 4; ++i) o.push_back(uint8_t(v >> (8 * i)));
}
bool get(const std::vector<uint8_t>& d, size_t& at, uint32_t& v) {
    if (at + 4 > d.size()) return false;
    v = 0;
    for (int i = 0; i < 4; ++i) v |= uint32_t(d[at + size_t(i)]) << (8 * i);
    at += 4;
    return true;
}
uint32_t sum(const uint8_t* p, size_t n) {  // FNV-1a
    uint32_t h = 2166136261u;
    for (size_t i = 0; i < n; ++i) h = (h ^ p[i]) * 16777619u;
    return h;
}

template <class F>
void fields(SaveData& s, uint32_t version, F&& f) {
    for (auto& c : s.lap) for (int32_t& v : c) f(v);
    for (auto& c : s.sector) for (auto& k : c) for (int32_t& v : k) f(v);
    for (auto& c : s.total) for (int32_t& v : c) f(v);
    for (int32_t* v : {&s.course, &s.car, &s.variant, &s.song, &s.camera, &s.races}) f(*v);
    int32_t m = s.manual;
    f(m);
    s.manual = m != 0;
    if (version >= 2) f(s.difficulty);
    if (version < 3) return;
    // The names four letters to a number, the first in its lowest byte.
    auto letters = [&](char* c, int n) {
        for (int i = 0; i < n; i += 4) {
            int32_t v = 0;
            for (int k = 0; k < 4; ++k) v |= int32_t(uint32_t(uint8_t(c[i + k])) << (8 * k));
            f(v);
            for (int k = 0; k < 4; ++k) c[i + k] = char(uint32_t(v) >> (8 * k) & 255);
        }
        c[n] = 0;
    };
    letters(s.team, 16);
    letters(s.driver, 8);
    f(s.paint);
    if (version < 4) return;
    f(s.metres);
    f(s.trialOpen);
    f(s.eventCount);
    if (s.eventCount < 0 || s.eventCount > SaveData::kEvents) s.eventCount = 0;
    for (SaveData::Event& e : s.events) {
        int32_t v = int32_t(uint32_t(e.a) | uint32_t(e.b) << 8 | uint32_t(e.c) << 16 | uint32_t(e.type) << 24);
        f(v);
        e = {uint8_t(v), uint8_t(uint32_t(v) >> 8), uint8_t(uint32_t(v) >> 16), uint8_t(uint32_t(v) >> 24)};
    }
    if (version < 5) return;
    auto bytes = [&](uint8_t* b, int n) {
        for (int i = 0; i < n; i += 4) {
            uint32_t v = 0;
            for (int k = 0; k < 4 && i + k < n; ++k) v |= uint32_t(b[i + k]) << (8 * k);
            int32_t w = int32_t(v);
            f(w);
            for (int k = 0; k < 4 && i + k < n; ++k) b[i + k] = uint8_t(uint32_t(w) >> (8 * k));
        }
    };
    bytes(&s.design.colours[0][0][0], int(sizeof s.design.colours));
    for (int32_t* v : {&s.design.set, &s.design.pattern, &s.design.wheel, &s.design.number, &s.design.numberOpen}) f(*v);
    for (int32_t& v : s.trophy) f(v);
    for (int32_t& v : s.medal) f(v);
    for (int k = 0; k < SaveData::kGps; ++k) { f(s.gpWins[k]); f(s.gpPerfect[k]); }
    for (int k = 0; k < SaveData::kDuels; ++k) { f(s.duelWins[k]); f(s.duelLap[k]); f(s.duelTotal[k]); }
    for (int32_t* v : {&s.pacWins, &s.pacLap, &s.pacTotal, &s.ranked}) f(*v);
    for (auto* all : {&s.lapRank, &s.totalRank})
        for (auto& cls : *all)
            for (auto& course : cls)
                for (SaveData::Rank& r : course) { f(r.ms); letters(r.name, 8); }
    for (SaveData::TrialRank& r : s.trialRank) { f(r.laps); f(r.ms); f(r.metres); letters(r.name, 8); }
    for (auto& cls : s.taFirst) for (int32_t& v : cls) f(v);
    f(s.raced);
    for (SaveData::Past& p : s.past) {
        uint8_t b[8] = {p.kind, p.sub, p.car, p.course, p.result};
        bytes(b, 8);
        p.kind = b[0], p.sub = b[1], p.car = b[2], p.course = b[3], p.result = b[4];
        f(p.ms);
        f(p.best);
    }
    if (version < 6) return;
    bytes(reinterpret_cast<uint8_t*>(s.carState), SaveData::kCars);
    for (int32_t* v : {&s.patterns, &s.newCarFlag, &s.newCar}) f(*v);
    if (version < 7) return;
    f(s.gpProgress);
    f(s.gpClasses);
    if (version < 8) return;
    f(s.songsOpen);
    for (int32_t& v : s.settings.key) f(v);
    f(s.settings.dead);
    for (int32_t& v : s.settings.volume) f(v);
    f(s.settings.mono);
    f(s.settings.brightness);
    if (version < 9) return;
    for (int32_t& v : s.duelState) f(v);
    f(s.pacOpen);
}

}  // namespace

// F_26bf20 on a Grand Prix won: the byte goes on (a signed byte there) only for the GP of its
// number; the classes with it, when it comes to 1, or to 5 at difficulty 2.
void SaveData::winGp(int gp) {
    if (gp != gpProgress) return;
    gpProgress = int8_t(uint8_t(gpProgress + 1));
    if (gpProgress == 1 || (gpProgress == 5 && difficulty == 2)) ++gpClasses;
}

void SaveData::drive(uint32_t more) {
    metres = int32_t(uint32_t(metres) + more);
    const uint32_t all = uint32_t(metres);
    if (!trialOpen && all > 998999u) {
        trialOpen = 1;
        addEvent(55, 0, 0, 0);
    }
    if (songsOpen == 10 && all > 764999u) {
        songsOpen = 13;
        addEvent(52, 0, 0, 0);
    }
    if (!pacOpen && all > 2999999u && gpProgress >= 2) {
        pacOpen = 1;
        songsOpen = 14;
        carState[22] = 2;
        addEvent(56, 0, 0, 0);
    }
}

int SaveData::rivalOf(int cls, int course) {
    for (int k = 0; cls >= 0 && cls < 2 && k < kDuelRivals; ++k)
        if (kRivalCourse[cls][k] == course) return k;
    return -1;
}

void SaveData::beatRival(int rival) {
    if (duelState[rival] < 2 && ++duelState[rival] == 2) addEvent(41, rival, 0, 0);
}

void SaveData::winDuel(int duel) {
    const int last = kDuels - 1;
    duelState[duel] = 3;
    lowerNumber(5);
    bool all = duelState[last] < 2;
    for (int k = 0; k < kDuelRivals; ++k) all &= duelState[k] == 3;
    if (all) {
        duelState[last] = 2;
        addEvent(42, 0, 0, 0);
    }
    if (duel != last) return;
    lowerNumber(15);
    if (!trialOpen) {
        trialOpen = 1;
        addEvent(43, 0, 0, 0);
    }
}

void SaveData::deriveOpen() {
    const int last = kDuels - 1;
    bool all = true;
    for (int k = 0; k < kDuelRivals; ++k) {
        duelState[k] = (taFirst[0][kRivalCourse[0][k]] != 0) + (taFirst[1][kRivalCourse[1][k]] != 0);
        if (duelState[k] == 2 && medal[3 + k]) duelState[k] = 3;
        all &= duelState[k] == 3;
    }
    duelState[last] = !all ? 0 : medal[3 + last] ? 3 : 2;
    if (duelState[last] == 3) trialOpen = 1;
    if (uint32_t(metres) > 2999999u && gpProgress >= 2) pacOpen = 1;
}

void SaveData::deriveProgress() {
    gpProgress = gpClasses = 0;
    while (gpProgress < kGps && gpWins[gpProgress] > 0) winGp(gpProgress);
}

void SaveData::openAll() {
    for (int8_t& c : carState) c = 2;
    patterns = 2;
    newCarFlag = -1;
    newCar = 0;
}

SaveData::SaveData() {
    for (int k = 0; k < 18; k += 3) carState[k] = 1;  // F_279ed8: 0x1e2ba08 + 3k
    for (auto& c : lap) for (int32_t& v : c) v = -1;
    for (auto& c : sector) for (auto& k : c) for (int32_t& v : k) v = -1;
    for (auto& c : total) for (int32_t& v : c) v = -1;
}

// F_251660: some events take the place of one of their kind already there, or are dropped
// for one; the rest go after the others. Once 28 are kept the last place is written over.
void SaveData::addEvent(int type, int a, int b, int c) {
    const int n = kEvents;
    auto is = [](const Event& e, int t) { return e.type == t; };
    if (type == 16)
        for (const Event& e : events) if (e.type == 13 || e.type == 14 || e.type == 16) return;
    if (type == 13 || type == 14) {
        for (Event& e : events)
            if (is(e, 16)) { e = {uint8_t(a), uint8_t(b), uint8_t(c), uint8_t(type)}; return; }
        for (Event& e : events)
            if (e.type == type && e.a == uint8_t(a) && e.b == uint8_t(b)) {
                if (c < e.c) e.c = uint8_t(c);
                return;
            }
    }
    // A pair: the first found of the one kind is overwritten, of the other kind ends it.
    auto pair = [&](int t, int replace, int keep) {
        if (type != t && type != t + 1) return false;
        for (Event& e : events) {
            if (is(e, replace)) { e.type = uint8_t(type); return true; }
            if (is(e, keep)) return true;
        }
        return false;
    };
    if (type == 11 || type == 12)
        for (Event& e : events)
            if (e.a == uint8_t(a)) {
                if (is(e, 12)) { e.type = uint8_t(type); return; }
                if (is(e, 11)) return;
            }
    if (pair(26, 27, 26)) return;
    if (type == 21)
        for (Event& e : events)
            if (is(e, 21) && e.a == uint8_t(a)) { e.b = uint8_t(e.b + b); return; }
    if (pair(9, 9, 10)) return;
    if (type == 22 || type == 23)
        for (Event& e : events) {
            if (is(e, 22)) {
                e.type = uint8_t(type);  // in the branch's delay slot: whichever way it goes
                if (e.a < a) e.a = uint8_t(a);
                return;
            }
            if (is(e, 23)) return;
        }
    if (pair(24, 25, 24)) return;
    if (type == 46 || type == 47)
        for (Event& e : events)
            if (is(e, 46)) { e.a = uint8_t(a); e.type = uint8_t(type); return; }
    const int at = eventCount < n - 1 ? eventCount : n - 1;
    events[at] = {uint8_t(a), uint8_t(b), uint8_t(c), uint8_t(type)};
    if (eventCount != n - 1) ++eventCount;
}

void SaveData::clearEvents() {
    for (Event& e : events) e = {};
    eventCount = 0;
}

void SaveData::addPast(const Past& p) {
    for (int i = kHistory - 1; i > 0; --i) past[i] = past[i - 1];
    past[0] = p;
    if (raced < 9999) ++raced;
}

void SaveData::lowerNumber(int by) {
    if (design.numberOpen) return;
    if (design.number - by < 2) {
        design.number = 1;
        design.numberOpen = 1;
        addEvent(47, 0, 0, 0);
    } else {
        design.number -= by;
        addEvent(46, design.number, 0, 0);
    }
}

bool SaveFile::exists() const {
    if (path_.empty()) return false;
    SaveData s;
    return load(s);
}

bool SaveFile::present() const {
    if (path_.empty()) return false;
    for (const std::string& p : {path_, path_ + ".new"})
        if (std::FILE* f = std::fopen(p.c_str(), "rb")) { std::fclose(f); return true; }
    return false;
}

bool SaveFile::load(SaveData& out) const {
    if (path_.empty()) return false;
    std::FILE* f = std::fopen(path_.c_str(), "rb");
    if (!f) f = std::fopen((path_ + ".new").c_str(), "rb");  // cut off between the two steps of save()
    if (!f) return false;
    std::vector<uint8_t> d(16384);
    d.resize(std::fread(d.data(), 1, d.size(), f));
    std::fclose(f);
    if (d.size() < 16 || std::memcmp(d.data(), kMagic, 4) != 0) return false;
    size_t at = 4;
    uint32_t version = 0, bytes = 0, check = 0;
    if (!get(d, at, version) || version < 1 || version > kVersion || !get(d, at, bytes) || at + bytes + 4 != d.size()) return false;
    size_t end = at + bytes;
    if (!get(d, end, check) || check != sum(&d[at], bytes)) return false;
    SaveData s;
    bool ok = true;
    fields(s, version, [&](int32_t& v) { uint32_t u = 0; ok = ok && get(d, at, u); v = int32_t(u); });
    if (!ok) return false;
    if (version < 6) s.openAll();
    if (version < 7) s.deriveProgress();
    if (version < 9) s.deriveOpen();
    // What the distance had already brought; the last comes with PAC-MAN's car.
    if (version < 8 && uint32_t(s.metres) > 764999u) s.songsOpen = 13;
    if (s.carState[22] >= 2) s.songsOpen = 14;
    else if (s.songsOpen != 13 && s.songsOpen != 14) s.songsOpen = 10;
    s.settings.tidy();
    out = s;
    return true;
}

bool SaveFile::save(const SaveData& in) const {
    if (path_.empty()) return false;
    SaveData s = in;
    std::vector<uint8_t> body;
    fields(s, kVersion, [&](int32_t& v) { put(body, uint32_t(v)); });
    std::vector<uint8_t> o(kMagic, kMagic + 4);
    put(o, kVersion);
    put(o, uint32_t(body.size()));
    o.insert(o.end(), body.begin(), body.end());
    put(o, sum(body.data(), body.size()));
    const std::string next = path_ + ".new";
    std::FILE* f = std::fopen(next.c_str(), "wb");
    if (!f) return false;
    const bool written = std::fwrite(o.data(), 1, o.size(), f) == o.size();
    if (std::fclose(f) != 0 || !written) { std::remove(next.c_str()); return false; }
    std::remove(path_.c_str());  // the Vita's rename does not replace
    return std::rename(next.c_str(), path_.c_str()) == 0;
}

long long SaveFile::stamp() const {
    if (path_.empty()) return -1;
    struct stat st;
    for (const std::string& p : {path_, path_ + ".new"})
        if (::stat(p.c_str(), &st) == 0) return (long long)st.st_mtime;
    return -1;
}

}  // namespace rrv
