#pragma once
#include <cstdint>
#include <cstring>
namespace rrv {
template <class T>
inline T rd(const uint8_t* p) { T v; std::memcpy(&v, p, sizeof v); return v; }
inline uint16_t u16(const uint8_t* p) { return rd<uint16_t>(p); }
inline int16_t s16(const uint8_t* p) { return rd<int16_t>(p); }
inline uint32_t u32(const uint8_t* p) { return rd<uint32_t>(p); }
inline uint64_t u64(const uint8_t* p) { return rd<uint64_t>(p); }
inline float f32(const uint8_t* p) { return rd<float>(p); }
}  // namespace rrv
