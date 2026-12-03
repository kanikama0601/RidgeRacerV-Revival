// The disc's music: pairs of 256-byte pieces, left and right, of the sound chip's packed
// samples at 44.1 kHz. Read and unpacked a little at a time, on a thread of its own.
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

    // The game's thread. `file` is an entry of R5.ALL, or -1 for silence.
    void play(int file, float level, bool loop = true);
    void setFade(float f);  // on top of its level
    int file() const { return file_; }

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
    int before_[2][2] = {};
    std::vector<uint8_t> packed_;
    std::vector<int16_t> fresh_;

    std::mutex lock_;       // for all below
    uint32_t request_ = 0;
    int wanted_ = -1;
    bool loop_ = true, ended_ = false;
    float level_ = 0, fade_ = 1;
    std::vector<int16_t> ring_;
    size_t read_ = 0, written_ = 0;  // frames, ever rising

    int part_ = 0;
    float now_ = 0;
    int16_t last_[2][4] = {};
    std::vector<int16_t> taken_;
};

}  // namespace rrv
