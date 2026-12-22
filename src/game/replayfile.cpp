#include "game/replayfile.h"

#include <algorithm>
#include <cstdio>
#include <cstring>

namespace rrv {
namespace {

constexpr char kMagic[4] = {'R', 'R', 'V', 'P'};
constexpr uint32_t kReplayVersion = 1;
constexpr size_t kHead = 12, kMostCars = 13;
// Runs of the same controls take four bytes each; at worst one a frame.
constexpr size_t kMostBytes = 4 * ReplayData::kMostFrames + 1024;

void put(std::vector<uint8_t>& o, uint32_t v) {
    for (int i = 0; i < 4; ++i) o.push_back(uint8_t(v >> (8 * i)));
}
uint32_t get(const uint8_t* p) { return uint32_t(p[0]) | uint32_t(p[1]) << 8 | uint32_t(p[2]) << 16 | uint32_t(p[3]) << 24; }
uint32_t sum(const uint8_t* p, size_t n) {  // FNV-1a
    uint32_t h = 2166136261u;
    for (size_t i = 0; i < n; ++i) h = (h ^ p[i]) * 16777619u;
    return h;
}

template <class F>
void numbers(ReplayData& d, F&& f) {
    for (int32_t* v : {&d.serial, &d.mode, &d.gp, &d.gpAt, &d.gpLaps, &d.duel, &d.taClass, &d.difficulty, &d.course, &d.time, &d.car, &d.manual, &d.song,
                       &d.gridSteps, &d.model, &d.livery, &d.rims, &d.number, &d.total, &d.best, &d.place, &d.cars, &d.laps})
        f(*v);
    for (size_t i = 0; i < d.colours.size(); i += 4) {
        int32_t v = int32_t(get(&d.colours[i]));
        f(v);
        for (size_t k = 0; k < 4; ++k) d.colours[i + k] = uint8_t(uint32_t(v) >> (8 * k));
    }
}

// Everything that picks a table's row or a file later.
bool sane(const ReplayData& d) {
    auto in = [](int32_t v, int32_t low, int32_t high) { return v >= low && v <= high; };
    if (!in(d.mode, 0, 6) || !in(d.gp, 0, 5) || !in(d.gpAt, 0, 3) || !in(d.gpLaps, 1, 99) || !in(d.duel, 0, 4) || !in(d.taClass, -1, 2)) return false;
    if (!in(d.difficulty, 0, 2) || !in(d.course, 0, 6) || !in(d.time, 0, 2) || !in(d.car, 0, 26) || !in(d.manual, 0, 1) || !in(d.song, 0, 15)) return false;
    if (!in(d.gridSteps, 0, 36000) || !in(d.model, 0, 17) || !in(d.livery, 0, 2) || !in(d.rims, 0, 2) || !in(d.number, 0, 99)) return false;
    if (!in(d.total, 0, 0x7fffffff) || !in(d.best, 0, 0x7fffffff) || !in(d.place, 0, 14) || !in(d.cars, 1, 14) || !in(d.laps, 0, 99)) return false;
    if (d.grid.size() > kMostCars || (!d.grid.empty() && d.seeds.size() < d.grid.size())) return false;
    return std::all_of(d.grid.begin(), d.grid.end(), [&](int32_t g) { return in(g, 0, 13); });
}

uint32_t pack(const Controls& c) {
    return uint32_t(uint8_t(int8_t(std::clamp(c.steer, -127, 127)))) << 16 |
           uint32_t((c.throttle & 7) | (c.brake & 7) << 3 | (std::clamp(c.shift, -1, 1) + 1) << 6) << 24;
}

}  // namespace

bool ReplayFile::present() const {
    for (const std::string& p : {path_, path_ + ".new"})
        if (std::FILE* f = std::fopen(p.c_str(), "rb")) { std::fclose(f); return true; }
    return false;
}

bool ReplayFile::load(ReplayData& out) const {
    std::FILE* f = std::fopen(path_.c_str(), "rb");
    if (!f) f = std::fopen((path_ + ".new").c_str(), "rb");  // cut off between the two steps of save()
    if (!f) return false;
    std::fseek(f, 0, SEEK_END);
    const long size = std::ftell(f);
    std::fseek(f, 0, SEEK_SET);
    std::vector<uint8_t> d(size > long(kHead) + 4 && size <= long(kMostBytes) ? size_t(size) : 0);
    const bool read = !d.empty() && std::fread(d.data(), 1, d.size(), f) == d.size();
    std::fclose(f);
    if (!read || std::memcmp(d.data(), kMagic, 4) != 0 || get(&d[4]) != kReplayVersion) return false;
    const size_t end = d.size() - 4;
    if (get(&d[8]) != end - kHead || get(&d[end]) != sum(&d[kHead], end - kHead)) return false;
    size_t at = kHead;
    bool ok = true;
    auto next = [&]() -> uint32_t {
        if (at + 4 > end) { ok = false; return 0; }
        at += 4;
        return get(&d[at - 4]);
    };
    ReplayData r;
    numbers(r, [&](int32_t& v) { v = int32_t(next()); });
    const uint32_t seeds = next(), cars = next();
    if (!ok || seeds > kMostCars || cars > kMostCars) return false;
    for (uint32_t i = 0; i < seeds; ++i) r.seeds.push_back(next());
    for (uint32_t i = 0; i < cars; ++i) r.grid.push_back(int32_t(next()));
    const uint32_t frames = next();
    if (!ok || !frames || frames > ReplayData::kMostFrames || !sane(r)) return false;
    r.controls.reserve(frames);
    while (at < end) {
        const uint32_t v = next();
        const uint32_t b = v >> 24, n = v & 0xffff;
        if (!ok || !n || r.controls.size() + n > frames || (b >> 6) > 2) return false;
        Controls c;
        c.steer = int8_t(uint8_t(v >> 16));
        c.throttle = int(b & 7);
        c.brake = int(b >> 3 & 7);
        c.shift = int(b >> 6) - 1;
        r.controls.insert(r.controls.end(), n, c);
    }
    if (r.controls.size() != frames) return false;
    out = std::move(r);
    return true;
}

bool ReplayFile::save(const ReplayData& in) const {
    if (in.controls.empty() || in.controls.size() > ReplayData::kMostFrames || !sane(in)) return false;
    std::vector<uint8_t> o(kMagic, kMagic + 4);
    put(o, kReplayVersion);
    put(o, 0);  // the length, once known
    ReplayData head = in;
    numbers(head, [&](int32_t& v) { put(o, uint32_t(v)); });
    put(o, uint32_t(in.seeds.size()));
    put(o, uint32_t(in.grid.size()));
    for (uint32_t s : in.seeds) put(o, s);
    for (int32_t g : in.grid) put(o, uint32_t(g));
    put(o, uint32_t(in.controls.size()));
    for (size_t i = 0; i < in.controls.size();) {
        const uint32_t v = pack(in.controls[i]);
        uint32_t n = 1;
        while (n < 0xffff && i + n < in.controls.size() && pack(in.controls[i + n]) == v) ++n;
        put(o, v | n);
        i += n;
    }
    const uint32_t bytes = uint32_t(o.size() - kHead);
    for (int i = 0; i < 4; ++i) o[size_t(8 + i)] = uint8_t(bytes >> (8 * i));
    put(o, sum(&o[kHead], bytes));
    const std::string next = path_ + ".new";
    std::FILE* f = std::fopen(next.c_str(), "wb");
    if (!f) return false;
    const bool written = std::fwrite(o.data(), 1, o.size(), f) == o.size();
    if (std::fclose(f) != 0 || !written) { std::remove(next.c_str()); return false; }
    std::remove(path_.c_str());  // the Vita's rename does not replace
    return std::rename(next.c_str(), path_.c_str()) == 0;
}

bool ReplayFile::remove() const {
    std::remove((path_ + ".new").c_str());
    std::remove(path_.c_str());
    return !present();
}

}  // namespace rrv
