// The original's way in and out (F_2587d0): slow, steady, slow. Full after `n` frames. It
// steps through its table in hundredths of a step.
#pragma once

namespace rrv {

inline float ease(int frame, int n, float full) {
    static const int kPart[20] = {0, 2, 5, 10, 21, 33, 48, 63, 78, 93, 108, 123, 138, 153, 167, 179, 190, 195, 198, 200};
    if (frame <= 0) return 0;
    if (frame >= n) return full;
    const float at = float(frame) * 19.f / float(n);
    const int i = int(at), part = int(at * 100.f) - i * 100;
    if (part == 0) return float(kPart[i]) * full / 200.f;
    return float(kPart[i] * (100 - part) + kPart[i + 1] * part) * full / 20000.f;
}

// In over `in` frames, held until `out`, gone again at `end` (F_2589b8).
inline float inAndOut(int frame, int in, int out, int end, float full) {
    if (frame < 0 || frame >= end) return 0;
    if (frame < in) return ease(frame, in, full);
    if (frame < out) return full;
    return ease(end - frame, end - out, full);
}

}  // namespace rrv
