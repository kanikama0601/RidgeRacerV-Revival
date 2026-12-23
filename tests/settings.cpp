// What OPTION sets: kept and read back, files from before it, and what it does to the sound;
// what opens the race modes and the duels, and takes the R from a course.
//   clang++ -std=c++17 -Isrc tests/settings.cpp src/game/save.cpp src/audio/{audio,mixer,music,bank}.cpp \
//     src/data/{disc,lzss}.cpp -o settings_test && ./settings_test <a writable folder>
#include <cstdio>
#include <cstring>
#include <fstream>
#include <iterator>
#include <vector>

#include "audio/audio.h"
#include "game/save.h"

using namespace rrv;

static int failed = 0;
#define CHECK(x) do { if (!(x)) { std::printf("line %d: %s\n", __LINE__, #x); ++failed; } } while (0)

static uint32_t sum(const uint8_t* p, size_t n) {
    uint32_t h = 2166136261u;
    for (size_t i = 0; i < n; ++i) h = (h ^ p[i]) * 16777619u;
    return h;
}

static float loudest(Audio& a, bool talk, bool* alike = nullptr) {
    auto b = std::make_shared<Bank>();
    Wave w;
    w.length = 48000;
    w.pcm.assign(48003, 8000);
    w.adsr[0] = 0x00ff, w.adsr[1] = 0;
    b->waves.push_back(w);
    Voice v = a.voices.play(b, 0, Mixer::kPlain, 65535, 127, true, talk);  // the left side only
    a.voices.commit();
    std::vector<int16_t> out(4096);
    a.mix(out.data(), 2048);
    a.mix(out.data(), 2048);
    int most = 0;
    if (alike) *alike = true;
    for (size_t i = 0; i < out.size(); i += 2) {
        most = std::max(most, std::max(std::abs(int(out[i])), std::abs(int(out[i + 1]))));
        if (alike && out[i] != out[i + 1]) *alike = false;
    }
    a.voices.release(v);
    return float(most);
}

int main(int argc, char** argv) {
    const std::string path = std::string(argc > 1 ? argv[1] : ".") + "/settings_test.dat";
    const SaveFile f(path);

    SaveData s;
    s.gpProgress = 3;
    s.settings.bind(Settings::kThrottle, Settings::kCircle);
    s.settings.dead = 16;
    s.settings.volume[Settings::kVoice] = 0;
    s.settings.mono = 1;
    s.settings.brightness = 9;
    CHECK(f.save(s));
    SaveData r;
    CHECK(f.load(r));
    CHECK(std::memcmp(&r.settings, &s.settings, sizeof s.settings) == 0);
    CHECK(r.gpProgress == 3);
    CHECK(r.songsOpen == 10);
    SaveData pac = s;
    pac.carState[22] = 2;  // had, with fewer songs open than it brings
    CHECK(f.save(pac) && f.load(r) && r.songsOpen == 14);
    CHECK(f.save(s));

    // The same file as version 7 wrote it: without the last numbers.
    std::ifstream in(path, std::ios::binary);
    std::vector<uint8_t> d((std::istreambuf_iterator<char>(in)), {});
    in.close();
    const size_t extra = sizeof(Settings) + 4 + 4 * (SaveData::kDuels + 1), body = d.size() - 16 - extra;
    d.resize(12 + body);
    auto put = [&](size_t at, uint32_t v) { for (int k = 0; k < 4; ++k) d[at + size_t(k)] = uint8_t(v >> (8 * k)); };
    put(4, 7);
    put(8, uint32_t(body));
    const uint32_t check = sum(&d[12], body);
    d.resize(d.size() + 4);
    put(d.size() - 4, check);
    std::ofstream(path, std::ios::binary).write(reinterpret_cast<const char*>(d.data()), long(d.size()));
    SaveData old;
    CHECK(f.load(old));
    const Settings plain;
    CHECK(old.gpProgress == 3);
    CHECK(std::memcmp(&old.settings, &plain, sizeof plain) == 0);
    std::remove(path.c_str());

    // 765 km opens three songs, once; 3,000 km with two Grand Prix won in turn the last, and PAC-MAN's car.
    SaveData km;
    CHECK(km.songsOpen == 10);
    km.drive(764999);
    CHECK(km.songsOpen == 10 && km.eventCount == 0);
    km.drive(1);
    CHECK(km.songsOpen == 13 && km.events[0].type == 52);
    km.drive(2235000);
    CHECK(km.songsOpen == 13);
    km.gpProgress = 2;
    km.drive(0);
    CHECK(km.songsOpen == 14 && km.carState[22] == 2);
    const int events = km.eventCount;
    km.drive(1000);
    CHECK(km.songsOpen == 14 && km.eventCount == events);

    // The 99 TRIAL opens at 999 km (event 55), PAC-MAN with its car (56).
    SaveData far;
    far.drive(998999);
    CHECK(!far.trialOpen);
    far.drive(1);
    CHECK(far.trialOpen && !far.pacOpen && km.pacOpen);
    // The R goes with a rival's first place; both classes' open that rival's duel (41).
    SaveData du;
    CHECK(du.duelsOpen() == 0 && !du.trialOpen && !du.pacOpen);
    CHECK(du.rivalLeads(0, 3) && !du.rivalLeads(0, 4) && !du.rivalLeads(2, 3) && !du.rivalLeads(0, 10));
    du.taFirst[0][3] = 1;
    du.beatRival(0);
    CHECK(!du.rivalLeads(0, 3) && du.rivalLeads(1, 4) && du.duelsOpen() == 0 && du.eventCount == 0);
    du.taFirst[1][4] = 1;
    du.beatRival(0);
    CHECK(du.duelsOpen() == 1 && du.duelState[0] == 2 && du.events[0].type == 41);
    // The four won open the BATTLE ROYAL (42), and that the 99 TRIAL (43).
    for (int k = 0; k < 4; ++k) { CHECK(du.duelState[4] == 0); du.winDuel(k); }
    CHECK(du.duelState[4] == 2 && du.duelsOpen() == 5 && !du.trialOpen);
    du.winDuel(4);
    CHECK(du.duelState[4] == 3 && du.trialOpen);
    int told = 0;
    for (const SaveData::Event& e : du.events) told += e.type == 42 || e.type == 43;
    CHECK(told == 2);
    CHECK(f.save(du) && f.load(r) && std::memcmp(r.duelState, du.duelState, sizeof du.duelState) == 0 && r.trialOpen);
    std::remove(path.c_str());
    // From before they were kept: by what was won.
    SaveData was;
    was.taFirst[0][0] = was.taFirst[1][1] = was.taFirst[0][2] = was.medal[3] = was.pacWins = 1;
    was.deriveOpen();
    CHECK(was.duelState[0] == 0 && was.duelState[1] == 2 && was.duelState[2] == 1 && was.duelState[3] == 0 && was.duelState[4] == 0);
    CHECK(!was.pacOpen && !was.trialOpen);
    was.medal[4] = 1;
    was.deriveOpen();
    CHECK(was.duelState[1] == 3);

    // A button given twice changes places; none is lost.
    Settings b;
    b.bind(Settings::kThrottle, Settings::kSquare);
    CHECK(b.key[Settings::kThrottle] == Settings::kSquare && b.key[Settings::kBrake] == Settings::kCross);
    Settings bad;
    bad.key[1] = bad.key[0];
    bad.dead = 500;
    bad.volume[0] = -4;
    bad.brightness = 99;
    bad.tidy();
    CHECK(std::memcmp(bad.key, plain.key, sizeof plain.key) == 0);
    CHECK(bad.dead == Settings::kDeadMost && bad.volume[0] == 0 && bad.brightness == Settings::kBrightMost);
    // The stick as it was read before there was anything to set.
    for (int v = 0; v < 256; ++v) {
        const int x = v - 128, a = std::min(std::abs(x), 127) - 32;
        CHECK(plain.steer(x) == (a <= 0 ? 0 : (x < 0 ? -1 : 1) * a * 127 / 95));
    }
    CHECK(plain.gain(0) == 1 && plain.light() == 1);

    bool alike = true;
    { Audio a; CHECK(loudest(a, false, &alike) > 1000); CHECK(!alike); }
    { Audio a; a.mono = true; CHECK(loudest(a, false, &alike) > 500); CHECK(alike); }
    { Audio a; a.voices.setGain(0, 1); CHECK(loudest(a, false) == 0); }
    { Audio a; a.voices.setGain(0, 1); CHECK(loudest(a, true) > 1000); }
    { Audio a; a.voices.setGain(1, 0); CHECK(loudest(a, true) == 0); }
    std::puts(failed ? "FAILED" : "ok");
    return failed != 0;
}
