#pragma once

/*!
 * @file aot.h
 * Calls between C++ and GOAL code which was compiled ahead of time through C. See goal_aot.h.
 *
 * GOAL_C_FUNC(f) gives the address to pass to make_function_from_c for a C++ function f. When GOAL
 * code is generated at runtime, this is just the function. For ahead of time code there is no
 * generated trampoline, so it's an adapter which converts the 64-bit GOAL arguments.
 */

#include "common/common_types.h"

#ifdef __arm__
#define OG_GOAL_AOT

#include <cstring>
#include <type_traits>

#include "game/kernel/aot/goal_aot.h"
#include "game/kernel/common/Ptr.h"

struct ObjectFileHeader;

extern "C" {
u64 goal_call(u64 a, u64 b, u64 c, void* func, u32 pp, void* base);
u64 goal_call_on_stack(u32 sp, void* func, u32 pp, void* base);
u64 goal_call8(void* func, const u64* args, u32 pp, void* base);
void goal_asm_run_state_code();
extern u32 goal_sym_running;
extern u32 goal_sym_suspended;
}

namespace aot {

/*!
 * Get the native address of a GOAL function
 */
inline void* native_function(u32 goal_function) {
  return ((GoalFunctionDescriptor*)(g_ee_main_mem + goal_function))->func;
}

inline void write_descriptor(u8* dst, void* func) {
  GoalFunctionDescriptor desc = {func, 0};
  memcpy(dst, &desc, sizeof(desc));
}

/*!
 * Connect the functions of a linked v3 object to their native code.
 * intern should return the GOAL address of the symbol with the given name.
 */
void link_object(const char* name, const ObjectFileHeader* ofh, u32 (*intern)(const char*));

/*!
 * Get a native function which can be called by GOAL, and runs the given mips2c function.
 */
void* make_mips2c_function(u64 (*exec)(void*), u32 stack_size);

inline u32 process_pointer() {
  u32 result;
  // needs -ffixed-r11
  asm volatile("mov %0, r11" : "=r"(result));
  return result;
}

template <typename T>
T from_goal(u64 value) {
  if constexpr (std::is_pointer_v<T>) {
    return (T)(uintptr_t)value;
  } else if constexpr (std::is_same_v<T, float>) {
    u32 bits = value;
    float result;
    memcpy(&result, &bits, 4);
    return result;
  } else {
    return (T)value;
  }
}

template <typename T>
u64 to_goal(T value) {
  if constexpr (std::is_pointer_v<T>) {
    return (uintptr_t)value;
  } else if constexpr (std::is_same_v<T, float>) {
    u32 bits;
    memcpy(&bits, &value, 4);
    return bits;
  } else if constexpr (sizeof(T) == 8) {
    return (u64)value;
  } else {
    // like x86, where writing a 32-bit register clears the upper half.
    return (u32)value;
  }
}

template <typename T>
using GoalArg = u64;

template <auto F, typename Signature = decltype(F)>
struct Adapter;

template <auto F, typename R, typename... Args>
struct Adapter<F, R (*)(Args...)> {
  static u64 call(GoalArg<Args>... args) {
    if constexpr (std::is_void_v<R>) {
      F(from_goal<Args>(args)...);
      return 0;
    } else {
      return to_goal(F(from_goal<Args>(args)...));
    }
  }

  // all 8 arguments are passed in an array
  static u64 call_stack(u64 a0, u64 a1, u64 a2, u64 a3, u64 a4, u64 a5, u64 a6, u64 a7) {
    u64 args[8] = {a0, a1, a2, a3, a4, a5, a6, a7};
    if constexpr (std::is_void_v<R>) {
      F(args);
      return 0;
    } else {
      return to_goal(F(args));
    }
  }
};

// The process pointer is passed as the fourth argument. Only for files built with -ffixed-r11.
template <auto F>
u64 call_with_pp(u64 a0, u64 a1, u64 a2) {
  return F(a0, a1, a2, process_pointer());
}

}  // namespace aot

#define GOAL_C_FUNC(f) ((void*)aot::Adapter<&f>::call)
#define GOAL_C_FUNC_STACK(f) ((void*)aot::Adapter<&f>::call_stack)
#define GOAL_C_FUNC_PP(f) ((void*)aot::call_with_pp<&f>)

#else

#define GOAL_C_FUNC(f) ((void*)f)
#define GOAL_C_FUNC_STACK(f) ((void*)f)
#define GOAL_C_FUNC_PP(f) ((void*)f)

#endif
