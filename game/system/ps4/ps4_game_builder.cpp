#include "ps4_game_builder.h"

#include <algorithm>
#include <cerrno>
#include <chrono>
#include <cstdio>
#include <cstring>
#include <stdexcept>
#include <vector>

#include "common/common_types.h"
#include "common/log/log.h"
#include "common/util/FileUtil.h"
#include "common/util/SimpleThreadGroup.h"

#include "decompiler/extractor/extractor_steps.h"
#include "decompiler/extractor/extractor_util.h"
#include <sys/statvfs.h>

#include "third-party/zstd/lib/zstd.h"
#ifdef OG_PLATFORM_PS4
#include "ps4_kit.h"

extern "C" size_t sceKernelGetDirectMemorySize(void);
extern "C" int32_t sceKernelAvailableDirectMemorySize(off_t start,
                                                      off_t end,
                                                      size_t align,
                                                      off_t* start_out,
                                                      size_t* size_out);
#endif

namespace {

// The compiler walks nested code by recursion: as much stack as on a PC.
constexpr size_t kStackSize = 16 * 1024 * 1024;
// Each level unpacked at the same time needs memory (a PC uses all its cores).
constexpr int kLevelsAtOnce = 1;

// The player pressed Stop.
struct Stopped {};

double now_seconds() {
  using namespace std::chrono;
  return duration<double>(steady_clock::now().time_since_epoch()).count();
}

void log_memory() {
#ifdef OG_PLATFORM_PS4
  int overflow_heaps = 0;
  const size_t in_use = ps4_heap_in_use_mib(&overflow_heaps);
  char report[160] = "";
  ps4rt_heap_report(report, sizeof(report));
  // What is left for more heaps. The graphics driver takes its memory from there too.
  off_t start = 0;
  size_t largest = 0;
  sceKernelAvailableDirectMemorySize(0, (off_t)sceKernelGetDirectMemorySize(), 2 * 1024 * 1024,
                                     &start, &largest);
  lg::info("memory: {} MiB in use, {} overflow heaps, {}, {} MiB free for more", in_use,
           overflow_heaps, report, largest >> 20);
#endif
}

// Unpacks a .tar.zst made by make-build-data.sh: plain files in the ustar format.
void unpack(const std::vector<u8>& packed, const fs::path& to) {
  const auto size = ZSTD_getFrameContentSize(packed.data(), packed.size());
  if (size == ZSTD_CONTENTSIZE_ERROR || size == ZSTD_CONTENTSIZE_UNKNOWN || size > (1u << 30)) {
    throw std::runtime_error("the app's build files are damaged");
  }
  std::vector<u8> tar(size);
  if (ZSTD_decompress(tar.data(), tar.size(), packed.data(), packed.size()) != size) {
    throw std::runtime_error("the app's build files are damaged");
  }
  constexpr size_t kBlock = 512;
  // a field that ends at a zero or at its full length
  auto field = [](const u8* p, size_t length) {
    return std::string((const char*)p, strnlen((const char*)p, length));
  };
  int files = 0;
  for (size_t at = 0; at + kBlock <= tar.size() && tar[at] != 0;) {
    const u8* header = tar.data() + at;
    const std::string prefix = field(header + 345, 155);
    const std::string name = (prefix.empty() ? "" : prefix + "/") + field(header, 100);
    const size_t length = std::stoull(field(header + 124, 12), nullptr, 8);
    at += kBlock;
    if (length > tar.size() - at) {
      throw std::runtime_error("the app's build files are damaged");
    }
    if (header[156] == '0') {
      const fs::path path = to / name;
      file_util::create_dir_if_needed_for_file(path);
      file_util::write_binary_file(path, tar.data() + at, length);
      files++;
    }
    at += (length + kBlock - 1) / kBlock * kBlock;
  }
  lg::info("unpacked {} build files", files);
}

// Moves every file under from to the same place under to, replacing what is there.
void merge_into(const fs::path& from, const fs::path& to) {
  fs::create_directories(to);
  for (const auto& entry : fs::directory_iterator(from)) {
    const fs::path target = to / entry.path().filename();
    if (entry.is_directory()) {
      merge_into(entry.path(), target);
    } else {
      fs::rename(entry.path(), target);
    }
  }
}

u64 folder_size(const fs::path& folder) {
  u64 total = 0;
  for (const auto& entry : fs::recursive_directory_iterator(folder)) {
    if (entry.is_regular_file()) {
      total += entry.file_size();
    }
  }
  return total;
}

}  // namespace

Ps4GameBuilder::Ps4GameBuilder(std::string root, const std::string& tools)
    : m_root(std::move(root)) {
  for (const char* game : {"jak1", "jak2", "jak3"}) {
    const std::string path = tools + "/" + game + ".tar.zst";
    if (FILE* f = fopen(path.c_str(), "rb")) {
      fclose(f);
      m_archives[game] = file_util::read_binary_file(path);
    }
  }
}

Ps4GameBuilder::~Ps4GameBuilder() {
  m_stop = true;
  if (m_have_thread) {
    pthread_join(m_thread, nullptr);
  }
}

bool Ps4GameBuilder::can_build(const std::string& game) const {
  return m_archives.count(game) != 0;
}

bool Ps4GameBuilder::take_crashed(const std::string& game) {
  return remove((m_root + "/" + game + "/build-running").c_str()) == 0;
}

bool Ps4GameBuilder::running() const {
  std::lock_guard<std::mutex> lock(m_mutex);
  return m_status.state == BuildState::Running;
}

BuildStatus Ps4GameBuilder::status() const {
  std::lock_guard<std::mutex> lock(m_mutex);
  BuildStatus result = m_status;
  if (result.state == BuildState::Running) {
    result.seconds = now_seconds() - m_start;
  }
  return result;
}

void Ps4GameBuilder::start(const std::string& game) {
  if (running()) {
    return;
  }
  if (m_have_thread) {
    pthread_join(m_thread, nullptr);
    m_have_thread = false;
  }
  m_game = game;
  m_stop = false;
  m_used = true;
  {
    std::lock_guard<std::mutex> lock(m_mutex);
    m_status = {};
    m_status.state = BuildState::Running;
    m_start = now_seconds();
  }
  pthread_attr_t attr;
  pthread_attr_init(&attr);
  pthread_attr_setstacksize(&attr, kStackSize);
  const int error = pthread_create(&m_thread, &attr, thread_main, this);
  pthread_attr_destroy(&attr);
  if (error == 0) {
    m_have_thread = true;
  } else {
    std::lock_guard<std::mutex> lock(m_mutex);
    m_status.state = BuildState::Failed;
    m_status.message = std::string("Couldn't start: ") + strerror(error);
  }
}

void* Ps4GameBuilder::thread_main(void* self) {
  ((Ps4GameBuilder*)self)->run();
  return nullptr;
}

void Ps4GameBuilder::check_stop() const {
  if (m_stop) {
    throw Stopped{};
  }
}

void Ps4GameBuilder::set_step(int step, const std::string& name) {
  check_stop();
  lg::info("--- step {} of {}: {}", step, kSteps, name);
  log_memory();
  std::lock_guard<std::mutex> lock(m_mutex);
  m_status.step = step;
  m_status.step_name = name;
  m_status.done = m_status.total = 0;
}

void Ps4GameBuilder::set_progress(int done, int total) {
  std::lock_guard<std::mutex> lock(m_mutex);
  m_status.done = done;
  m_status.total = total;
}

void Ps4GameBuilder::run() {
#ifdef OG_PLATFORM_PS4
  // The PS4 lets a busy thread keep its core: below the default (700), so that the screen and the
  // controller get theirs. The threads this one starts inherit it.
  ps4_kit_set_thread_priority(730);
#endif
  SimpleThreadGroup::set_max_workers(kLevelsAtOnce);
  const std::string marker = m_root + "/" + m_game + "/build-running";
  BuildState state = BuildState::Done;
  std::string message;
  try {
    lg::set_file("build.log", false, false, m_root + "/diag");
    lg::disable_ansi_colors();
    lg::set_stdout_level(lg::level::off_unless_die);
    file_util::write_text_file(marker, "");
    build();
  } catch (const Stopped&) {
    state = BuildState::Stopped;
  } catch (const std::bad_alloc&) {
    state = BuildState::Failed;
    message = "The PS4 ran out of memory.";
  } catch (const std::exception& e) {
    state = BuildState::Failed;
    message = e.what();
  }
  log_memory();
  lg::info("build of {} ended after {:.0f} s: {} {}", m_game, now_seconds() - m_start,
           state == BuildState::Done      ? "done"
           : state == BuildState::Stopped ? "stopped"
                                          : "failed",
           message);
  std::error_code ec;
  fs::remove_all(fs::path(m_root) / m_game / "build", ec);
  remove(marker.c_str());
  // what the tools keep for the whole process, for another build
  lg::finish();
  file_util::reset_project_path();
  file_util::set_iso_data_dir("");
  SimpleThreadGroup::set_max_workers(0);
  std::lock_guard<std::mutex> lock(m_mutex);
  m_status.seconds = now_seconds() - m_start;
  m_status.state = state;
  m_status.message = message;
}

void Ps4GameBuilder::build() {
  const fs::path game_dir = fs::path(m_root) / m_game;
  const fs::path disc = game_dir / "disc";
  const fs::path project = game_dir / "build";

  set_step(1, "Checking the disc's files");
  const auto [serial, elf_hash] = findElfFile(disc);
  if (!serial || !elf_hash) {
    throw std::runtime_error("The copied disc isn't complete. Copy it again.");
  }
  const BuildInfo build_info{*serial, *elf_hash};
  const auto version = get_version_info_from_build_info(build_info);
  if (!version || version->game_name != m_game) {
    throw std::runtime_error("This version of the disc (" + *serial +
                             ") isn't one that the tools know.");
  }
  lg::info("{} ({}, {})", version->canonical_name, *serial, version->decomp_config_version);
  // The extractor's own file, a list with one entry: its steps read the version from there.
  file_util::write_text_file(disc / "buildinfo.json", nlohmann::json{build_info}.dump(2));
  fs::remove_all(project);
  // Most of the disc's files are copied as they are. Unpacking and compiling the rest takes up to
  // half as much again (0.7 GB for Jak 1, 1.9 GB for Jak II).
  const u64 needed = folder_size(disc) * 3 / 2 + 100'000'000;
  struct statvfs space;
  if (statvfs(m_root.c_str(), &space) == 0) {
    const u64 available = (u64)space.f_bavail * space.f_frsize;
    lg::info("{} bytes free, {} needed", available, needed);
    if (available > 0 && available < needed) {
      throw std::runtime_error(
          fmt::format("Not enough free space: building needs {:.1f} GB, {:.1f} GB is free.",
                      needed / 1e9, available / 1e9));
    }
  }
  unpack(m_archives.at(m_game), project);
  if (!file_util::setup_project_path(project)) {
    throw std::runtime_error("Couldn't set up the build folder.");
  }

  set_step(2, "Unpacking levels and textures");
  if (decompile(disc, m_game, "{}") != ExtractorErrorCode::SUCCESS) {
    throw std::runtime_error("Couldn't unpack the disc's files.");
  }

  set_step(3, "Compiling the game");
  const auto result = compile(
      disc, m_game, emitter::InstructionSet::X86,
      [this](int done, int total, const std::string&) {
        check_stop();
        set_progress(done, total);
      },
      false);
  if (result != ExtractorErrorCode::SUCCESS) {
    throw std::runtime_error("Couldn't find the game's sources.");
  }

  set_step(4, "Installing");
  const fs::path data = game_dir / "data";
  const fs::path made = project / "out" / m_game;
  const fs::path installed = data / "out" / m_game;
  for (const char* file : {"iso/KERNEL.CGO", "iso/GAME.CGO", "fr3/GAME.fr3"}) {
    if (!fs::exists(made / file)) {
      throw std::runtime_error(std::string("The build didn't make ") + file + ".");
    }
  }
  fs::remove_all(made / "obj");
  // The player may have put files of their own here, so these are only added to.
  merge_into(project / "game", data / "game");
  merge_into(project / "custom_assets", data / "custom_assets");
  // The game's own files are replaced as a whole, so that old and new ones can't get mixed.
  fs::create_directories(installed.parent_path());
  const bool replace = fs::exists(installed);
  const fs::path old = project / "replaced";
  if (replace) {
    fs::rename(installed, old);
  }
  std::error_code ec;
  fs::rename(made, installed, ec);
  if (ec) {
    if (replace) {
      fs::rename(old, installed);
    }
    throw std::runtime_error("Couldn't move the finished game into place: " + ec.message());
  }
}
