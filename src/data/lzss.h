// LZSS as used by the packed entries of R5.ALL.
#pragma once
#include <cstddef>
#include <cstdint>
#include <vector>

namespace rrv {

// Header: u8 offsetBits, u8 flagBytes, u32 unpackedSize, u32 packedSize.
struct LzssHeader {
    int offsetBits = 0;
    int flagBytes = 0;
    uint32_t unpacked = 0;
    uint32_t packed = 0;
};

constexpr size_t kLzssHeaderSize = 10;

// True when `data` starts with a plausible packed-file header for `size` bytes.
bool lzssParseHeader(const uint8_t* data, size_t size, LzssHeader& out);

// Unpacks a whole stream. Returns false on a malformed stream.
bool lzssUnpack(const uint8_t* data, size_t size, std::vector<uint8_t>& out);

// Unpacks the 8-bit flag LZSS stream used by sequence bundles (F_2388d8).
bool lzssUnpackSeq(const uint8_t* data, size_t size, std::vector<uint8_t>& out);

// Unpacks the LZH stream used by opening intertitles (F_248ae0).
bool lzhUnpack(const uint8_t* data, size_t size, std::vector<uint8_t>& out);

}  // namespace rrv
