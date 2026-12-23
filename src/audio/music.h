// The disc's music: 256-byte ADPCM pieces at 44.1 kHz, interleaved across 2 channels
// (512-byte groups) or 4 channels (1024-byte groups, two stereo pairs) for files 2 and 4.
// Read and unpacked a little at a time, on a thread of its own.
#pragma once
#include <cstdint>
#include <mutex>
#include <string>
#include <vector>

#include "data/disc.h"

namespace rrv {

class Music {
public:
    bool open(const std::string& discPath) { return disc_.open(discPath); }

    // The game's thread. `file` is an entry of R5.ALL, or -1 for silence. held: read ahead
    // but not heard until start() (F_2a0838 with its second argument 1).
    void play(int file, float level, bool loop = true, int pair = 0, bool held = false);
    // F_2a0a80: what was put in held is heard from its start; nothing else changes.
    void start();
    bool held() const;
    void setPair(int pair);
    void setFade(float f);  // on top of its level
    void setGain(float g);  // SOUND SETUP's, over that
    int file() const { return file_; }
    // How far the sound thread has got into what plays, in seconds; negative once there is
    // nothing more to hear (or nothing plays).
    double heard() const;

    // The reading thread: fetches the next piece if there is room. False: nothing to do now.
    bool pump();
    // The sound thread: adds to interleaved 48 kHz stereo.
    void mix(float* out, int frames);

private:
    static constexpr int kRing = 1 << 16, kPairs = 64;  // frames held; pieces read at once
    Disc disc_;
    int file_ = -1;
    // The reader's own:
    uint32_t reading_ = 0;
    size_t next_ = 0;
    int before_[4][2] = {};
    std::vector<uint8_t> packed_;
    std::vector<int16_t> fresh_;

    mutable std::mutex lock_;  // for all below
    uint32_t request_ = 0;
    int wanted_ = -1, pair_ = 0;
    bool loop_ = true, ended_ = false, held_ = false;
    float level_ = 0, fade_ = 1, gain_ = 1;
    std::vector<int16_t> ring_;
    size_t read_ = 0, written_ = 0;  // frames, ever rising

    int part_ = 0;
    float now_ = 0;
    int16_t last_[2][4] = {};
    std::vector<int16_t> taken_;
};

}  // namespace rrv
