#pragma once

#include <array>
#include <cstdlib>

#include "common/common_types.h"

u32 crc32(const u8* data, size_t size);

#include <cstring>

#ifdef __aarch64__
#include <arm_acle.h>
// Computes CRC32C
inline u32 crc32(const u8* data, size_t size) {
  u32 result = 0xffffffff;
  while (size >= 4) {
    result = __crc32cw(result, *reinterpret_cast<const u32*>(data));
    data += 4;
    size -= 4;
  }
  while (size) {
    result = __crc32cb(result, *data);
    data++;
    size--;
  }
  return ~result;
}
#elif defined(__arm__)
// Computes CRC32C. ARMv7 has no instruction for it.
inline u32 crc32(const u8* data, size_t size) {
  static constexpr auto table = []() {
    std::array<u32, 256> t{};
    for (u32 i = 0; i < 256; i++) {
      u32 n = i;
      for (int bit = 0; bit < 8; bit++) {
        n = (n & 1) ? (n >> 1) ^ 0x82f63b78 : (n >> 1);
      }
      t[i] = n;
    }
    return t;
  }();
  u32 result = 0xffffffff;
  for (size_t i = 0; i < size; i++) {
    result = table[(result ^ data[i]) & 0xff] ^ (result >> 8);
  }
  return ~result;
}
#else
#include <immintrin.h>
// Computes CRC32C
inline u32 crc32(const u8* data, size_t size) {
  u32 result = 0xffffffff;
  while (size >= 4) {
    u32 x;
    memcpy(&x, data, 4);
    data += 4;
    size -= 4;
    result = _mm_crc32_u32(result, x);
  }
  while (size) {
    result = _mm_crc32_u8(result, *data);
    data++;
    size--;
  }
  return ~result;
}
#endif