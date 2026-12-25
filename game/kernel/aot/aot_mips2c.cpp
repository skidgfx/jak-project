/*!
 * @file aot_mips2c.cpp
 * Calls from ahead of time compiled GOAL code to mips2c functions.
 * This file must be built with -ffixed-r11, to get the process pointer.
 */

#include <array>
#include <utility>

#include "common/util/Assert.h"

#include "game/kernel/aot/aot.h"
#include "game/mips2c/mips2c_private.h"

namespace aot {
namespace {
// There are no trampolines generated at runtime, so each function gets one of these slots.
constexpr int MAX_STUBS = 512;
struct Stub {
  u64 (*exec)(void*);
  u32 stack_size;
};
Stub g_stubs[MAX_STUBS];
int g_stub_count = 0;

__attribute__((noinline)) u64 call_mips2c(const Stub& stub, const u64* args, u32 pp) {
  using namespace Mips2C;
  // the MIPS code uses the stack below the context
  const u32 stack_size = (stub.stack_size + 15) & ~15;
  u8* mem = (u8*)__builtin_alloca_with_align(stack_size + sizeof(ExecutionContext), 128);
  auto* ctxt = (ExecutionContext*)(mem + stack_size);
  for (int i = 0; i < 8; i++) {
    ctxt->gprs[a0 + i].du64[0] = args[i];
  }
  ctxt->gprs[s6].du64[0] = pp;
  ctxt->gprs[Mips2C::s7].du64[0] = goal_s7;
  ctxt->gprs[sp].du64[0] = (u8*)ctxt - g_ee_main_mem;
  stub.exec(ctxt);
  return ctxt->gprs[v0].du64[0];
}

template <int I>
u64 stub(u64 a0, u64 a1, u64 a2, u64 a3, u64 t0, u64 t1, u64 t2, u64 t3) {
  const u64 args[8] = {a0, a1, a2, a3, t0, t1, t2, t3};
  return call_mips2c(g_stubs[I], args, process_pointer());
}

template <int... I>
constexpr auto make_table(std::integer_sequence<int, I...>) {
  return std::array{&stub<I>...};
}
constexpr auto STUB_FUNCTIONS = make_table(std::make_integer_sequence<int, MAX_STUBS>());
}  // namespace

void* make_mips2c_function(u64 (*exec)(void*), u32 stack_size) {
  ASSERT(g_stub_count < MAX_STUBS);
  g_stubs[g_stub_count] = {exec, stack_size};
  return (void*)STUB_FUNCTIONS[g_stub_count++];
}

}  // namespace aot
