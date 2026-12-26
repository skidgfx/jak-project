/*!
 * @file vita_main.cpp
 * Setup of gk on the PlayStation Vita.
 */

#include "vita_main.h"

#include <csignal>
#include <cstdio>
#include <cstring>
#include <fstream>
#include <map>
#include <mutex>
#include <unordered_map>

#include "debugScreen.h"

#include "common/common_types.h"

#include <psp2/io/fcntl.h>
#include <psp2/io/stat.h>
#include <psp2/kernel/processmgr.h>
#include <psp2/kernel/sysmem.h>
#include <psp2/kernel/threadmgr.h>
#include <psp2/power.h>

// Read by VitaSDK's startup code. The EE memory isn't part of the newlib heap.
extern "C" {
unsigned int _newlib_heap_size_user = 96 * 1024 * 1024;
unsigned int _pthread_stack_default_user = 512 * 1024;
unsigned int sceUserMainThreadStackSize = 1024 * 1024;
}

namespace {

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
 * Called by abort(), so also after failed asserts and unhandled exceptions. Without this, the
 * program is closed before the error can be read.
 */
void on_abort(int) {
  fflush(nullptr);
  psvDebugScreenPuts("\e[91mThe program has crashed. Press the PS button to close it.\e[0m\n");
  while (true) {
    sceKernelDelayThread(1000 * 1000);
  }
}
}  // namespace

void vita_init_log() {
  // the default is slower
  scePowerSetArmClockFrequency(444);
  scePowerSetBusClockFrequency(222);

  sceIoMkdir("ux0:data", 0777);
  sceIoMkdir(OG_CONSOLE_DATA_ROOT, 0777);
  g_log.file =
      sceIoOpen(OG_CONSOLE_DATA_ROOT "/log.txt", SCE_O_WRONLY | SCE_O_CREAT | SCE_O_TRUNC, 0666);
  psvDebugScreenInit();
  signal(SIGABRT, on_abort);
  g_log.tests.load("app0:data/expected.txt");

  for (auto* file : {stdout, stderr}) {
    setvbuf(file, nullptr, _IOLBF, 1024);
    file->_write = write_log;
  }
}

std::vector<std::string> vita_get_args() {
  std::vector<std::string> args = {"gk"};
  std::ifstream file(OG_CONSOLE_DATA_ROOT "/gk-args.txt");
  std::string word;
  while (file >> word) {
    args.push_back(word);
  }
  if (args.size() == 1) {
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
