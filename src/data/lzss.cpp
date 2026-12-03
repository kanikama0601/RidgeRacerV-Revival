#include "data/lzss.h"

#include <cstring>

namespace rrv {

static uint32_t rd32(const uint8_t* p) {
    return uint32_t(p[0]) | uint32_t(p[1]) << 8 | uint32_t(p[2]) << 16 | uint32_t(p[3]) << 24;
}

bool lzssParseHeader(const uint8_t* data, size_t size, LzssHeader& h) {
    if (size < kLzssHeaderSize) return false;
    h.offsetBits = data[0];
    h.flagBytes = data[1];
    h.unpacked = rd32(data + 2);
    h.packed = rd32(data + 6);
    if (h.offsetBits < 1 || h.offsetBits > 15) return false;
    if (h.flagBytes != 8) return false;
    if (h.unpacked == 0 || h.unpacked > 64u << 20) return false;
    return h.packed + kLzssHeaderSize <= size;
}

bool lzssUnpack(const uint8_t* data, size_t size, std::vector<uint8_t>& out) {
    LzssHeader h;
    if (!lzssParseHeader(data, size, h)) return false;
    out.resize(h.unpacked);

    const uint8_t* src = data + kLzssHeaderSize;
    const uint8_t* const end = src + h.packed;
    uint8_t* dst = out.data();
    uint8_t* const dstEnd = dst + h.unpacked;
    const uint32_t mask = (1u << h.offsetBits) - 1;
    const uint32_t maxLen = 1u << (16 - h.offsetBits);

    while (src < end && dst < dstEnd) {
        uint64_t flags = 0;
        for (int i = 0; i < h.flagBytes && src < end; ++i) flags |= uint64_t(*src++) << (8 * i);
        for (int bit = 0; bit < h.flagBytes * 8 && src < end && dst < dstEnd; ++bit, flags >>= 1) {
            if (flags & 1) {
                *dst++ = *src++;
                continue;
            }
            if (end - src < 2) return false;
            const uint32_t v = uint32_t(src[0]) << 8 | src[1];  // big-endian pair
            src += 2;
            uint32_t dist = v & mask;
            uint32_t len = v >> h.offsetBits;
            if (!dist) dist = mask + 1;  // 0 encodes the maximum
            if (!len) len = maxLen;
            if (dist > size_t(dst - out.data()) || len > size_t(dstEnd - dst)) return false;
            const uint8_t* ref = dst - dist;
            if (dist >= len) {
                std::memcpy(dst, ref, len);
                dst += len;
            } else {
                while (len--) *dst++ = *ref++;
            }
        }
    }
    return dst == dstEnd;
}

}  // namespace rrv
