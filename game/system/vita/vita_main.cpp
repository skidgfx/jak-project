/*!
 * @file vita_main.cpp
 * Setup of gk on the PlayStation Vita.
 */

#include "vita_main.h"

#include <atomic>
#include <cstdarg>
#include <cstdio>
#include <cstring>
#include <deque>
#include <fstream>
#include <malloc.h>
#include <map>
#include <mutex>
#include <new>
#include <unordered_map>

#include "debugScreen.h"

#include "common/common_types.h"

#include <psp2/display.h>
#include <psp2/io/fcntl.h>
#include <psp2/io/stat.h>
#include <psp2/kernel/processmgr.h>
#include <psp2/kernel/sysmem.h>
#include <psp2/kernel/threadmgr.h>
#include <psp2/power.h>

// Read by VitaSDK's startup code. The EE memory isn't part of the newlib heap.
extern "C" {
unsigned int _newlib_heap_size_user = 128 * 1024 * 1024;
unsigned int _pthread_stack_default_user = 512 * 1024;
unsigned int sceUserMainThreadStackSize = 1024 * 1024;
}

namespace {

// Only in the test build, which has no graphics.
constexpr char TEST_RESULTS_PATH[] = "app0:data/expected.txt";

/*!
 * Compares the results of the GOAL tests in the test build with the results of the PC version.
 */
class TestResults {
 public:
  void load(const char* path) {
    std::ifstream file(path);
    std::string line;
    while (std::getline(file, line)) {
      const auto name = get_name(line);
      if (!name.empty()) {
        m_expected[name] = line;
      }
    }
  }

  /*!
   * Returns false if the line is a wrong test result.
   */
  bool add_line(const std::string& line) {
    if (line.find("link finish: ") != std::string::npos) {
      m_files_loaded++;
    }
    const auto it = m_expected.find(get_name(line));
    if (it == m_expected.end()) {
      return true;
    }
    if (it->second != line) {
      m_failed++;
      return false;
    }
    m_passed++;
    return true;
  }

  bool available() const { return !m_expected.empty(); }

  void show_summary() {
    if (m_expected.empty()) {
      return;
    }
    const int total = (int)m_expected.size();
    psvDebugScreenPrintf("\n\e[92mAll the game code is loaded.\e[0m\n");
    psvDebugScreenPrintf("  %d code files\n", m_files_loaded);
    psvDebugScreenPrintf("  \e[%dm%d of %d tests passed, %d failed\e[0m\n",
                         m_passed == total ? 92 : 91, m_passed, total, m_failed);
    psvDebugScreenPrintf("  %d ms since the start\n", (int)(sceKernelGetProcessTimeWide() / 1000));
    psvDebugScreenPrintf(
        "There are no graphics in this test. The errors about missing files are\n"
        "expected. The log is in " OG_CONSOLE_DATA_ROOT "/log.txt\n\n");
  }

 private:
  // lines are " = 12 [test-name]"
  static std::string get_name(const std::string& line) {
    const auto start = line.find("[t-");
    return start == std::string::npos ? "" : line.substr(start);
  }

  std::map<std::string, std::string> m_expected;
  int m_passed = 0;
  int m_failed = 0;
  int m_files_loaded = 0;
};

struct {
  std::mutex mutex;
  std::string line;
  SceUID file = -1;
  TestResults tests;
  // how often each line was printed
  std::unordered_map<std::string, int> counts;
  bool show = true;
  // the memory that the debug text is drawn to
  SceDisplayFrameBuf screen = {};
  // to show them after a crash
  std::deque<std::string> last_lines;
} g_log;

void finish_line(std::string line) {
  // remove the time, it's not useful on a small screen and would make each line unique.
  if (line.size() > 8 && line[0] == '[' && line[3] == ':' && line[6] == ']') {
    line = line.substr(8);
  }
  if (line.empty()) {
    return;
  }

  // Some errors are repeated on each frame, which would fill the memory card.
  constexpr int MAX_REPEATS = 3;
  constexpr int MAX_COUNTS = 4096;
  if (g_log.counts.size() > MAX_COUNTS) {
    g_log.counts.clear();
  }
  if (++g_log.counts[line] > MAX_REPEATS) {
    return;
  }
  if (g_log.file >= 0) {
    const auto text = line + "\n";
    sceIoWrite(g_log.file, text.data(), text.size());
  }

  constexpr int MAX_LAST_LINES = 20;
  g_log.last_lines.push_back(line);
  if (g_log.last_lines.size() > MAX_LAST_LINES) {
    g_log.last_lines.pop_front();
  }
  if (!g_log.show) {
    return;
  }

  const bool ok = g_log.tests.add_line(line);
  if (!ok) {
    psvDebugScreenPuts("\e[91mFAILED: ");
  }
  // the debug messages are too frequent to be shown, and drawing the text is slow.
  if (!ok || line.find("debug") == std::string::npos) {
    psvDebugScreenPuts(line.c_str());
    psvDebugScreenPuts("\e[0m\e[K\n");
  }
  if (line == "all code loaded") {
    g_log.tests.show_summary();
  }
}

int write_log(struct _reent*, void*, const char* data, int size) {
  // On the Vita, a system call outside of the thread's stack closes the program, without an error
  // message. Emulators don't check it.
  const bool bad_stack = sceKernelCheckThreadStack() == 0;
  std::lock_guard<std::mutex> lock(g_log.mutex);
  if (bad_stack) {
    finish_line("ERROR: this line was printed on an unknown stack:");
  }
  for (int i = 0; i < size; i++) {
    if (data[i] == '\n') {
      finish_line(g_log.line);
      g_log.line.clear();
    } else {
      g_log.line.push_back(data[i]);
    }
  }
  return size;
}

/*!
 * Print the addresses on the stack that could be return addresses. scripts/console/README.md
 * describes how to find the functions.
 */
__attribute__((noinline)) void print_stack() {
  SceKernelThreadInfo info = {};
  info.size = sizeof(info);
  if (sceKernelGetThreadInfo(sceKernelGetThreadId(), &info) < 0) {
    return;
  }
  const u32 here = (u32)&print_stack;
  printf("Thread %s, print_stack is at %08x\n", info.name, here);
  const u32* sp = (const u32*)__builtin_frame_address(0);
  const u32* end = (const u32*)((u32)info.stack + info.stackSize);
  if (sp < info.stack || sp >= end) {
    printf("The program was on another stack.\n");
    return;
  }
  std::string line;
  constexpr u32 MAX_DISTANCE = 32 * 1024 * 1024;
  constexpr int MAX_ADDRESSES = 60;
  for (int found = 0; sp < end && found < MAX_ADDRESSES; sp++) {
    // return addresses to Thumb code are odd
    if ((*sp & 1) && *sp - (here - MAX_DISTANCE) < 2 * MAX_DISTANCE) {
      char text[16];
      snprintf(text, sizeof(text), "%08x ", *sp);
      line += text;
      if (++found % 10 == 0) {
        printf("%s\n", line.c_str());
        line.clear();
      }
    }
  }
  printf("%s\n", line.c_str());
}

/*!
 * Called if there's no memory left for new.
 */
void on_out_of_memory() {
  const auto info = mallinfo();
  printf("Out of memory, %d kB are used and %d kB are free\n", info.uordblks / 1024,
         info.fordblks / 1024);
  abort();
}

}  // namespace

/*!
 * This replaces the function of newlib, which closes the program before the error can be read. It's
 * also called after failed asserts and unhandled exceptions. A handler for SIGABRT isn't enough,
 * because newlib has separate handlers for every thread.
 */
extern "C" void abort() {
  print_stack();
  fflush(nullptr);
  vita_show_error("The program has crashed. Press the PS button to close it.");
}

void vita_stop_screen_log() {
  std::lock_guard<std::mutex> lock(g_log.mutex);
  g_log.show = false;
}

void vita_show_error(const char* message) {
  // The renderer may still show its own frames, so set this again and again.
  if (!g_log.show) {
    psvDebugScreenPuts("\e[2J\e[H");
    for (const auto& line : g_log.last_lines) {
      psvDebugScreenPuts(line.c_str());
      psvDebugScreenPuts("\e[0m\e[K\n");
    }
  }
  psvDebugScreenPrintf("\n\e[91m%s\e[0m\n", message);
  while (true) {
    sceDisplaySetFrameBuf(&g_log.screen, SCE_DISPLAY_SETBUF_NEXTFRAME);
    sceKernelDelayThread(100 * 1000);
  }
}

void vita_init_log() {
  // the default is slower
  scePowerSetArmClockFrequency(444);
  scePowerSetBusClockFrequency(222);
  scePowerSetGpuClockFrequency(222);
  scePowerSetGpuXbarClockFrequency(166);

  sceIoMkdir("ux0:data", 0777);
  sceIoMkdir(OG_CONSOLE_DATA_ROOT, 0777);
  g_log.file =
      sceIoOpen(OG_CONSOLE_DATA_ROOT "/log.txt", SCE_O_WRONLY | SCE_O_CREAT | SCE_O_TRUNC, 0666);
  psvDebugScreenInit();
  sceDisplayWaitVblankStartMulti(2);
  g_log.screen.size = sizeof(g_log.screen);
  sceDisplayGetFrameBuf(&g_log.screen, SCE_DISPLAY_SETBUF_NEXTFRAME);
  std::set_new_handler(on_out_of_memory);
  g_log.tests.load(TEST_RESULTS_PATH);

  for (auto* file : {stdout, stderr}) {
    setvbuf(file, nullptr, _IOLBF, 1024);
    file->_write = write_log;
  }
  // to find the functions of the addresses in a crash dump
  printf("print_stack is at %08x\n", (u32)&print_stack);
}

std::vector<std::string> vita_get_args() {
  std::vector<std::string> args = {"gk"};
  std::ifstream file(OG_CONSOLE_DATA_ROOT "/gk-args.txt");
  std::string word;
  while (file >> word) {
    args.push_back(word);
  }
  if (args.size() == 1 && !g_log.tests.available()) {
    args = {"gk",
            "--game",
            "jak1",
            "--proj-path",
            OG_CONSOLE_DATA_ROOT,
            "--config-path",
            OG_CONSOLE_DATA_ROOT,
            "-v",
            "--",
            "-boot",
            "-fakeiso"};
  } else if (args.size() == 1) {
    args = {"gk",
            "--game",
            "jak1",
            "--proj-path",
            "app0:data",
            "--config-path",
            OG_CONSOLE_DATA_ROOT,
            "-v",
            "--no-display",
            "--",
            "-boot",
            "-fakeiso",
            "-debug"};
  }
  return args;
}

void* vita_alloc_memory(const char* name, size_t size) {
  size = (size + 0xfffff) & ~0xfffff;
  const SceUID block =
      sceKernelAllocMemBlock(name, SCE_KERNEL_MEMBLOCK_TYPE_USER_RW, size, nullptr);
  void* result = nullptr;
  if (block < 0 || sceKernelGetMemBlockBase(block, &result) < 0) {
    printf("Failed to allocate %d MB for %s: 0x%08x\n", (int)(size >> 20), name, block);
    return nullptr;
  }
  return result;
}

/*!
 * vitaGL prints its errors with this function. Put them in the log too, but not all of them,
 * because some are repeated in every frame.
 */
extern "C" int __wrap_sceClibPrintf(const char* format, ...) {
  constexpr int MAX_MESSAGES = 300;
  static std::atomic_int count = 0;
  if (count++ >= MAX_MESSAGES) {
    return 0;
  }
  char text[512];
  va_list args;
  va_start(args, format);
  vsnprintf(text, sizeof(text), format, args);
  va_end(args);
  return printf("[vitaGL] %s", text);
}
