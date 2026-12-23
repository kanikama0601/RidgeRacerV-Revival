#include "audio/mixer.h"

#include <algorithm>
#include <cmath>

namespace rrv {
namespace {
// What the original's driver writes for the echoes it asks for: a small studio on the
// first core and a medium one on the second.
constexpr uint16_t kSmallStudio[32] = {0x33,  0x25,  0x70f0, 0x4fa8, 0xbce0, 0x4410, 0xc0f0, 0x9c00, 0x5280, 0x4ec0, 0x3e4,
                                       0x31b, 0x3a4, 0x2af,  0x372,  0x266,  0x31c,  0x25d,  0x25c,  0x18e,  0x22f,  0x135,
                                       0x1d2, 0xb7,  0x18f,  0xb5,   0xb4,   0x80,   0x4c,   0x26,   0x8000, 0x8000};
constexpr uint16_t kMediumStudio[32] = {0xb1,  0x7f,  0x70f0, 0x4fa8, 0xbce0, 0x4510, 0xbef0, 0xb4c0, 0x5280, 0x4ec0, 0x904,
                                        0x76b, 0x824, 0x65f,  0x7a2,  0x616,  0x76c,  0x5ed,  0x5ec,  0x42e,  0x50f,  0x305,
                                        0x462, 0x2b7, 0x42f,  0x265,  0x264,  0x1b2,  0x100,  0x80,   0x8000, 0x8000};
constexpr float kFull = 1 / 32768.f;
// An echo comes back the other way up, as measured on a recording of the original's menus
// against the narration on its disc.
constexpr float kReturn = -1;
constexpr int kTop = 0x7fff;
}  // namespace

Mixer::Echo::Echo(const uint16_t* p, int samples) : memory(size_t(samples), 0.f) {
    apf[0] = p[0] * 4;
    apf[1] = p[1] * 4;
    for (int i = 0; i < 8; ++i) v[i] = float(int16_t(p[2 + i])) * kFull;
    for (int i = 0; i < 20; ++i) m[i] = p[10 + i] * 4;
    v[8] = float(int16_t(p[30])) * kFull;
    v[9] = float(int16_t(p[31])) * kFull;
}

float& Mixer::Echo::cell(int offset) {
    const int n = int(memory.size());
    int i = at + offset;
    while (i >= n) i -= n;
    while (i < 0) i += n;
    return memory[size_t(i)];
}

// The chip's own filter between 48 kHz and the echo's 24: 39 taps, of which every second is
// none but the middle one, a half. These are the others, from the outermost in.
namespace {
constexpr float kHalfBand[10] = {-0x1 * kFull, 0x2 * kFull, -0xa * kFull, 0x23 * kFull, -0x67 * kFull, 0x10a * kFull, -0x268 * kFull, 0x534 * kFull, -0xb90 * kFull, 0x2806 * kFull};
}

// Works at 24 kHz, as the chip does. Between two echoes nothing is put in, so that the filter
// gives them back at half their size.
void Mixer::Echo::run(float l, float r, float& left, float& right) {
    in[0][heard] = in[0][heard + 39] = l;
    in[1][heard] = in[1][heard + 39] = r;
    if (++heard == 39) heard = 0;
    half = !half;
    if (!half) {
        float x[2];
        for (int side = 0; side < 2; ++side) {
            const float* p = &in[side][heard];
            float sum = p[19] * 0.5f;
            for (int i = 0; i < 10; ++i) sum += (p[i * 2] + p[38 - i * 2]) * kHalfBand[i];
            x[side] = sum * v[8 + side];
        }
        enum { SameL, SameR, Comb1L, Comb1R, Comb2L, Comb2R, FromSameL, FromSameR, DiffL, DiffR, Comb3L, Comb3R, Comb4L, Comb4R, FromDiffL, FromDiffR, Apf1L, Apf1R, Apf2L, Apf2R };
        auto reflect = [&](int to, int from, float x) {
            const float before = cell(m[to] - 1);
            cell(m[to]) = (x + cell(m[from]) * v[5] - before) * v[0] + before;
        };
        reflect(SameL, FromSameL, x[0]);
        reflect(SameR, FromSameR, x[1]);
        reflect(DiffL, FromDiffR, x[0]);
        reflect(DiffR, FromDiffL, x[1]);
        for (int side = 0; side < 2; ++side) {
            float x = cell(m[Comb1L + side]) * v[1] + cell(m[Comb2L + side]) * v[2] + cell(m[Comb3L + side]) * v[3] + cell(m[Comb4L + side]) * v[4];
            for (int k = 0; k < 2; ++k) {
                const int to = m[(k ? Apf2L : Apf1L) + side];
                const float old = cell(to - apf[k]);
                x -= old * v[6 + k];
                x = std::max(-1.f, std::min(1.f, x));
                cell(to) = x;
                x = x * v[6 + k] + old;
            }
            out[side][made] = out[side][made + 20] = x;
        }
        if (++made == 20) made = 0;
        if (++at >= int(memory.size())) at = 0;
    }
    float back[2];
    for (int side = 0; side < 2; ++side) {
        const float* p = &out[side][made];  // the oldest first
        if (half) {
            back[side] = p[10] * 0.5f;
            continue;
        }
        float sum = 0;
        for (int i = 0; i < 10; ++i) sum += (p[i] + p[19 - i]) * kHalfBand[i];
        back[side] = sum;
    }
    left = back[0];
    right = back[1];
}

Mixer::Mixer() : echo_{Echo(kSmallStudio, 0x1f40 / 2), Echo(kMediumStudio, 0x4840 / 2)} {
    for (auto& o : over_) o = 0;
    // The chip blends four samples by a bell curve; its table at whole samples is
    // 0.147, 0.701, 0.149 and 0, which this curve meets.
    for (int i = 0; i <= 256; ++i) {
        const float f = float(i) / 256;
        float sum = 0;
        for (int k = 0; k < 4; ++k) {
            const float d = f + 1 - float(k);
            sum += blend_[i][k] = std::exp(-1.558f * d * d);
        }
        for (float& b : blend_[i]) b /= sum;
    }
    for (int i = 0; i < 128; ++i) pans_[i] = std::min(16383, int(16384 * std::sin(float(i <= 63 ? i : i - 1) * 3.14159265f / 252)));
}

// ---- The game's thread ----------------------------------------------------

Mixer::Plan* Mixer::planOf(Voice v) { return sounding(v) ? &plans_[v.at] : nullptr; }

bool Mixer::sounding(Voice v) const {
    return v.at >= 0 && slots_[v.at].serial == v.serial && over_[v.at].load(std::memory_order_relaxed) != v.serial;
}
bool Mixer::held(Voice v) const { return sounding(v) && !slots_[v.at].released; }

void Mixer::place(Plan& p, const Wave& w, float& left, float& right) const {
    if (p.pan == kBothFull) {
        left = right = float(p.volume) / 65536 * float(w.volume) / 128;
        return;
    }
    const bool behind = p.pan >= 128;
    const int at = behind ? 255 - p.pan : p.pan;
    const float k = float(p.volume) / 65536 * float(w.volume) / 128 / 16383 * (behind ? -1.f : 1.f);
    left = float(pans_[at]) * k;
    right = float(pans_[127 - at]) * k;
}

float Mixer::stepOf(const Plan& p, const Wave& w) const {
    const int pitch = std::max(0, std::min(127 << 8, p.pitch + p.jitter));
    const float semitones = float((pitch >> 8) - (w.note >> 8)) + float((pitch & 255) + (w.note & 255)) / 128;
    return std::min(std::exp2(semitones / 12), 0x3fff / 4096.f);
}

Voice Mixer::play(const std::shared_ptr<const Bank>& bank, int wave, int pitch, int volume, int pan, bool steady, bool talk) {
    if (!bank || wave < 0 || wave >= int(bank->waves.size())) return {};
    const Wave& w = bank->waves[size_t(wave)];
    if (w.length < 1) return {};
    const int from = w.core == 2 ? 24 : 0, to = w.core == 1 ? 24 : kVoices;
    for (int i = from; i < to; ++i) {
        Slot& s = slots_[i];
        if (s.serial && over_[i].load(std::memory_order_relaxed) != s.serial) continue;
        s.serial = next_++;
        if (!next_) next_ = 1;
        s.released = false;
        s.steady = steady;
        s.talk = talk;
        s.bank = bank;
        s.wave = wave;
        Plan& p = plans_[i];
        seed_ = seed_ * 1103515245u + 12345;
        p = {pitch, volume, pan, 0, 0, 0, true};
        if (w.jitter) p.jitter = (int(seed_ >> 16 & 0x7fff) % (w.jitter * 2) - w.jitter) * 12;
        return {i, s.serial};
    }
    return {};
}

void Mixer::set(Voice v, int pitch, int volume) {
    if (Plan* p = planOf(v)) { p->pitch = pitch; p->volume = volume; }
}
void Mixer::pan(Voice v, int pan) {
    if (Plan* p = planOf(v)) p->pan = pan;
}
void Mixer::release(Voice& v) {
    if (sounding(v)) slots_[v.at].released = true;
}
void Mixer::silence() {
    for (Slot& s : slots_)
        if (!s.steady) s.released = true;
}

void Mixer::commit() {
    for (int i = 0; i < kVoices; ++i) {
        Slot& s = slots_[i];
        if (!s.serial) continue;
        // A sound that is over lets go of its bank, which may be all that kept it.
        if (over_[i].load(std::memory_order_relaxed) == s.serial) { s.bank.reset(); continue; }
        const Wave& w = s.bank->waves[size_t(s.wave)];
        Plan& p = plans_[i];
        float left, right;
        place(p, w, left, right);
        // A playing voice changes its loudness by at most half the range in a frame.
        auto toward = [&](float& now, float target) { now = p.fresh ? target : now + std::max(-0.5f, std::min(0.5f, target - now)); };
        toward(p.left, left);
        toward(p.right, right);
        p.fresh = false;
        s.left = p.left;
        s.right = p.right;
        s.step = stepOf(p, w);
    }
    std::lock_guard<std::mutex> g(lock_);
    for (int i = 0; i < kVoices; ++i) {
        Slot& h = handed_[i];
        const Slot& s = slots_[i];
        if (h.serial != s.serial) { h = s; continue; }
        if (!s.bank) h.bank.reset();
        h.released = s.released;
        h.step = s.step;
        h.left = s.left;
        h.right = s.right;
    }
    handedLevel_ = level_;
    std::copy(gain_, gain_ + 2, handedGain_);
    for (int c = 0; c < 2; ++c) handedDepth_[c] = float(depth_[c]) * kFull;
}

// ---- The sound thread -----------------------------------------------------

bool Mixer::advance(Envelope& e, const uint16_t* adsr) {
    if (e.wait > 0) { --e.wait; return true; }
    int shift, step, floor = 0;
    bool curved, down;
    switch (e.stage) {
    case Envelope::Attack: shift = adsr[0] >> 10 & 31; step = 7 - (adsr[0] >> 8 & 3); curved = adsr[0] & 0x8000; down = false; break;
    case Envelope::Decay: shift = adsr[0] >> 4 & 15; step = -8; curved = down = true; floor = ((adsr[0] & 15) + 1) * 0x800; break;
    case Envelope::Sustain:
        shift = adsr[1] >> 8 & 31;
        down = adsr[1] & 0x4000;
        curved = adsr[1] & 0x8000;
        step = (adsr[1] >> 6 & 3);
        step = down ? step - 8 : 7 - step;
        if (shift >= 28) return false;  // minutes long
        break;
    case Envelope::Release: shift = adsr[1] & 31; step = -8; curved = adsr[1] & 32; down = true; break;
    default: return false;
    }
    int wait = 1 << std::max(0, shift - 11);
    step *= 1 << std::max(0, 11 - shift);
    if (curved && !down && e.level > 0x6000) wait *= 4;
    if (curved && down) step = step * e.level >> 15;
    e.level = std::max(0, std::min(kTop, e.level + step));
    e.wait = wait - 1;
    if (e.stage == Envelope::Attack && e.level == kTop) { e.stage = Envelope::Decay; e.wait = 0; }
    if (e.stage == Envelope::Decay && e.level <= floor) { e.stage = Envelope::Sustain; e.wait = 0; }
    if (e.stage == Envelope::Release && e.level == 0) e.stage = Envelope::Over;
    return true;
}

void Mixer::mix(float* out, int frames) {
    float level, gain[2];
    {
        std::lock_guard<std::mutex> g(lock_);
        for (int i = 0; i < kVoices; ++i) {
            Playing& p = playing_[i];
            const Slot& h = handed_[i];
            if (p.s.serial != h.serial) {
                p = {};
                p.s = h;
                p.left = h.left;
                p.right = h.right;
            }
            p.s.step = h.step;
            p.s.left = h.left;
            p.s.right = h.right;
            p.s.released = h.released;
        }
        level = handedLevel_;
        std::copy(handedGain_, handedGain_ + 2, gain);
        mixDepth_[0] = handedDepth_[0];
        mixDepth_[1] = handedDepth_[1];
    }
    for (auto& w : wet_) w.assign(size_t(frames) * 2, 0.f);
    first_.assign(size_t(frames) * 2, 0.f);
    const float levelStep = (level - mixLevel_) / float(frames);
    for (int i = 0; i < kVoices; ++i) {
        Playing& p = playing_[i];
        if (!p.s.serial || p.env.stage == Envelope::Over || over_[i].load(std::memory_order_relaxed) == p.s.serial) continue;
        const Wave& w = p.s.bank->waves[size_t(p.s.wave)];
        if (p.s.released && p.env.stage != Envelope::Release) { p.env.stage = Envelope::Release; p.env.wait = 0; }
        const float dl = (p.s.left - p.left) / float(frames), dr = (p.s.right - p.right) / float(frames);
        float* wet = w.reverb && mixDepth_[i / 24] > 0 ? wet_[i / 24].data() : nullptr;
        float* dry = i < 24 ? first_.data() : out;
        const int16_t* pcm = w.pcm.data();
        float l = p.left, r = p.right, env = float(p.env.level) * kFull * kFull, most = gain[p.s.talk], lv = (p.s.steady ? steadyLevel_ : mixLevel_) * most;
        const float lvStep = p.s.steady ? 0 : levelStep * most;
        int at = int(p.at);
        float part = float(p.at - at);
        const float step = p.s.step;
        bool moving = true;
        for (int f = 0; f < frames; ++f) {
            if (moving) {
                moving = advance(p.env, w.adsr);
                env = float(p.env.level) * kFull * kFull;
            }
            const float* b = blend_[int(part * 256)];
            const float x = (float(pcm[at]) * b[0] + float(pcm[at + 1]) * b[1] + float(pcm[at + 2]) * b[2] + float(pcm[at + 3]) * b[3]) * env * lv;
            dry[f * 2] += x * l;
            dry[f * 2 + 1] += x * r;
            if (wet) { wet[f * 2] += x * l; wet[f * 2 + 1] += x * r; }
            l += dl;
            r += dr;
            lv += lvStep;
            part += step;
            const int whole = int(part);
            at += whole;
            part -= float(whole);
            if (at >= w.length) {
                if (w.loop < 0) { p.env.stage = Envelope::Over; break; }
                at = w.loop + (at - w.length) % (w.length - w.loop);
            }
            if (p.env.stage == Envelope::Over) break;
        }
        p.at = double(at) + double(part);
        p.left = p.s.left;
        p.right = p.s.right;
        if (p.env.stage == Envelope::Over) {
            over_[i].store(p.s.serial, std::memory_order_relaxed);
            p.s.bank.reset();
        }
    }
    mixLevel_ = level;
    mixed_.fetch_add(uint64_t(frames), std::memory_order_relaxed);
    // The first core's sound, its echo with it, goes through the second: to be heard, and into
    // the second's echo whatever its sounds ask for (the driver leaves both mixers, 0x198 and
    // 0x598, at 0xfff and the second's input volume at 0x7fff).
    const float depth0 = mixDepth_[0] * kReturn, depth1 = mixDepth_[1] * kReturn;
    for (size_t f = 0; f < size_t(frames) * 2; f += 2) {
        float l, r;
        echo_[0].run(wet_[0][f], wet_[0][f + 1], l, r);
        const float left = first_[f] + l * depth0, right = first_[f + 1] + r * depth0;
        echo_[1].run(wet_[1][f] + left, wet_[1][f + 1] + right, l, r);
        out[f] += left + l * depth1;
        out[f + 1] += right + r * depth1;
    }
}

}  // namespace rrv
