#include "audio/bank.h"

#include <algorithm>

#include "data/bytes.h"
#include "data/disc.h"

namespace rrv {
namespace {
constexpr int kFilter[5][2] = {{0, 0}, {60, 0}, {115, -52}, {98, -55}, {122, -60}};

// Each file starts with a count and the offsets of its sections.
bool section(const std::vector<uint8_t>& f, uint32_t i, size_t& from, size_t& to) {
    if (f.size() < 4) return false;
    const uint32_t n = u32(&f[0]);
    if (i >= n || 4 + size_t(n) * 4 > f.size()) return false;
    from = u32(&f[4 + i * 4]);
    to = i + 1 < n ? u32(&f[8 + i * 4]) : f.size();
    return from <= to && to <= f.size();
}

void unpack(const uint8_t* p, size_t bytes, Wave& w) {
    int a = 0, b = 0;
    bool repeats = false;
    int start = 0;
    for (size_t o = 0; o + 16 <= bytes; o += 16) {
        const uint8_t flags = p[o + 1];
        if (flags & 4) start = int(w.pcm.size());
        w.pcm.resize(w.pcm.size() + 28);
        decodeAdpcm(p + o, &w.pcm[w.pcm.size() - 28], a, b);
        if (flags & 1) { repeats = flags & 2; break; }
    }
    w.length = int(w.pcm.size());
    w.loop = repeats && start < w.length ? start : -1;
    for (int i = 0; i < 3; ++i) w.pcm.push_back(w.loop >= 0 ? w.pcm[size_t(w.loop + i)] : int16_t(0));
}
}  // namespace

void decodeAdpcm(const uint8_t* p, int16_t* out, int& a, int& b) {
    const int shift = std::min(p[0] & 15, 12), filter = std::min(p[0] >> 4, 4);
    for (int i = 0; i < 28; ++i) {
        const int n = p[2 + i / 2] >> (i & 1 ? 4 : 0) & 15;
        const int s = ((n ^ 8) - 8) * 4096 >> shift;
        const int v = std::max(-32768, std::min(32767, s + ((a * kFilter[filter][0] + b * kFilter[filter][1] + 32) >> 6)));
        b = a;
        a = v;
        out[i] = int16_t(v);
    }
}

bool Bank::load(Disc& disc, int id) {
    waves.clear();
    extra.clear();
    std::vector<uint8_t> f, info;
    size_t vh, vhEnd, vb, vbEnd, list, listEnd;
    if (!disc.load(id, f) || !disc.load(id + 1, info) || !section(f, 0, vh, vhEnd) || !section(f, 1, vb, vbEnd) || !section(info, 1, list, listEnd)) return false;
    if (vhEnd - vh < 32 + 2048 || std::memcmp(&f[vh], "pBAV", 4) || listEnd - list < 8) return false;
    const int programs = u16(&f[vh + 18]), recordings = u16(&f[vh + 22]);
    const size_t tones = vh + 32 + 2048, sizes = tones + size_t(programs) * 512;
    if (programs > 128 || recordings > 254 || sizes + 512 > vhEnd) return false;
    const uint32_t described = u32(&info[list + 4]);
    first = int(u32(&info[list]));
    size_t d = list + 8;
    for (int p = 0; p < programs; ++p)
        for (int t = 0; t < f[vh + 32 + size_t(p) * 16] && t < 16; ++t) {
            const uint8_t* q = &f[tones + size_t(p) * 512 + size_t(t) * 32];
            Wave w;
            w.reverb = q[1] != 0;
            w.volume = q[2];
            // The original stores the two parts this way, odd as it looks.
            const int shift = int8_t(q[5]);
            w.note = shift < 0 ? q[4] << 8 | (shift + 256) : (q[4] + 1) << 8 | shift;
            w.adsr[0] = u16(q + 16);
            w.adsr[1] = u16(q + 18);
            const int number = u16(q + 22);
            if (number < 1 || number > recordings) return false;
            size_t from = vb;
            for (int i = 1; i < number; ++i) from += size_t(u16(&f[sizes + size_t(i) * 2])) * 8;
            const size_t bytes = size_t(u16(&f[sizes + size_t(number) * 2])) * 8;
            if (from + bytes > vbEnd) return false;
            unpack(&f[from], bytes, w);
            if (waves.size() < described && d + 12 <= listEnd) {
                w.hold = int(u16(&info[d]));
                w.core = int(u32(&info[d + 4]));
                w.jitter = int(u32(&info[d + 8]));
                d += 12;
            }
            waves.push_back(std::move(w));
        }
    size_t e, end;
    if (section(info, 2, e, end)) extra.assign(info.begin() + long(e), info.begin() + long(end));
    return !waves.empty();
}

void Bank::addStream(const uint8_t* p, size_t bytes, int note) {
    Wave w;
    w.note = note;
    unpack(p, bytes, w);
    waves.push_back(std::move(w));
}

}  // namespace rrv
