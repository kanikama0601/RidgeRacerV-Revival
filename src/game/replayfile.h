// A replay kept: what a race was set up with and what its driver did, frame by frame. The
// race is worked out again from these (Game::watchReplay), so a file holds no positions; a
// change to how cars or rivals are calculated makes older files run differently, and wants
// kReplayVersion raised (replayfile.cpp).
#pragma once
#include <array>
#include <cstdint>
#include <string>
#include <vector>

#include "game/vehicle.h"

namespace rrv {

struct ReplayData {
    static constexpr size_t kMostFrames = 600000;  // the longest 99 TRIAL's, and room to spare
    int32_t serial = 0;  // higher the later it was saved
    // The race, as Game keeps it. taClass: -1 none chosen.
    int32_t mode = 0, gp = 0, gpAt = 0, gpLaps = 3, duel = 0, taClass = -1, difficulty = 0;
    int32_t course = 0, time = 0, car = 0, manual = 0, song = 0;
    int32_t gridSteps = 0;  // frames on the grid before the countdown
    // How the player's car was dressed.
    int32_t model = 0, livery = 0, rims = 0, number = 99;
    std::array<uint8_t, 12> colours{};
    // How it went: milliseconds, the place (0: alone) of so many cars, the laps.
    int32_t total = 0, best = 0, place = 0, cars = 1, laps = 0;
    std::vector<uint32_t> seeds;  // the rivals'
    std::vector<int32_t> grid;    // and their places at the start; none: a race alone
    std::vector<Controls> controls;
};

class ReplayFile {
public:
    explicit ReplayFile(std::string path) : path_(std::move(path)) {}
    bool present() const;
    bool load(ReplayData& out) const;  // false: none, damaged, or of another version
    bool save(const ReplayData& in) const;
    bool remove() const;

private:
    std::string path_;
};

}  // namespace rrv
