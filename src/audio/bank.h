// The disc's sound banks: short recordings packed as the PlayStation's sound chip plays
// them, with the pitch, loudness and envelope each is meant for.
#pragma once
#include <cstdint>
#include <vector>

namespace rrv {

class Disc;

// One 16-byte block holds 28 samples; `a` and `b` are the two before it.
void decodeAdpcm(const uint8_t* block, int16_t* out, int& a, int& b);

struct Wave {
    std::vector<int16_t> pcm;   // with three samples more than `length`, to blend with
    int length = 0, loop = -1;  // where it starts again, or -1
    int note = 60 << 8;         // which plays it at 48 kHz: semitones, and 128ths to add
    int volume = 127, core = 0, jitter = 0;
    bool reverb = false;
    uint16_t adsr[2] = {};
};

struct Bank {
    std::vector<Wave> waves;
    std::vector<uint8_t> extra;  // an engine's layers
    // File `id` holds the recordings, the next one what the game knows about them.
    bool load(Disc& disc, int id);
};

}  // namespace rrv
