/*
 * Hardware check for the PS4/PS5 port: can this process run code it writes at runtime?
 *
 * OpenGOAL loads compiled GOAL code into a 128 MB "EE main memory" block and runs it from there,
 * so the runtime needs memory that is both writable and executable. This program tries the two
 * ways the runtime could get it and reports which work:
 *   1. one read-write-execute mapping (what the PC build does today)
 *   2. two views of the same pages, one read-write and one read-execute (what the Apple Silicon
 *      build does; the x86 path would need the same change if 1 fails)
 *
 * The result is printed and also written to /data/opengoal/exec_mem_test.txt.
 * Builds with the PS5 payload SDK (Makefile here) and with plain clang on Linux/FreeBSD.
 */
#include <errno.h>
#include <setjmp.h>
#include <signal.h>
#include <fcntl.h>
#include <stdarg.h>
#include <stdint.h>
#include <stdio.h>
#include <string.h>
#include <sys/mman.h>
#include <sys/stat.h>
#include <unistd.h>

#define EE_MAIN_MEM_SIZE (128u * 1024u * 1024u)
#define EE_MAIN_MEM_MAP ((void*)0x2123000000ull)

static FILE* g_log;

static void say(const char* fmt, ...) {
  va_list ap;
  va_start(ap, fmt);
  vprintf(fmt, ap);
  va_end(ap);
  if (g_log) {
    va_start(ap, fmt);
    vfprintf(g_log, fmt, ap);
    va_end(ap);
    fflush(g_log);
  }
  fflush(stdout);
}

/* mov eax, 42 ; ret */
static const uint8_t k_code[] = {0xb8, 0x2a, 0x00, 0x00, 0x00, 0xc3};
typedef int (*fn_t)(void);

/*
 * Run generated code without crashing the process when the memory turns out not to be executable.
 * The fault handler makes the faulting call return -1 instead, as if it ran "mov eax, -1; ret".
 * The register layout is the PS4's (mcontext at 0x40; rax, rip and rsp at slots 7, 20, 23, as
 * xemu-ps4's probe uses); elsewhere sigsetjmp/siglongjmp does the same job.
 */
static volatile uintptr_t g_probe_code;
static volatile int g_probe_faulted;
static struct sigaction g_old_segv, g_old_bus;
#ifndef __PS4__
static sigjmp_buf g_probe_jmp;
#endif

static void probe_handler(int sig, siginfo_t* si, void* context) {
  (void)sig;
  (void)si;
#ifdef __PS4__
  uint64_t* regs = (uint64_t*)((char*)context + 0x40);
  if (g_probe_code && regs[20] == g_probe_code) {
    regs[20] = *(uint64_t*)regs[23]; /* return to the caller */
    regs[23] += 8;
    regs[7] = (uint64_t)-1; /* rax */
    g_probe_faulted = 1;
    return;
  }
  sigaction(SIGSEGV, &g_old_segv, NULL);
  sigaction(SIGBUS, &g_old_bus, NULL);
#else
  (void)context;
  g_probe_faulted = 1;
  siglongjmp(g_probe_jmp, 1);
#endif
}

/* returns the code's result, or -1 if running it faulted */
static int run_probe(void* code) {
  struct sigaction sa;
  memset(&sa, 0, sizeof(sa));
  sa.sa_sigaction = probe_handler;
  sa.sa_flags = SA_SIGINFO;
  sigemptyset(&sa.sa_mask);
  g_probe_faulted = 0;
  g_probe_code = (uintptr_t)code;
  sigaction(SIGSEGV, &sa, &g_old_segv);
  sigaction(SIGBUS, &sa, &g_old_bus);
  int r = -1;
#ifdef __PS4__
  r = ((fn_t)code)();
#else
  if (sigsetjmp(g_probe_jmp, 1) == 0) {
    r = ((fn_t)code)();
  }
#endif
  sigaction(SIGSEGV, &g_old_segv, NULL);
  sigaction(SIGBUS, &g_old_bus, NULL);
  g_probe_code = 0;
  return g_probe_faulted ? -1 : r;
}

static int test_rwx(void) {
  say("[1] RWX mapping, %u MB, hint %p ... ", EE_MAIN_MEM_SIZE >> 20, EE_MAIN_MEM_MAP);
  uint8_t* mem = mmap(EE_MAIN_MEM_MAP, EE_MAIN_MEM_SIZE, PROT_READ | PROT_WRITE | PROT_EXEC,
                      MAP_ANONYMOUS | MAP_PRIVATE, -1, 0);
  if (mem == MAP_FAILED) {
    say("mmap failed: %s\n", strerror(errno));
    return 0;
  }
  say("mapped at %p\n", (void*)mem);
  /* GOAL code lands at arbitrary offsets: test near the start and near the end */
  size_t offsets[] = {0x100000, EE_MAIN_MEM_SIZE - 0x1000};
  int ok = 1;
  for (unsigned i = 0; i < sizeof(offsets) / sizeof(offsets[0]); i++) {
    memcpy(mem + offsets[i], k_code, sizeof(k_code));
    int r = run_probe(mem + offsets[i]);
    say("    run at +0x%zx -> %d %s\n", offsets[i], r, r == 42 ? "OK" : (r == -1 ? "FAULT (not executable)" : "WRONG"));
    ok &= (r == 42);
  }
  if (!ok) {
    munmap(mem, EE_MAIN_MEM_SIZE);
    return 0;
  }
  /* rewrite and rerun, like the REPL reloading a function */
  uint8_t patched[sizeof(k_code)];
  memcpy(patched, k_code, sizeof(k_code));
  patched[1] = 7;
  memcpy(mem + offsets[0], patched, sizeof(patched));
  int r = run_probe(mem + offsets[0]);
  say("    rewrite and rerun -> %d %s\n", r, r == 7 ? "OK" : "WRONG");
  ok &= (r == 7);
  munmap(mem, EE_MAIN_MEM_SIZE);
  return ok;
}

static int test_dual_view(void) {
  say("[2] Split RW + RX views of shared memory ... ");
#ifdef SHM_ANON
  int fd = shm_open(SHM_ANON, O_RDWR, 0600);
#else
  char name[64];
  snprintf(name, sizeof(name), "/og_exec_test_%d", (int)getpid());
  int fd = shm_open(name, O_RDWR | O_CREAT | O_EXCL, 0600);
  if (fd >= 0) {
    shm_unlink(name);
  }
#endif
  if (fd < 0) {
    say("shm_open failed: %s\n", strerror(errno));
    return 0;
  }
  if (ftruncate(fd, EE_MAIN_MEM_SIZE) != 0) {
    say("ftruncate failed: %s\n", strerror(errno));
    close(fd);
    return 0;
  }
  uint8_t* rw = mmap(NULL, EE_MAIN_MEM_SIZE, PROT_READ | PROT_WRITE, MAP_SHARED, fd, 0);
  uint8_t* rx = mmap(NULL, EE_MAIN_MEM_SIZE, PROT_READ | PROT_EXEC, MAP_SHARED, fd, 0);
  close(fd);
  if (rw == MAP_FAILED || rx == MAP_FAILED) {
    say("mmap failed: %s (rw=%p rx=%p)\n", strerror(errno), (void*)rw, (void*)rx);
    return 0;
  }
  say("rw=%p rx=%p\n", (void*)rw, (void*)rx);
  memcpy(rw + 0x100000, k_code, sizeof(k_code));
  int r = run_probe(rx + 0x100000);
  say("    write via rw, run via rx -> %d %s\n", r, r == 42 ? "OK" : (r == -1 ? "FAULT (not executable)" : "WRONG"));
  munmap(rw, EE_MAIN_MEM_SIZE);
  munmap(rx, EE_MAIN_MEM_SIZE);
  return r == 42;
}

#ifdef __PS4__
int32_t sceKernelAvailableFlexibleMemorySize(size_t* size);
#endif

int main(void) {
  mkdir("/data/opengoal", 0777);
  g_log = fopen("/data/opengoal/exec_mem_test.txt", "w");
  say("OpenGOAL executable memory test\n");
#ifdef __PS4__
  size_t flex = 0;
  if (sceKernelAvailableFlexibleMemorySize(&flex) == 0) {
    say("flexible memory available: %zu MB\n", flex >> 20);
  }
#endif
  /* faults are caught (run_probe), so each test reports even if the memory can't run code */
  int rwx = test_rwx();
  int dual = test_dual_view();
  say("RESULT: rwx=%s dual_view=%s\n", rwx ? "yes" : "no", dual ? "yes" : "no");
  if (rwx) {
    say("The PC x86-64 runtime can be used as is.\n");
  } else if (dual) {
    say("Needs the split write/execute views on x86-64 (like the Apple Silicon build).\n");
  } else {
    say("Neither works: the homebrew enabler must allow executable memory.\n");
  }
  if (g_log) {
    fclose(g_log);
  }
  return 0;
}
