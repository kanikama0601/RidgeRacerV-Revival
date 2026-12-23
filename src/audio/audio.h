// Everything that is heard: the sound chip's voices and the music.
#pragma once
#include <atomic>

#include "audio/mixer.h"
#include "audio/music.h"

namespace rrv {

class Audio {
public:
    Mixer voices;
    Music music;
    std::atomic<bool> mono{false};  // both sides alike

    // The sound thread: 48 kHz stereo.
    void mix(int16_t* out, int frames);

private:
    std::vector<float> sum_;
};

}  // namespace rrv
