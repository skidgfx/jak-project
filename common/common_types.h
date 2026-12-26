#pragma once

/*!
 * @file common_types.h
 * Common Integer Types.
 */

#include <cstdint>

using u8 = uint8_t;
using u16 = uint16_t;
using u32 = uint32_t;
using u64 = uint64_t;
using s8 = int8_t;
using s16 = int16_t;
using s32 = int32_t;
using s64 = int64_t;

struct u128 {
  union {
    u64 du64[2];
    s64 ds64[2];
    u32 du32[4];
    s32 ds32[4];
    u16 du16[8];
    s16 ds16[8];
    u8 du8[16];
    s8 ds8[16];
    float f[4];
  };
};
static_assert(sizeof(u128) == 16, "u128");

#if defined __linux || defined __linux__ || defined __APPLE__ || defined __FreeBSD__
#define OS_POSIX
#endif

// PlayStation homebrew targets. Both consoles run a FreeBSD-derived OS on x86-64.
// PS4: OpenOrbis / ps4-kit toolchains define __ORBIS__ and __PS4__.
// PS5: the PS5 payload SDK defines __PROSPERO__.
#if defined __ORBIS__ || defined __PS4__
#define OG_PLATFORM_PS4
#endif
#if defined __PROSPERO__
#define OG_PLATFORM_PS5
#endif
#if defined OG_PLATFORM_PS4 || defined OG_PLATFORM_PS5
#define OG_PLATFORM_PLAYSTATION
// Homebrew can write under /data on both consoles. The game data (out/<game>, iso_data, ...)
// and the user's settings and saves all live under this folder.
#define OG_CONSOLE_DATA_ROOT "/data/opengoal"
#endif

// PlayStation Vita homebrew (VitaSDK)
#if defined __vita__
#define OG_PLATFORM_VITA
#define OS_POSIX
#define OG_CONSOLE_DATA_ROOT "ux0:data/opengoal"
#endif

// Hosts that use the System V x86-64 calling convention with plain (non-underscored) symbol
// names, so they share the *_systemv GOAL trampolines: Linux and FreeBSD (including the consoles).
#if defined __x86_64__ && (defined __linux__ || defined __FreeBSD__)
#define OG_SYSV_X86_64
#endif
