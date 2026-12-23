#include "audio/audio.h"

#include <algorithm>
#include <cmath>

namespace rrv {

void Audio::mix(int16_t* out, int frames) {
    sum_.assign(size_t(frames) * 2, 0.f);
    voices.mix(sum_.data(), frames);
    music.mix(sum_.data(), frames);
    if (mono)
        for (size_t i = 0; i + 1 < sum_.size(); i += 2) sum_[i] = sum_[i + 1] = (sum_[i] + sum_[i + 1]) / 2;
    for (size_t i = 0; i < sum_.size(); ++i) out[i] = int16_t(std::max(-32768.f, std::min(32767.f, sum_[i] * 32767)));
}

}  // namespace rrv
