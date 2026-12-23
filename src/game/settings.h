// What OPTION sets: the pad, the levels of what is heard, the brightness. The original keeps
// its own beside the records (0x1e2dc30 on); the buttons and the brightness are this port's.
#pragma once
#include <algorithm>
#include <cmath>
#include <cstdint>
#include <cstdlib>

namespace rrv {

struct Settings {
    enum Action { kThrottle, kBrake, kShiftUp, kShiftDown, kView, kActions };
    enum Key { kCross, kCircle, kSquare, kTriangle, kL, kR, kUp, kDown, kStickUp, kStickDown, kKeys };
    enum Volume { kBgm, kSe, kVoice, kVolumes };
    static constexpr int kDeadStep = 8, kDeadMost = 64;
    static constexpr int kVolumeMost = 15, kVolumePlain = 13;  // F_279c98: the thirteenth of fifteen
    static constexpr int kBrightMost = 10, kBrightPlain = 5;

    int32_t key[kActions] = {kCross, kSquare, kR, kL, kTriangle};
    int32_t dead = 32;  // of the stick's 127: nothing within it
    int32_t volume[kVolumes] = {kVolumePlain, kVolumePlain, kVolumePlain};
    int32_t mono = 0;
    int32_t brightness = kBrightPlain;

    // Gives `action` the button; the one that had it takes this one's, so none is left without.
    void bind(int action, int to) {
        for (int k = 0; k < kActions; ++k)
            if (k != action && key[k] == to) key[k] = key[action];
        key[action] = to;
    }
    // F_29b2a8: a step is a decibel; none at all is silence.
    float gain(int which) const { return volume[which] <= 0 ? 0 : std::pow(10.f, float(volume[which] - kVolumePlain) / 20); }
    float light() const { return 1 + float(brightness - kBrightPlain) * 0.08f; }
    // The stick, -128 to 127, as -127 to 127.
    int steer(int x) const {
        const int a = std::min(std::abs(x), 127) - dead;
        return a <= 0 ? 0 : (x < 0 ? -1 : 1) * a * 127 / (127 - dead);
    }
    // Values from a file, brought to what can be.
    void tidy() {
        bool good = true;
        for (int i = 0; i < kActions; ++i) {
            good = good && key[i] >= 0 && key[i] < kKeys;
            for (int k = 0; k < i; ++k) good = good && key[k] != key[i];
        }
        if (!good) { const Settings plain; std::copy(plain.key, plain.key + kActions, key); }
        dead = std::clamp(dead, 0, kDeadMost) / kDeadStep * kDeadStep;
        for (int32_t& v : volume) v = std::clamp(v, 0, kVolumeMost);
        mono = mono != 0;
        brightness = std::clamp(brightness, 0, kBrightMost);
    }
};

}  // namespace rrv
