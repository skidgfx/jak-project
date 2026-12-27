#pragma once
#include <cfloat>

#include "common/common_types.h"
#include "common/math/Vector.h"
#include "common/util/Assert.h"
#include "common/util/simd_util.h"

enum class Mask {
  NONE = 0,
  x = 1,
  y = 2,
  xy = 3,
  z = 4,
  xz = 5,
  yz = 6,
  xyz = 7,
  w = 8,
  xw = 9,
  yw = 10,
  xyw = 11,
  zw = 12,
  xzw = 13,
  yzw = 14,
  xyzw = 15
};

#if defined(__GNUC__) || defined(__clang__)
#define REALLY_INLINE __attribute__((always_inline))
#else
#define REALLY_INLINE __forceinline
#endif

// note: must be aligned.
static inline REALLY_INLINE void copy_vector(void* dest, const void* src) {
  __m128 val = _mm_load_ps((const float*)src);
  _mm_store_ps((float*)dest, val);
}

// Select vectors with a mask. This is only fast if the mask is a constant.
static inline REALLY_INLINE __m128 vu_select(Mask mask, __m128 if_set, __m128 if_not_set) {
  if (mask == Mask::xyzw) {
    return if_set;
  }
  const int m = (int)mask;
  const __m128 bits = _mm_castsi128_ps(
      _mm_set_epi32(m & 8 ? -1 : 0, m & 4 ? -1 : 0, m & 2 ? -1 : 0, m & 1 ? -1 : 0));
#ifdef __ARM_NEON
  return vbslq_f32(vreinterpretq_u32_f32(bits), if_set, if_not_set);
#else
  return _mm_or_ps(_mm_and_ps(bits, if_set), _mm_andnot_ps(bits, if_not_set));
#endif
}

inline float vu_max(float a, float b) {
  return std::max(b, a);
  //  s32 ai, bi;
  //  memcpy(&ai, &a, 4);
  //  memcpy(&bi, &b, 4);
  //  bool flip = ai < 0 && bi < 0;
  //  if (ai > bi) {
  //    return flip ? b : a;
  //  } else {
  //    return flip ? a : b;
  //  }
}

inline float vu_min(float a, float b) {
  s32 ai, bi;
  memcpy(&ai, &a, 4);
  memcpy(&bi, &b, 4);
  bool flip = ai < 0 && bi < 0;
  if (ai > bi) {
    return flip ? a : b;
  } else {
    return flip ? b : a;
  }
}

struct alignas(16) Vf {
  REALLY_INLINE __m128 load() const { return _mm_load_ps(data); }

  REALLY_INLINE void store(Mask mask, __m128 val) {
    _mm_store_ps(data, mask == Mask::xyzw ? val : vu_select(mask, val, load()));
  }

  REALLY_INLINE void move_xyzw(const Vf& src) { copy_vector(data, src.data); }

  float data[4];
  float& x() { return data[0]; }
  float& y() { return data[1]; }
  float& z() { return data[2]; }
  float& w() { return data[3]; }

  const float& x() const { return data[0]; }
  const float& y() const { return data[1]; }
  const float& z() const { return data[2]; }
  const float& w() const { return data[3]; }

  std::string print() const { return fmt::format("{} {} {} {}", x(), y(), z(), w()); }

  float length_xyz() const { return std::sqrt(x() * x() + y() * y() + z() * z()); }

  std::string print_hex() const {
    return fmt::format("0x{:x} 0x{:x} 0x{:x} 0x{:x}", x_as_u32(), y_as_u32(), z_as_u32(),
                       w_as_u32());
  }

  void set_zero() {
    data[0] = 0;
    data[1] = 0;
    data[2] = 0;
    data[3] = 0;
  }

  void set_u32s(u32 xx, u32 yy, u32 zz, u32 ww) {
    memcpy(&data[0], &xx, 4);
    memcpy(&data[1], &yy, 4);
    memcpy(&data[2], &zz, 4);
    memcpy(&data[3], &ww, 4);
  }

  u16 x_as_u16() const {
    u16 result;
    memcpy(&result, &data[0], 2);
    return result;
  }

  u16 y_as_u16() const {
    u16 result;
    memcpy(&result, &data[1], 2);
    return result;
  }

  u16 z_as_u16() const {
    u16 result;
    memcpy(&result, &data[2], 2);
    return result;
  }

  u16 w_as_u16() const {
    u16 result;
    memcpy(&result, &data[3], 2);
    return result;
  }

  u32 x_as_u32() const {
    u32 result;
    memcpy(&result, &data[0], 4);
    return result;
  }

  u32 y_as_u32() const {
    u32 result;
    memcpy(&result, &data[1], 4);
    return result;
  }

  u32 z_as_u32() const {
    u32 result;
    memcpy(&result, &data[2], 4);
    return result;
  }

  u32 w_as_u32() const {
    u32 result;
    memcpy(&result, &data[3], 4);
    return result;
  }

  Vf() = default;
  Vf(const math::Vector4f& vec) { memcpy(data, vec.data(), 16); }
  Vf(float a, float b, float c, float d) {
    data[0] = a;
    data[1] = b;
    data[2] = c;
    data[3] = d;
  }

  std::string str_float() const { return fmt::format("{} {} {} {}", x(), y(), z(), w()); }

  float& operator[](int i) { return data[i]; }
  float operator[](int i) const { return data[i]; }

  REALLY_INLINE void mr32(Mask mask, const Vf& other) {
    const __m128 val = other.load();
    store(mask, _mm_shuffle_ps(val, val, _MM_SHUFFLE(0, 3, 2, 1)));
  }

  REALLY_INLINE void mr32_z(const Vf& other) { data[2] = other.data[3]; }

  REALLY_INLINE void mfir(Mask mask, s16 in) { store(mask, _mm_castsi128_ps(_mm_set1_epi32(in))); }

  REALLY_INLINE void maxi(Mask mask, const Vf& other, float I) {
    store(mask, _mm_max_ps(other.load(), _mm_set1_ps(I)));
  }

  REALLY_INLINE void max(Mask mask, const Vf& other, float I) {
    store(mask, _mm_max_ps(other.load(), _mm_set1_ps(I)));
  }

  REALLY_INLINE void max(Mask mask, const Vf& other, const Vf& b) {
    store(mask, _mm_max_ps(other.load(), b.load()));
  }

  REALLY_INLINE void max_xyzw(const Vf& a, const Vf& b) {
    _mm_store_ps(data, _mm_max_ps(_mm_load_ps(a.data), _mm_load_ps(b.data)));
  }

  REALLY_INLINE void max_xyzw(const Vf& a, float b) {
    _mm_store_ps(data, _mm_max_ps(_mm_load_ps(a.data), _mm_set1_ps(b)));
  }

  REALLY_INLINE void mini_xyzw(const Vf& a, const Vf& b) {
    _mm_store_ps(data, _mm_min_ps(_mm_load_ps(a.data), _mm_load_ps(b.data)));
  }

  REALLY_INLINE void mini_xyzw(const Vf& a, float b) {
    _mm_store_ps(data, _mm_min_ps(_mm_load_ps(a.data), _mm_set1_ps(b)));
  }

  REALLY_INLINE void minii(Mask mask, const Vf& other, float I) {
    store(mask, _mm_min_ps(other.load(), _mm_set1_ps(I)));
  }

  REALLY_INLINE void mini(Mask mask, const Vf& other, float I) {
    store(mask, _mm_min_ps(other.load(), _mm_set1_ps(I)));
  }

  REALLY_INLINE void mini(Mask mask, const Vf& a, const Vf& b) {
    store(mask, _mm_min_ps(a.load(), b.load()));
  }

  void fill(float f) {
    for (auto& x : data) {
      x = f;
    }
  }

  REALLY_INLINE void move(Mask mask, const Vf& other) { store(mask, other.load()); }

  REALLY_INLINE void mfp(Mask mask, float other) { store(mask, _mm_set1_ps(other)); }

  REALLY_INLINE void add(Mask mask, const Vf& a, const Vf& b) {
    store(mask, _mm_add_ps(a.load(), b.load()));
  }

  REALLY_INLINE void add_xyzw(const Vf& a, const Vf& b) {
    _mm_store_ps(data, _mm_add_ps(_mm_load_ps(a.data), _mm_load_ps(b.data)));
  }

  REALLY_INLINE void add(Mask mask, const Vf& a, float b) {
    store(mask, _mm_add_ps(a.load(), _mm_set1_ps(b)));
  }

  u32 add_and_set_sf_s(Mask mask, const Vf& a, float b) {
    u32 flag = 0;
    for (int i = 0; i < 4; i++) {
      if ((u64)mask & (1 << i)) {
        data[i] = a[i] + b;
        if (data[i] < 0) {
          flag = 0x2;
        }
      }
    }
    return flag;
  }

  u32 sub_and_set_sf_s(Mask mask, const Vf& a, float b) {
    u32 flag = 0;
    for (int i = 0; i < 4; i++) {
      if ((u64)mask & (1 << i)) {
        data[i] = a[i] - b;
        if (data[i] < 0) {
          flag = 0x2;
        }
      }
    }
    return flag;
  }

  REALLY_INLINE void sub(Mask mask, const Vf& a, float b) {
    store(mask, _mm_sub_ps(a.load(), _mm_set1_ps(b)));
  }

  REALLY_INLINE void sub(Mask mask, const Vf& a, const Vf& b) {
    store(mask, _mm_sub_ps(a.load(), b.load()));
  }

  REALLY_INLINE void mul_xyzw(const Vf& a, const Vf& b) {
    _mm_store_ps(data, _mm_mul_ps(_mm_load_ps(a.data), _mm_load_ps(b.data)));
  }

  REALLY_INLINE void mul_xyzw(const Vf& a, float b) {
    _mm_store_ps(data, _mm_mul_ps(_mm_load_ps(a.data), _mm_set1_ps(b)));
  }

  REALLY_INLINE void mul(Mask mask, const Vf& a, const Vf& b) {
    store(mask, _mm_mul_ps(a.load(), b.load()));
  }

  void saturate_infs() {
    for (auto& val : data) {
      if (std::isinf(val)) {
        if (val > 0) {
          val = FLT_MAX;
        } else {
          val = -FLT_MAX;
        }
      }
    }
  }

  REALLY_INLINE void mul(Mask mask, const Vf& a, float b) {
    store(mask, _mm_mul_ps(a.load(), _mm_set1_ps(b)));
  }

  REALLY_INLINE void itof0(Mask mask, const Vf& a) {
    store(mask, _mm_cvtepi32_ps(_mm_castps_si128(a.load())));
  }

  REALLY_INLINE void itof12(Mask mask, const Vf& a) {
    store(mask, _mm_mul_ps(_mm_cvtepi32_ps(_mm_castps_si128(a.load())), _mm_set1_ps(1.f / 4096.f)));
  }

  REALLY_INLINE void itof15(Mask mask, const Vf& a) {
    store(mask,
          _mm_mul_ps(_mm_cvtepi32_ps(_mm_castps_si128(a.load())), _mm_set1_ps(1.f / 32768.f)));
  }

  REALLY_INLINE void ftoi4(Mask mask, const Vf& a) {
    store(mask, _mm_castsi128_ps(_mm_cvttps_epi32(_mm_mul_ps(a.load(), _mm_set1_ps(16.f)))));
  }

  void ftoi4_check(Mask /*mask*/, const Vf& a) {
    for (int i = 0; i < 3; i++) {
      data[i] = a.data[i];
    }

    for (int i = 3; i < 4; i++) {
      s32 val = a.data[i] * 16.f;
      memcpy(&data[i], &val, 4);
    }
  }

  REALLY_INLINE void ftoi12(Mask mask, const Vf& a) {
    store(mask, _mm_castsi128_ps(_mm_cvttps_epi32(_mm_mul_ps(a.load(), _mm_set1_ps(4096.f)))));
  }

  void ftoi12_check(Mask mask, const Vf& a) {
    for (int i = 0; i < 4; i++) {
      if ((u64)mask & (1 << i)) {
        if (std::isnan(a.data[i])) {
          ASSERT(false);
        }
        s32 val = a.data[i] * 4096.f;
        memcpy(&data[i], &val, 4);
      }
    }
  }

  REALLY_INLINE void ftoi0(Mask mask, const Vf& a) {
    store(mask, _mm_castsi128_ps(_mm_cvttps_epi32(a.load())));
  }
};

struct alignas(16) Accumulator {
  float data[4];

  REALLY_INLINE __m128 load() const { return _mm_load_ps(data); }

  REALLY_INLINE void store(Mask mask, __m128 val) {
    _mm_store_ps(data, mask == Mask::xyzw ? val : vu_select(mask, val, load()));
  }

  std::string print() const {
    return fmt::format("{} {} {} {}", data[0], data[1], data[2], data[3]);
  }

  REALLY_INLINE void adda(Mask mask, const Vf& a, float b) {
    store(mask, _mm_add_ps(a.load(), _mm_set1_ps(b)));
  }

  REALLY_INLINE void madda(Mask mask, const Vf& a, const Vf& b) {
    store(mask, _mm_add_ps(load(), _mm_mul_ps(a.load(), b.load())));
  }

  REALLY_INLINE void madda(Mask mask, const Vf& a, float b) {
    store(mask, _mm_add_ps(load(), _mm_mul_ps(a.load(), _mm_set1_ps(b))));
  }

  REALLY_INLINE void madda_xyzw(const Vf& _a, float _b) {
    auto b = _mm_set1_ps(_b);
    auto a = _mm_load_ps(_a.data);
    auto acc = _mm_load_ps(data);
    _mm_store_ps(data, _mm_add_ps(_mm_mul_ps(a, b), acc));
  }

  REALLY_INLINE void madda_xyzw(const Vf& _a, const Vf& _b) {
    auto b = _mm_load_ps(_b.data);
    auto a = _mm_load_ps(_a.data);
    auto acc = _mm_load_ps(data);
    _mm_store_ps(data, _mm_add_ps(_mm_mul_ps(a, b), acc));
  }

  REALLY_INLINE void madd(Mask mask, Vf& dest, const Vf& a, const Vf& b) {
    dest.store(mask, _mm_add_ps(load(), _mm_mul_ps(a.load(), b.load())));
  }

  REALLY_INLINE void madd_xyzw(Vf& dest, const Vf& _a, float _b) {
    auto b = _mm_set1_ps(_b);
    auto a = _mm_load_ps(_a.data);
    auto acc = _mm_load_ps(data);
    _mm_store_ps(dest.data, _mm_add_ps(_mm_mul_ps(a, b), acc));
  }

  REALLY_INLINE void madd_xyz(Vf& dest, const Vf& _a, float _b) {
    auto b = _mm_set1_ps(_b);
    auto a = _mm_load_ps(_a.data);
    auto acc = _mm_load_ps(data);
    auto prod = _mm_add_ps(_mm_mul_ps(a, b), acc);
    prod = _mm_blend_ps(prod, _mm_load_ps(dest.data), 0b1000);
    _mm_store_ps(dest.data, prod);
  }

  REALLY_INLINE void madd(Mask mask, Vf& dest, const Vf& a, float b) {
    dest.store(mask, _mm_add_ps(load(), _mm_mul_ps(a.load(), _mm_set1_ps(b))));
  }

  REALLY_INLINE void msub(Mask mask, Vf& dest, const Vf& a, float b) {
    dest.store(mask, _mm_sub_ps(load(), _mm_mul_ps(a.load(), _mm_set1_ps(b))));
  }

  REALLY_INLINE void msuba(Mask mask, const Vf& a, float b) {
    store(mask, _mm_sub_ps(load(), _mm_mul_ps(a.load(), _mm_set1_ps(b))));
  }

  u16 madd_flag(Mask mask, Vf& dest, const Vf& a, float b) {
    u16 result = 0;
    for (int i = 0; i < 4; i++) {
      if ((u64)mask & (1 << i)) {
        dest[i] = data[i] + a[i] * b;
        if (dest[i] < 0) {
          result |= (1 << (3 - i)) << 4;
        }
        if (dest[i] == 0) {
          result |= (1 << (3 - i));
        }
      }
    }
    return result;
  }

  REALLY_INLINE void mula(Mask mask, const Vf& a, const Vf& b) {
    store(mask, _mm_mul_ps(a.load(), b.load()));
  }

  REALLY_INLINE void mula(Mask mask, const Vf& a, float b) {
    store(mask, _mm_mul_ps(a.load(), _mm_set1_ps(b)));
  }

  REALLY_INLINE void mula_xyzw(const Vf& _a, float _b) {
    auto b = _mm_set1_ps(_b);
    auto a = _mm_load_ps(_a.data);
    _mm_store_ps(data, _mm_mul_ps(a, b));
  }

  REALLY_INLINE void mula_xyzw(const Vf& _a, const Vf& _b) {
    auto b = _mm_load_ps(_b.data);
    auto a = _mm_load_ps(_a.data);
    _mm_store_ps(data, _mm_mul_ps(a, b));
  }

  void opmula(const Vf& a, const Vf& b) {
    data[0] = a.data[1] * b.data[2];
    data[1] = a.data[2] * b.data[0];
    data[2] = a.data[0] * b.data[1];
  }

  void opmsub(Vf& dst, Vf a, Vf b) {
    dst.data[0] = data[0] - a.data[1] * b.data[2];
    dst.data[1] = data[1] - a.data[2] * b.data[0];
    dst.data[2] = data[2] - a.data[0] * b.data[1];
  }
};
