/*!
 * @file goal_aot_arm.c
 * Context switching for GOAL threads, and calls between GOAL and C, for GOAL code which was
 * compiled through C. These replace the asm-funcs in gkernel.gc.
 *
 * A suspended context (kernel, thread, or catch frame) is just a stack pointer: the saved registers
 * are pushed on the stack before switching (see SAVE).
 */

#include "goal_aot.h"

uint32_t goal_s7;

// native stack pointer of the kernel context, while a thread is running
u32 goal_kernel_sp;
// GOAL addresses of 'running and 'suspended, set when linking gkernel.
u32 goal_sym_running;
u32 goal_sym_suspended;

// offsets from a GOAL basic, so 4 less than the offsets in the deftype.
enum {
  THREAD_PROCESS = 4,
  THREAD_PC = 20,
  THREAD_SP = 24,
  THREAD_STACK_TOP = 28,
  THREAD_STACK_SIZE = 32,
  THREAD_RREG = 36,
  THREAD_STACK = 124,
  PROCESS_STATUS = 32,
  PROCESS_TOP_THREAD = 44,
  PROCESS_STACK_FRAME_TOP = 88,
  CATCH_FRAME_TYPE = -4,
  CATCH_FRAME_NAME = 0,
  CATCH_FRAME_NEXT = 4,
  CATCH_FRAME_SP = 8,
  TYPE_METHODS = 16,
  DEACTIVATE_METHOD = 10,
};

#define L32(b, o) (*GOAL_PTR(u32, b, o))

void goal_break(void) {
  __builtin_trap();
}

// 96 bytes, keeps the stack aligned
#define SAVE           \
  "push {r4-r9, lr}\n" \
  "sub sp, sp, #4\n"   \
  "vpush {d8-d15}\n"
#define RESTORE_AND_RETURN \
  "vpop {d8-d15}\n"        \
  "add sp, sp, #4\n"       \
  "pop {r4-r9, pc}\n"

#define ASM_FUNC(name) \
  ".global " name      \
  "\n"                 \
  ".type " name ", %function\n" name ":\n"

__asm__(
    ".text\n"
    ".syntax unified\n"
    ".arm\n"
    ".fpu neon\n"
    ".align 3\n"

    // (thread func): call func on the stack of a temporary thread, from the kernel
    ASM_FUNC("goal_asm_reset_and_call")
    SAVE
    "mov r4, r2\n"
    "mov r1, sp\n"
    "bl goal_c_reset_and_call\n"
    "mov sp, r0\n"
    "ldr r4, [r10, r4]\n"
    "blx r4\n"
    // fall through

    // go back to the kernel. r0 and r1 are the return value.
    ASM_FUNC("goal_asm_return_from_thread")
    "mov r4, r0\n"
    "mov r5, r1\n"
    "bl goal_c_kernel_sp\n"
    "mov sp, r0\n"
    "mov r0, r4\n"
    "mov r1, r5\n"
    RESTORE_AND_RETURN

    // deactivate the process, then go back to the kernel
    ASM_FUNC("goal_asm_return_from_thread_dead")
    "bl goal_c_deactivate\n"
    "b goal_asm_return_from_thread\n"

    // called by a thread with pp set to the thread.
    ASM_FUNC("goal_asm__28method_20thread_suspend_20cpu_thread_29")
    SAVE
    "mov r0, sp\n"
    "bl goal_c_thread_suspend\n"
    "mov sp, r0\n"
    RESTORE_AND_RETURN

    // (thread): called by the kernel to start or resume a thread
    ASM_FUNC("goal_asm__28method_20thread_resume_20cpu_thread_29")
    SAVE
    "mov r1, sp\n"
    "bl goal_c_thread_resume\n"
    "mov sp, r0\n"
    "movs r0, r1\n"
    "bne goal_c_start_thread\n"
    RESTORE_AND_RETURN

    // (allocation type name func param-block)
    ASM_FUNC("goal_asm__28method_20new_20catch_frame_29")
    "mov r1, r2\n"
    "mov r2, sp\n"
    SAVE
    "mov r3, sp\n"
    "bl goal_c_catch\n"
    RESTORE_AND_RETURN

    // (frame value)
    ASM_FUNC("goal_asm_throw_dispatch")
    "mov r4, r2\n"
    "mov r5, r3\n"
    "bl goal_c_throw\n"
    "mov sp, r0\n"
    "mov r0, r4\n"
    "mov r1, r5\n"
    RESTORE_AND_RETURN

    // (arg0 arg1 arg2 arg3 func stack-top): run the code of a state.
    ASM_FUNC("goal_asm_run_state_code")
    "ldrd r4, r5, [sp]\n"
    "ldrd r6, r7, [sp, #8]\n"
    "ldr r8, [sp, #16]\n"
    "ldr r9, [sp, #24]\n"
    "add sp, r9, r10\n"
    "push {r4-r7}\n"
    "ldr r8, [r10, r8]\n"
    "blx r8\n"
    "b goal_asm_return_from_thread_dead\n"

    // u64 goal_call(u64 a, u64 b, u64 c, void* func, u32 pp, u32 base)
    ASM_FUNC("goal_call")
    "push {r4-r11, lr}\n"
    "sub sp, sp, #4\n"
    "ldrd r4, r5, [sp, #40]\n"
    "ldr r12, [sp, #48]\n"
    "ldr r11, [sp, #52]\n"
    "ldr r10, [sp, #56]\n"
    "push {r4, r5}\n"
    "blx r12\n"
    "add sp, sp, #12\n"
    "pop {r4-r11, pc}\n"

    // u64 goal_call_on_stack(u32 sp, void* func, u32 pp, u32 base)
    ASM_FUNC("goal_call_on_stack")
    "push {r4-r11, lr}\n"
    "sub sp, sp, #4\n"
    "mov r4, sp\n"
    "bic r5, r0, #15\n"
    "mov r6, r1\n"
    "mov r11, r2\n"
    "mov r10, r3\n"
    "mov r0, r5\n"
    "bl goal_c_switch_stack\n"
    "mov sp, r5\n"
    "blx r6\n"
    "mov r5, r0\n"
    "mov r6, r1\n"
    "mov r0, r4\n"
    "bl goal_c_switch_stack\n"
    "mov sp, r4\n"
    "mov r0, r5\n"
    "mov r1, r6\n"
    "add sp, sp, #4\n"
    "pop {r4-r11, pc}\n"

    // u64 goal_call8(void* func, const u64* args, u32 pp, u32 base)
    ASM_FUNC("goal_call8")
    "push {r4-r11, lr}\n"
    "sub sp, sp, #52\n"
    "mov r11, r2\n"
    "mov r10, r3\n"
    "mov r12, r0\n"
    "add r8, r1, #16\n"
    "mov r9, sp\n"
    "ldm r8!, {r2-r7}\n"
    "stm r9!, {r2-r7}\n"
    "ldm r8!, {r2-r7}\n"
    "stm r9!, {r2-r7}\n"
    "ldm r1, {r0-r3}\n"
    "blx r12\n"
    "add sp, sp, #52\n"
    "pop {r4-r11, pc}\n"
    ".ltorg\n");

// too much stack has been used and we can't suspend!
extern void goal_suspend_overflow(u32 used, u32 size) __attribute__((noreturn));
extern void goal_asm_return_from_thread(void) __attribute__((noreturn));
extern void goal_asm_return_from_thread_dead(void) __attribute__((noreturn));

// asm-funcs which are only used through the ones above.
void goal_asm_set_to_run_bootstrap(void) {
  goal_break();
}

static void set_running(u32 process, u32 thread) {
  L32(process, PROCESS_STATUS) = goal_sym_running;
  L32(process, PROCESS_TOP_THREAD) = thread;
}

#ifdef __vita__
extern void* sceKernelGetTLSAddr(int key);
#endif

/*!
 * Has to be called with the new stack pointer before switching stacks. Returns the stack pointer.
 *
 * The Vita's kernel stops the process if there's a system call while the stack pointer is outside
 * of the range in the TLS slots 2 (top) and 3 (bottom). The stacks of GOAL threads are in the EE
 * memory, but C can also call GOAL code on the stack of the native thread.
 */
__attribute__((used)) u32 goal_c_switch_stack(u32 sp) {
#ifdef __vita__
  enum { TLS_STACK_TOP = 2, TLS_STACK_BOTTOM = 3, EE_SIZE = 128 * 1024 * 1024 };
  static u32 native_top, native_bottom;
  u32* top = sceKernelGetTLSAddr(TLS_STACK_TOP);
  u32* bottom = sceKernelGetTLSAddr(TLS_STACK_BOTTOM);
  if (*bottom != GOAL_BASE) {
    native_top = *top;
    native_bottom = *bottom;
  }
  const int is_ee = sp - GOAL_BASE <= EE_SIZE;
  *top = is_ee ? GOAL_BASE + EE_SIZE : native_top;
  *bottom = is_ee ? GOAL_BASE : native_bottom;
#endif
  return sp;
}

__attribute__((used)) u32 goal_c_kernel_sp(void) {
  return goal_c_switch_stack(goal_kernel_sp);
}

__attribute__((used)) u32 goal_c_reset_and_call(u32 thread, u32 kernel_sp) {
  goal_kernel_sp = kernel_sp;
  PP = L32(thread, THREAD_PROCESS);
  set_running(PP, thread);
  return goal_c_switch_stack(L32(thread, THREAD_STACK_TOP) + GOAL_BASE);
}

__attribute__((used)) u64 goal_c_deactivate(void) {
  const u32 type = L32(PP, -4);
  return ((u64(*)(u64))GOAL_FUNC(L32(type, TYPE_METHODS + 4 * DEACTIVATE_METHOD)))(PP);
}

/*!
 * Copy the used part of the stack between the execution stack and the backup in the thread.
 */
static void copy_stack(u32 thread, int save) {
  const u32 top = L32(thread, THREAD_STACK_TOP);
  const u32 used = top - L32(thread, THREAD_SP);
  u32* stack = GOAL_PTR(u32, top, -used);
  u32* backup = GOAL_PTR(u32, thread + THREAD_STACK + L32(thread, THREAD_STACK_SIZE), -used);
  __builtin_memcpy(save ? backup : stack, save ? stack : backup, used);
}

/*!
 * Called on the stack of the thread, returns the kernel's stack pointer.
 */
__attribute__((used)) u32 goal_c_thread_suspend(u32 sp) {
  const u32 thread = PP;
  L32(thread, THREAD_PC) = 0;  // the return address is on the stack
  L32(thread, THREAD_SP) = sp - GOAL_BASE;
  if (L32(thread, THREAD_STACK_TOP) - L32(thread, THREAD_SP) > L32(thread, THREAD_STACK_SIZE)) {
    goal_suspend_overflow(L32(thread, THREAD_STACK_TOP) - L32(thread, THREAD_SP),
                          L32(thread, THREAD_STACK_SIZE));
  }
  L32(L32(thread, THREAD_PROCESS), PROCESS_STATUS) = goal_sym_suspended;
  copy_stack(thread, 1);
  PP = 0;
  return goal_c_kernel_sp();
}

/*!
 * Called on the kernel's stack. Returns the thread's stack pointer in r0. If the thread should run
 * a new function, returns the thread in r1, otherwise 0.
 */
__attribute__((used)) u64 goal_c_thread_resume(u32 thread, u32 kernel_sp) {
  goal_kernel_sp = kernel_sp;
  copy_stack(thread, 0);
  PP = L32(thread, THREAD_PROCESS);
  set_running(PP, thread);
  const u32 sp = goal_c_switch_stack(L32(thread, THREAD_SP) + GOAL_BASE);
  return sp | ((u64)(L32(thread, THREAD_PC) ? thread : 0) << 32);
}

/*!
 * Call the function given to set-to-run.
 */
__attribute__((used, noreturn)) void goal_c_start_thread(u32 thread) {
  const u64_una* r = GOAL_PTR(u64_una, thread, THREAD_RREG);
  ((u64(*)(u64, u64, u64, u64, u64, u64))GOAL_FUNC(r[0]))(r[1], r[2], r[3], r[4], r[5], r[6]);
  goal_asm_return_from_thread_dead();
}

/*!
 * args are the name, function and parameters. Returns normally, unless there's a throw.
 */
__attribute__((used)) u64 goal_c_catch(u32 allocation, u32 type, const u64* args, u32 sp) {
  const u32 frame = allocation + 4;
  L32(frame, CATCH_FRAME_TYPE) = type;
  L32(frame, CATCH_FRAME_NAME) = (u32)args[0];
  L32(frame, CATCH_FRAME_SP) = sp - GOAL_BASE;
  L32(frame, CATCH_FRAME_NEXT) = L32(PP, PROCESS_STACK_FRAME_TOP);
  L32(PP, PROCESS_STACK_FRAME_TOP) = frame;
  const u64_una* p = GOAL_PTR(u64_una, args[2], 0);
  const u64 ret = ((u64(*)(u64, u64, u64, u64, u64, u64))GOAL_FUNC(args[1]))(p[0], p[1], p[2], p[3],
                                                                             p[4], p[5]);
  L32(PP, PROCESS_STACK_FRAME_TOP) = L32(L32(PP, PROCESS_STACK_FRAME_TOP), CATCH_FRAME_NEXT);
  return ret;
}

__attribute__((used)) u32 goal_c_throw(u32 frame) {
  L32(PP, PROCESS_STACK_FRAME_TOP) = L32(frame, CATCH_FRAME_NEXT);
  return goal_c_switch_stack(L32(frame, CATCH_FRAME_SP) + GOAL_BASE);
}
