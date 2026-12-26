#define LIBCO_C
#include "libco.h"
#include "settings.h"

#include <assert.h>
#include <stdlib.h>

#ifdef __cplusplus
extern "C" {
#endif

static thread_local unsigned long co_active_buffer[64];
static thread_local cothread_t co_active_handle = 0;
static void (*co_swap)(cothread_t, cothread_t) = 0;

/* OpenGOAL: the original version is an array of machine code, and doesn't save d8-d15. */
__attribute__((naked, target("arm"))) static void co_swap_function(cothread_t to, cothread_t from) {
  __asm__ volatile(
    "stmia r1!, {r4-r11,sp,lr}\n"
    "vstmia r1, {d8-d15}\n"
    "add r2, r0, #40\n"
    "vldmia r2, {d8-d15}\n"
    "ldmia r0, {r4-r11,sp,pc}\n"
  );
}

/* OpenGOAL: the Vita's kernel stops the process if there's a system call while sp is outside of the
   range in the TLS slots 2 (top) and 3 (bottom). The handle has the range of each cothread. */
#ifdef __vita__
extern void* sceKernelGetTLSAddr(int key);

static void co_save_stack_range(unsigned long* handle) {
  handle[26] = *(unsigned long*)sceKernelGetTLSAddr(2);
  handle[27] = *(unsigned long*)sceKernelGetTLSAddr(3);
}

static void co_set_stack_range(const unsigned long* handle) {
  *(unsigned long*)sceKernelGetTLSAddr(2) = handle[26];
  *(unsigned long*)sceKernelGetTLSAddr(3) = handle[27];
}
#endif

static void co_init() {
}

cothread_t co_active() {
  if(!co_active_handle) co_active_handle = &co_active_buffer;
  return co_active_handle;
}

cothread_t co_derive(void* memory, unsigned int size, void (*entrypoint)(void)) {
  unsigned long* handle;
  if(!co_swap) {
    co_init();
    co_swap = co_swap_function;
  }
  if(!co_active_handle) co_active_handle = &co_active_buffer;

  if(handle = (unsigned long*)memory) {
    unsigned int offset = (size & ~15);
    unsigned long* p = (unsigned long*)((unsigned char*)handle + offset);
    handle[8] = (unsigned long)p;
    handle[9] = (unsigned long)entrypoint;
    for(int i = 10; i < 26; i++) handle[i] = 0;
    handle[26] = (unsigned long)p;
    handle[27] = (unsigned long)handle;
  }

  return handle;
}

cothread_t co_create(unsigned int size, void (*entrypoint)(void)) {
  void* memory = malloc(size);
  if(!memory) return (cothread_t)0;
  return co_derive(memory, size, entrypoint);
}

void co_delete(cothread_t handle) {
  free(handle);
}

void co_switch(cothread_t handle) {
  cothread_t co_previous_handle = co_active_handle;
#ifdef __vita__
  co_save_stack_range((unsigned long*)co_previous_handle);
  co_set_stack_range((unsigned long*)handle);
#endif
  co_swap(co_active_handle = handle, co_previous_handle);
}

int co_serializable() {
  return 1;
}

#ifdef __cplusplus
}
#endif
