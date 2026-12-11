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

bool lzssUnpackSeq(const uint8_t* data, size_t size, std::vector<uint8_t>& out) {
    out.clear();
    if (!data || size < 2) return false;
    size_t p = 0;
    const int offsetBits = data[p++];
    if (offsetBits < 1 || offsetBits > 15) return false;
    const uint32_t distMask = (1u << offsetBits) - 1;
    const uint32_t maxDist = distMask + 1;
    const uint32_t maxLen = 1u << (16 - offsetBits);

    uint8_t flags = data[p++];
    while (flags != 0) {
        uint8_t bit = flags & 1;
        flags >>= 1;
        if (flags == 0) {
            if (p >= size) return false;
            flags = data[p++];
            continue;
        }
        for (;;) {
            const uint8_t nextFlags = flags >> 1;
            const uint8_t nextBit = flags & 1;
            if (out.size() > (16u << 20)) return false;
            if (bit) {
                if (p >= size) return false;
                out.push_back(data[p++]);
            } else {
                if (p + 2 > size) return false;
                const uint32_t v = uint32_t(data[p]) << 8 | data[p + 1];
                p += 2;
                uint32_t dist = v & distMask;
                if (dist == 0) dist = maxDist;
                uint32_t len = v >> offsetBits;
                if (len == 0) len = maxLen;
                if (dist > out.size()) return false;
                for (uint32_t i = 0; i < len; ++i) out.push_back(out[out.size() - dist]);
            }
            flags = nextFlags;
            bit = nextBit;
            if (flags == 0) break;
        }
        if (p >= size) return false;
        flags = data[p++];
    }
    return true;
}

bool lzhUnpack(const uint8_t* data, size_t size, std::vector<uint8_t>& out) {
    out.clear();
    if (!data || size < 1) return false;
    size_t src = 0;
    int64_t remaining = data[src++];
    uint16_t subbitbuf = 0, bitbuf = 0;
    int16_t bitcount = 0;
    uint16_t blocksize = 0;
    int error = 0;

    uint8_t ptLen[19] = {};
    uint16_t ptTable[256] = {};
    uint8_t cLen[510] = {};
    uint16_t cTable[4096] = {};
    uint16_t left[1020] = {}, right[1020] = {};

    auto fillbuf = [&](int n) {
        bitbuf = uint16_t(bitbuf << n);
        while (n > bitcount) {
            n -= bitcount;
            bitbuf = uint16_t(bitbuf | (subbitbuf << n));
            subbitbuf = src < size ? data[src++] : 0;
            bitcount = 8;
        }
        bitcount = int16_t(bitcount - n);
        bitbuf = uint16_t(bitbuf | (subbitbuf >> bitcount));
    };
    auto getbits = [&](int n) -> uint16_t {
        const uint16_t x = uint16_t(bitbuf >> (16 - n));
        fillbuf(n);
        return x;
    };
    auto makeTable = [&](int nchar, const uint8_t* bitlen, int tablebits, uint16_t* table) {
        uint16_t count[17] = {}, weight[17] = {}, start[18] = {};
        for (int i = 0; i < nchar; ++i) ++count[bitlen[i]];
        start[1] = 0;
        for (int i = 1; i <= 16; ++i) start[i + 1] = uint16_t(start[i] + (count[i] << (16 - i)));
        if (start[17] != 0) { error = 2; return; }
        const int jutbits = 16 - tablebits;
        for (int i = 1; i <= tablebits; ++i) {
            start[i] >>= jutbits;
            weight[i] = uint16_t(1u << (tablebits - i));
        }
        for (int i = tablebits + 1; i <= 16; ++i) weight[i] = uint16_t(1u << (16 - i));
        const int zeroStart = start[tablebits + 1] >> jutbits;
        if (zeroStart != 0) {
            const int k = 1 << tablebits;
            if (zeroStart != k)
                for (int i = zeroStart; i < k; ++i) table[i] = 0;
        }
        uint16_t avail = uint16_t(nchar);
        const uint16_t mask = uint16_t(1u << (15 - tablebits));
        for (int ch = 0; ch < nchar; ++ch) {
            const int len = bitlen[ch];
            if (!len) continue;
            const uint16_t next = uint16_t(start[len] + weight[len]);
            if (len <= tablebits) {
                for (uint16_t i = start[len]; i < next; ++i) table[i] = uint16_t(ch);
            } else {
                uint16_t k = start[len];
                uint16_t* p = &table[k >> jutbits];
                for (int i = len - tablebits; i != 0; --i) {
                    if (*p == 0) {
                        if (avail >= 1020) { error = 2; return; }
                        left[avail] = right[avail] = 0;
                        *p = avail++;
                    }
                    p = (k & mask) ? &right[*p] : &left[*p];
                    k = uint16_t(k << 1);
                }
                *p = uint16_t(ch);
            }
            start[len] = next;
        }
    };
    auto readPtLen = [&](int nn, int nbit, int iSpecial) {
        if (error) return;
        const int n = getbits(nbit);
        if (n == 0) {
            const uint16_t c = getbits(nbit);
            for (int i = 0; i < nn; ++i) ptLen[i] = 0;
            for (int i = 0; i < 256; ++i) ptTable[i] = c;
        } else {
            int i = 0;
            while (i < n && i < nn) {
                int c = bitbuf >> 13;
                if (c == 7) {
                    uint16_t mask = 1u << 12;
                    while (mask & bitbuf) { mask >>= 1; ++c; }
                }
                fillbuf(c < 7 ? 3 : c - 3);
                ptLen[i++] = uint8_t(c);
                if (i == iSpecial) {
                    int z = getbits(2);
                    while (z-- > 0 && i < nn) ptLen[i++] = 0;
                }
            }
            while (i < nn) ptLen[i++] = 0;
            makeTable(nn, ptLen, 8, ptTable);
        }
    };
    auto readCLen = [&]() {
        if (error) return;
        const int n = getbits(9);
        if (n == 0) {
            const uint16_t c = getbits(9);
            for (int i = 0; i < 510; ++i) cLen[i] = 0;
            for (int i = 0; i < 4096; ++i) cTable[i] = c;
        } else {
            int i = 0;
            while (i < n && i < 510) {
                uint16_t c = ptTable[bitbuf >> 8];
                if (c >= 19) {
                    uint16_t mask = 1u << 7;
                    do {
                        c = (bitbuf & mask) ? right[c] : left[c];
                        mask >>= 1;
                    } while (c >= 19 && mask);
                }
                fillbuf(ptLen[c]);
                if (c <= 2) {
                    int z = c == 0 ? 1 : c == 1 ? getbits(4) + 3 : getbits(9) + 20;
                    while (z-- > 0 && i < 510) cLen[i++] = 0;
                } else {
                    cLen[i++] = uint8_t(c - 2);
                }
            }
            while (i < 510) cLen[i++] = 0;
            makeTable(510, cLen, 12, cTable);
        }
    };
    auto decodeC = [&]() -> uint16_t {
        if (blocksize == 0) {
            if (--remaining < 0) { error = 1; return 0; }
            blocksize = getbits(16);
            readPtLen(19, 5, 3);
            readCLen();
            readPtLen(16, 4, -1);
            if (error) return 0;
        }
        --blocksize;
        uint16_t j = cTable[bitbuf >> 4];
        if (j >= 510) {
            uint16_t mask = 1u << 3;
            do {
                j = (bitbuf & mask) ? right[j] : left[j];
                mask >>= 1;
            } while (j >= 510 && mask);
        }
        fillbuf(cLen[j]);
        return j;
    };
    auto decodeP = [&]() -> uint16_t {
        uint16_t j = ptTable[bitbuf >> 8];
        if (j >= 16) {
            uint16_t mask = 1u << 7;
            do {
                j = (bitbuf & mask) ? right[j] : left[j];
                mask >>= 1;
            } while (j >= 16 && mask);
        }
        fillbuf(ptLen[j]);
        if (j != 0) {
            --j;
            j = uint16_t((1u << j) + getbits(j));
        }
        return j;
    };

    fillbuf(16);
    for (;;) {
        const uint16_t c = decodeC();
        if (error) break;
        if (out.size() > (16u << 20)) return false;
        if (c < 256) {
            out.push_back(uint8_t(c));
        } else {
            const size_t dist = size_t(decodeP()) + 1;
            const size_t len = size_t(c) - 253;
            if (dist > out.size()) return false;
            for (size_t i = 0; i < len; ++i) out.push_back(out[out.size() - dist]);
        }
    }
    return error == 1;
}

}  // namespace rrv
