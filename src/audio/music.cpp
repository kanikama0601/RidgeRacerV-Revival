#include "audio/music.h"

#include <algorithm>

#include "audio/bank.h"

namespace rrv {
namespace {
constexpr size_t kPiece = 256, kPieceFrames = kPiece / 16 * 28;
constexpr int kStep = 3763;  // of 4096, as the original sets it: 44.1 kHz
}

void Music::play(int file, float level, bool loop, int pair, bool held) {
    file_ = file;
    std::lock_guard<std::mutex> g(lock_);
    ++request_;
    wanted_ = file;
    pair_ = pair;
    loop_ = loop;
    ended_ = file < 0;
    held_ = held && file >= 0;
    level_ = file < 0 ? 0 : level;
    fade_ = 1;
    read_ = written_ = 0;
}

void Music::start() {
    std::lock_guard<std::mutex> g(lock_);
    held_ = false;
}

bool Music::held() const {
    std::lock_guard<std::mutex> g(lock_);
    return held_;
}

void Music::setPair(int pair) {
    std::lock_guard<std::mutex> g(lock_);
    if (pair_ == pair) return;
    pair_ = pair;
    written_ = read_;
}

double Music::heard() const {
    std::lock_guard<std::mutex> g(lock_);
    if (wanted_ < 0 || (ended_ && read_ >= written_)) return -1;
    return double(read_) / 44100;
}

void Music::setGain(float g) {
    std::lock_guard<std::mutex> l(lock_);
    gain_ = g;
}

void Music::setFade(float f) {
    std::lock_guard<std::mutex> g(lock_);
    fade_ = f;
}

bool Music::pump() {
    int file, pair;
    bool loop;
    {
        std::lock_guard<std::mutex> g(lock_);
        if (ended_ || written_ - read_ + kPairs * kPieceFrames > size_t(kRing)) return false;
        if (reading_ != request_) {
            reading_ = request_;
            next_ = 0;
            for (auto& b : before_) b[0] = b[1] = 0;
        }
        file = wanted_;
        pair = pair_;
        loop = loop_;
    }
    const size_t channels = (file == 2 || file == 4) ? 4 : 2;  // F_2a0838: IDs 3 & 5 are 4-channel streams
    const size_t base = channels == 4 && pair == 1 ? 2 : 0;
    const size_t stride = kPiece * channels;
    const size_t pairs = disc_.stored(file) / stride;
    size_t n = std::min(size_t(kPairs), pairs - std::min(pairs, next_));
    packed_.resize(size_t(kPairs) * stride);
    const bool good = n > 0 && disc_.read(file, next_ * stride, n * stride, packed_.data());
    if (!good) n = 0;
    fresh_.resize(n * kPieceFrames * 2);
    for (size_t p = 0; p < n; ++p)
        for (size_t c = 0; c < channels; ++c)
            for (size_t b = 0; b < kPiece / 16; ++b) {
                int16_t s[28];
                decodeAdpcm(&packed_[(p * channels + c) * kPiece + b * 16], s, before_[c][0], before_[c][1]);
                if (c >= base && c < base + 2) {
                    const size_t side = c - base;
                    for (size_t i = 0; i < 28; ++i) fresh_[((p * kPiece / 16 + b) * 28 + i) * 2 + side] = s[i];
                }
            }
    next_ += n;

    std::lock_guard<std::mutex> g(lock_);
    if (reading_ != request_) return true;  // changed meanwhile
    if (ring_.empty()) ring_.resize(size_t(kRing) * 2);
    for (size_t i = 0; i < n * kPieceFrames; ++i, ++written_) {
        ring_[written_ % kRing * 2] = fresh_[i * 2];
        ring_[written_ % kRing * 2 + 1] = fresh_[i * 2 + 1];
    }
    if (next_ >= pairs) {
        if (loop && good) next_ = 0;
        else ended_ = true;
    }
    if (!good) ended_ = true;
    return true;
}

void Music::mix(float* out, int frames) {
    const size_t need = size_t(part_ + kStep * frames) >> 12;
    taken_.assign(need * 2, 0);
    float target;
    {
        std::lock_guard<std::mutex> g(lock_);
        const size_t n = held_ ? 0 : std::min(need, written_ - read_);
        for (size_t i = 0; i < n; ++i) {
            taken_[i * 2] = ring_[(read_ + i) % kRing * 2];
            taken_[i * 2 + 1] = ring_[(read_ + i) % kRing * 2 + 1];
        }
        target = held_ ? 0 : level_ * fade_ * gain_ / 32768;
        read_ += n;
    }
    const float change = (target - now_) / float(frames);
    size_t at = 0;
    for (int f = 0; f < frames; ++f) {
        for (int side = 0; side < 2; ++side) {
            const int16_t* p = last_[side];
            // A cubic through four neighbours.
            const float a = p[0], b = p[1], c = p[2], d = p[3], t = float(part_) / 4096;
            const float x = b + 0.5f * t * (c - a + t * (2 * a - 5 * b + 4 * c - d + t * (3 * (b - c) + d - a)));
            out[f * 2 + side] += x * now_;
        }
        now_ += change;
        part_ += kStep;
        if (part_ >= 4096) {
            part_ -= 4096;
            for (size_t side = 0; side < 2; ++side) {
                std::copy(last_[side] + 1, last_[side] + 4, last_[side]);
                last_[side][3] = taken_[at * 2 + side];
            }
            ++at;
        }
    }
}

}  // namespace rrv
