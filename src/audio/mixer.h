// Plays the game's sounds the way the PlayStation 2's sound chip does: 48 voices with
// envelopes, two echo units, 48 kHz stereo. The game changes voices from its own thread;
// mix() runs on the sound thread.
#pragma once
#include <atomic>
#include <cstdint>
#include <memory>
#include <mutex>
#include <vector>

#include "audio/bank.h"

namespace rrv {

// Refers to one playing of a sound; harmless once that is over.
struct Voice { int at = -1; uint32_t serial = 0; };

class Mixer {
public:
    static constexpr int kVoices = 48, kRate = 48000;
    static constexpr int kPlain = 60 << 8;  // the pitch of a sound nobody changes
    static constexpr int kBothFull = 256;   // a pan: both sides whole (F_296450), past the pan law

    Mixer();

    // ---- The game's thread ----
    // pitch: semitones << 8 and 128ths; volume: 0..65535; pan: 0 right, 64 middle,
    // 127 left, and on to 255 behind, where the two sides oppose each other; or kBothFull.
    // talk: a voice speaking, whose gain is its own.
    // steady: a menu's sound, which neither the level nor silence() touches.
    Voice play(const std::shared_ptr<const Bank>& bank, int wave, int pitch, int volume, int pan, bool steady = false, bool talk = false);
    void set(Voice v, int pitch, int volume);
    void pan(Voice v, int pan);
    void release(Voice& v);
    bool sounding(Voice v) const;   // up to the end of its fade
    bool held(Voice v) const;       // and not released
    void silence();
    void setLevel(float l) { level_ = l; }
    void setSteadyLevel(float l) { steadyLevel_ = l; }  // once, before anything plays
    void setGain(float effects, float talk) { gain_[0] = effects; gain_[1] = talk; }  // SOUND SETUP's, over all of them
    void setEcho(int core, int depth) { depth_[core] = depth; }  // 0..0x7fff
    void commit();                  // hands a frame's changes over
    uint64_t mixed() const { return mixed_.load(std::memory_order_relaxed); }  // frames ever mixed

    // ---- The sound thread ----
    void mix(float* out, int frames);  // adds to interleaved stereo, 1 is full scale

private:
    struct Slot {
        uint32_t serial = 0;
        bool released = false, steady = false, talk = false;
        std::shared_ptr<const Bank> bank;
        int wave = 0;
        float step = 1, left = 0, right = 0;
    };
    struct Plan { int pitch = 0, volume = 0, pan = 64, jitter = 0; float left = 0, right = 0; bool fresh = false; };
    struct Envelope {
        enum Stage { Attack, Decay, Sustain, Release, Over } stage = Attack;
        int level = 0, wait = 0;
    };
    struct Playing { Slot s; double at = 0; float left = 0, right = 0; Envelope env; };
    struct Echo {
        explicit Echo(const uint16_t* values, int samples);
        void run(float l, float r, float& outL, float& outR);
        float& cell(int offset);
        std::vector<float> memory;
        int at = 0;
        float v[10];      // the unit's multipliers
        int apf[2], m[20];
        // The last 39 samples heard and 20 echoes, each kept twice over so as to be read in a row.
        float in[2][78] = {}, out[2][40] = {};
        int heard = 0, made = 0;
        bool half = false;
    };
    static bool advance(Envelope& e, const uint16_t* adsr);  // false: nothing will change soon
    Plan* planOf(Voice v);
    void place(Plan& p, const Wave& w, float& left, float& right) const;
    float stepOf(const Plan& p, const Wave& w) const;

    Slot slots_[kVoices];
    Plan plans_[kVoices];
    uint32_t next_ = 1, seed_ = 1;
    float level_ = 1, steadyLevel_ = 1, gain_[2] = {1, 1};
    int depth_[2] = {};
    std::atomic<uint32_t> over_[kVoices];
    std::atomic<uint64_t> mixed_{0};

    std::mutex lock_;
    Slot handed_[kVoices];
    float handedLevel_ = 1, handedGain_[2] = {1, 1}, handedDepth_[2] = {};

    Playing playing_[kVoices];
    float mixLevel_ = 1, mixDepth_[2] = {};
    Echo echo_[2];
    std::vector<float> wet_[2], first_;  // what each echo is given; all the first core gives
    float blend_[257][4];
    int pans_[128];
};

}  // namespace rrv
