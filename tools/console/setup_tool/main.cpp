// OpenGOAL Console Setup: a small Windows / Linux app that makes the game data from the player's
// own disc image with the extractor next to it, then sends that data to a jailbroken PS4 over FTP.
// See scripts/console/README.md for the layout it produces on the console.

#include <algorithm>
#include <atomic>
#include <chrono>
#include <cmath>
#include <cstdio>
#include <cstring>
#include <ctime>
#include <filesystem>
#include <fstream>
#include <mutex>
#include <set>
#include <string>
#include <thread>
#include <unordered_map>
#include <vector>

#ifdef _WIN32
#ifndef NOMINMAX
#define NOMINMAX
#endif
#include <windows.h>
#endif

#include "ftp_client.h"
#include "process_runner.h"

#include "third-party/SDL/include/SDL3/SDL.h"
#include "third-party/SDL/include/SDL3/SDL_main.h"
#include "third-party/imgui/imgui.h"
#include "third-party/imgui/imgui_impl_opengl3.h"
#include "third-party/imgui/imgui_impl_sdl3.h"
#include "third-party/imgui/imgui_internal.h"
#include "third-party/imgui/imgui_stdlib.h"
#include "third-party/json.hpp"
#include "third-party/stb_image/stb_image.h"

namespace fs = std::filesystem;
using namespace console_setup;

namespace {

constexpr const char* kAppTitle = "OpenGOAL Console Setup";
constexpr const char* kConsoleRoot = "/data/opengoal";
constexpr int kDefaultFtpPort = 2121;  // GoldHEN's FTP server

struct Game {
  const char* name;  // as in the extractor's -g and the folder names
  const char* title;
};
constexpr Game kGames[] = {{"jak1", "Jak and Daxter"}, {"jak2", "Jak II"}, {"jak3", "Jak 3"}};

std::string game_title(const std::string& name) {
  for (const auto& g : kGames) {
    if (name == g.name) {
      return g.title;
    }
  }
  return name;
}

// Each game has its own data folder on the console, where the PS4 launcher looks for it
// (game/system/ps4/ps4_game_data.h).
std::string console_data_dir(const std::string& game) {
  return std::string(kConsoleRoot) + "/" + game + "/data";
}

// ---------------------------------------------------------------------------------------------
// Colors
// ---------------------------------------------------------------------------------------------

ImVec4 rgb(int r, int g, int b, float a = 1.f) {
  return ImVec4(r / 255.f, g / 255.f, b / 255.f, a);
}

const ImVec4 kBg = rgb(14, 17, 23);
const ImVec4 kCard = rgb(23, 28, 37);
const ImVec4 kCardBorder = rgb(41, 49, 63);
const ImVec4 kField = rgb(32, 39, 51);
const ImVec4 kText = rgb(230, 234, 240);
const ImVec4 kTextDim = rgb(138, 149, 166);
const ImVec4 kAccent = rgb(255, 145, 46);  // eco orange
const ImVec4 kAccentHover = rgb(255, 168, 89);
const ImVec4 kAccentActive = rgb(230, 120, 25);
const ImVec4 kGreen = rgb(88, 214, 141);  // green eco
const ImVec4 kBlue = rgb(84, 166, 255);   // blue eco
const ImVec4 kRed = rgb(255, 99, 99);
const ImVec4 kYellow = rgb(255, 207, 82);

ImU32 col(const ImVec4& c, float alpha_mul = 1.f) {
  return ImGui::GetColorU32(ImVec4(c.x, c.y, c.z, c.w * alpha_mul));
}

// ---------------------------------------------------------------------------------------------
// Log shared by all workers
// ---------------------------------------------------------------------------------------------

enum class LogLevel { Info, Good, Warn, Error };

struct LogLine {
  std::string text;
  LogLevel level;
};

class Log {
 public:
  void add(const std::string& text, LogLevel level = LogLevel::Info) {
    std::lock_guard<std::mutex> lock(m_mutex);
    m_lines.push_back({text, level});
    if (m_lines.size() > 4000) {
      m_lines.erase(m_lines.begin(), m_lines.begin() + 1000);
    }
    m_version++;
  }
  std::vector<LogLine> snapshot(uint64_t* version) {
    std::lock_guard<std::mutex> lock(m_mutex);
    *version = m_version;
    return m_lines;
  }
  void clear() {
    std::lock_guard<std::mutex> lock(m_mutex);
    m_lines.clear();
    m_version++;
  }
  std::string all_text() {
    std::lock_guard<std::mutex> lock(m_mutex);
    std::string out;
    for (auto& l : m_lines) {
      out += l.text + "\n";
    }
    return out;
  }

 private:
  std::mutex m_mutex;
  std::vector<LogLine> m_lines;
  uint64_t m_version = 0;
};

Log g_log;

// Thread safe string for status text written by workers.
class SharedString {
 public:
  void set(const std::string& s) {
    std::lock_guard<std::mutex> lock(m_mutex);
    m_value = s;
  }
  std::string get() {
    std::lock_guard<std::mutex> lock(m_mutex);
    return m_value;
  }

 private:
  std::mutex m_mutex;
  std::string m_value;
};

// ---------------------------------------------------------------------------------------------
// Formatting helpers
// ---------------------------------------------------------------------------------------------

std::string format_bytes(double bytes) {
  const char* units[] = {"B", "KB", "MB", "GB", "TB"};
  int u = 0;
  while (bytes >= 1024.0 && u < 4) {
    bytes /= 1024.0;
    u++;
  }
  char buf[64];
  snprintf(buf, sizeof(buf), u == 0 ? "%.0f %s" : "%.1f %s", bytes, units[u]);
  return buf;
}

std::string format_duration(double seconds) {
  if (seconds < 0 || !std::isfinite(seconds)) {
    return "--";
  }
  const int s = (int)seconds;
  char buf[64];
  if (s >= 3600) {
    snprintf(buf, sizeof(buf), "%dh %02dm", s / 3600, (s / 60) % 60);
  } else if (s >= 60) {
    snprintf(buf, sizeof(buf), "%dm %02ds", s / 60, s % 60);
  } else {
    snprintf(buf, sizeof(buf), "%ds", s);
  }
  return buf;
}

std::string path_to_utf8(const fs::path& p) {
  const auto u8 = p.u8string();
  return std::string(u8.begin(), u8.end());
}

fs::path utf8_to_path(const std::string& s) {
#if defined(__cpp_char8_t)
  return fs::path(std::u8string(s.begin(), s.end()));
#else
  return fs::u8path(s);
#endif
}

std::string trim(std::string s) {
  while (!s.empty() && isspace((unsigned char)s.back())) {
    s.pop_back();
  }
  size_t i = 0;
  while (i < s.size() && isspace((unsigned char)s[i])) {
    i++;
  }
  return s.substr(i);
}

// ---------------------------------------------------------------------------------------------
// Settings
// ---------------------------------------------------------------------------------------------

// Where the disc comes from.
enum class Source {
  Image,    // an .iso file
  Drive,    // a disc drive of this PC
  Console,  // the copy that the PS4's launcher made
};

struct Settings {
  std::string game = "jak1";
  Source source = Source::Image;
  std::string iso_path;
  std::string console_ip;
  int console_port = kDefaultFtpPort;
  bool send_everything = false;
  bool skip_existing = true;
};

fs::path settings_path() {
  char* pref = SDL_GetPrefPath("OpenGOAL", "console-setup");
  if (!pref) {
    return {};
  }
  fs::path p = utf8_to_path(pref) / "settings.json";
  SDL_free(pref);
  return p;
}

Settings load_settings() {
  Settings s;
  try {
    std::ifstream f(settings_path());
    if (f) {
      auto j = nlohmann::json::parse(f);
      const std::string game = j.value("game", s.game);
      for (const auto& g : kGames) {
        if (game == g.name) {
          s.game = game;
        }
      }
      const std::string source = j.value("source", j.value("use_drive", false) ? "drive" : "image");
      s.source = source == "console" ? Source::Console
                 : source == "drive" ? Source::Drive
                                     : Source::Image;
      s.iso_path = j.value("iso_path", s.iso_path);
      s.console_ip = j.value("console_ip", s.console_ip);
      s.console_port = j.value("console_port", s.console_port);
      s.send_everything = j.value("send_everything", s.send_everything);
      s.skip_existing = j.value("skip_existing", s.skip_existing);
    }
  } catch (...) {
  }
  return s;
}

void save_settings(const Settings& s) {
  try {
    nlohmann::json j;
    j["game"] = s.game;
    j["source"] = s.source == Source::Console ? "console"
                  : s.source == Source::Drive ? "drive"
                                              : "image";
    j["iso_path"] = s.iso_path;
    j["console_ip"] = s.console_ip;
    j["console_port"] = s.console_port;
    j["send_everything"] = s.send_everything;
    j["skip_existing"] = s.skip_existing;
    std::ofstream f(settings_path());
    f << j.dump(2);
  } catch (...) {
  }
}

// ---------------------------------------------------------------------------------------------
// Game data on this PC
// ---------------------------------------------------------------------------------------------

struct LocalFile {
  fs::path local;
  std::string rel;  // path under data/, with forward slashes
  uint64_t size = 0;
};

// The folders under data/ that the console runtime reads (out/<game>/iso and fr3, the game assets
// and shaders, texture replacements). Everything else is only needed to build the data.
bool console_needs(const std::string& rel, const std::string& game) {
  auto starts = [&](const std::string& prefix) { return rel.rfind(prefix, 0) == 0; };
  if (starts("game/assets/")) {
    // this game's assets and the shared ones (fonts, controller database), not the other games'
    return starts("game/assets/" + game + "/") || starts("game/assets/fonts/") ||
           rel.find('/', 12) == std::string::npos;
  }
  return starts("out/" + game + "/iso/") || starts("out/" + game + "/fr3/") || starts("game/") ||
         starts("custom_assets/" + game + "/");
}

// Whether a file belongs to one of the other games, which have their own folders on the console.
bool other_games_file(const std::string& rel, const std::string& game) {
  for (const auto& g : kGames) {
    if (game == g.name) {
      continue;
    }
    for (const char* dir : {"out/", "game/assets/", "custom_assets/", "goal_src/"}) {
      if (rel.rfind(std::string(dir) + g.name + "/", 0) == 0) {
        return true;
      }
    }
  }
  return false;
}

std::vector<LocalFile> scan_data(const fs::path& data_dir,
                                 const std::string& game,
                                 bool everything,
                                 uint64_t* total) {
  std::vector<LocalFile> files;
  *total = 0;
  std::error_code ec;
  for (auto it = fs::recursive_directory_iterator(data_dir, ec);
       !ec && it != fs::recursive_directory_iterator(); it.increment(ec)) {
    if (!it->is_regular_file(ec)) {
      continue;
    }
    std::string rel = path_to_utf8(fs::relative(it->path(), data_dir, ec));
    std::replace(rel.begin(), rel.end(), '\\', '/');
    if (rel.rfind("decompiler_out/", 0) == 0 || rel.rfind("log/", 0) == 0 ||
        rel.rfind("iso_data/", 0) == 0 || rel.rfind("_temp", 0) == 0) {
      continue;
    }
    if (other_games_file(rel, game) || (!everything && !console_needs(rel, game))) {
      continue;
    }
    LocalFile f;
    f.local = it->path();
    f.rel = rel;
    f.size = it->file_size(ec);
    *total += f.size;
    files.push_back(std::move(f));
  }
  // KERNEL.CGO goes last: the launcher on the console takes a game with it as installed, and it can
  // be on screen while the files arrive.
  const std::string last = "out/" + game + "/iso/KERNEL.CGO";
  std::sort(files.begin(), files.end(), [&](const LocalFile& a, const LocalFile& b) {
    const bool a_last = a.rel == last, b_last = b.rel == last;
    return a_last != b_last ? b_last : a.rel < b.rel;
  });
  return files;
}

bool game_data_ready(const fs::path& data_dir, const std::string& game) {
  std::error_code ec;
  const fs::path iso = data_dir / "out" / game / "iso";
  return fs::exists(iso / "KERNEL.CGO", ec) && fs::exists(iso / "GAME.CGO", ec);
}

// ---------------------------------------------------------------------------------------------
// Disc drives
// ---------------------------------------------------------------------------------------------

struct DiscDrive {
  fs::path root;
  std::string label;  // "D:  JAK_AND_DAXTER"
};

// A PS2 game disc has SYSTEM.CNF at its root, and the Jak games keep their data in DGO/.
bool looks_like_game_disc(const fs::path& root) {
  std::error_code ec;
  return fs::is_directory(root / "DGO", ec) &&
         (fs::exists(root / "SYSTEM.CNF", ec) || fs::exists(root / "system.cnf", ec));
}

std::vector<DiscDrive> find_disc_drives() {
  std::vector<DiscDrive> out;
#ifdef _WIN32
  // an empty drive must not pop up "insert a disk" dialogs
  const UINT old_mode = SetErrorMode(SEM_FAILCRITICALERRORS | SEM_NOOPENFILEERRORBOX);
  wchar_t drives[512];
  const DWORD len = GetLogicalDriveStringsW(511, drives);
  for (const wchar_t* d = drives; len && *d; d += wcslen(d) + 1) {
    const UINT type = GetDriveTypeW(d);
    if (type != DRIVE_CDROM && type != DRIVE_REMOVABLE) {
      continue;
    }
    wchar_t volume[MAX_PATH + 1] = {0};
    if (!GetVolumeInformationW(d, volume, MAX_PATH, nullptr, nullptr, nullptr, nullptr, 0)) {
      continue;  // no disc in it
    }
    const fs::path root(d);
    if (!looks_like_game_disc(root)) {
      continue;
    }
    DiscDrive drive;
    drive.root = root;
    std::string letter = path_to_utf8(root);
    if (!letter.empty() && (letter.back() == '\\' || letter.back() == '/')) {
      letter.pop_back();
    }
    drive.label = letter + "  " + path_to_utf8(fs::path(volume));
    out.push_back(drive);
  }
  SetErrorMode(old_mode);
#else
  std::error_code ec;
  std::vector<fs::path> roots = {"/media", "/run/media", "/mnt", "/Volumes"};
  for (const auto& base : roots) {
    for (auto it = fs::recursive_directory_iterator(base, ec);
         !ec && it != fs::recursive_directory_iterator(); it.increment(ec)) {
      if (it.depth() >= 2) {
        it.disable_recursion_pending();
      }
      if (it->is_directory(ec) && looks_like_game_disc(it->path())) {
        out.push_back({it->path(), path_to_utf8(it->path())});
        it.disable_recursion_pending();
      }
    }
  }
#endif
  return out;
}

// Copies a whole disc into a folder, for the extractor's folder input (it writes a buildinfo.json
// next to the files, which a disc can't take). Reports bytes copied; stops when cancel is set.
bool copy_disc(const fs::path& from,
               const fs::path& to,
               std::atomic<uint64_t>& done,
               std::atomic<uint64_t>& total,
               std::atomic<bool>& cancel,
               std::string& err) {
  std::error_code ec;
  std::vector<std::pair<fs::path, uint64_t>> files;
  total = 0;
  done = 0;
  for (auto it = fs::recursive_directory_iterator(from, ec);
       !ec && it != fs::recursive_directory_iterator(); it.increment(ec)) {
    if (it->is_regular_file(ec)) {
      const uint64_t size = it->file_size(ec);
      files.push_back({it->path(), size});
      total += size;
    }
  }
  if (ec || files.empty()) {
    err = "Couldn't read the disc. Is it still in the drive?";
    return false;
  }
  fs::remove_all(to, ec);
  fs::create_directories(to, ec);
  std::vector<char> buf(4 << 20);
  for (auto& [path, size] : files) {
    if (cancel) {
      return false;
    }
    const fs::path dst = to / fs::relative(path, from, ec);
    fs::create_directories(dst.parent_path(), ec);
    std::ifstream in(path, std::ios::binary);
    std::ofstream out(dst, std::ios::binary | std::ios::trunc);
    if (!in || !out) {
      err = "Couldn't copy " + path_to_utf8(path) + " from the disc.";
      return false;
    }
    while (in && !cancel) {
      in.read(buf.data(), buf.size());
      const std::streamsize n = in.gcount();
      if (n <= 0) {
        break;
      }
      out.write(buf.data(), n);
      if (!out) {
        err = "Couldn't write " + path_to_utf8(dst) + ". Is the drive full?";
        return false;
      }
      done += (uint64_t)n;
    }
    if (in.bad()) {
      err =
          "Reading " + path_to_utf8(path) + " from the disc failed. Clean the disc and try again.";
      return false;
    }
  }
  return !cancel;
}

// The same from the copy that the PS4's launcher made of the disc in its own drive
// (game/system/ps4/ps4_disc_copy.h), over FTP.
bool copy_console_disc(const std::string& ip,
                       int port,
                       const std::string& game,
                       const fs::path& to,
                       std::atomic<uint64_t>& done,
                       std::atomic<uint64_t>& total,
                       std::atomic<bool>& cancel,
                       std::string& err) {
  const std::string remote_root = std::string(kConsoleRoot) + "/" + game + "/disc";
  total = 0;
  done = 0;
  FtpClient ftp;
  if (!ftp.connect(ip, port)) {
    err = ftp.error();
    return false;
  }
  if (!ftp.dir_exists(remote_root)) {
    err = "The PS4 has no copy of the " + game_title(game) +
          " disc. In the launcher on your PS4, choose the game, press Triangle and copy the disc "
          "first.";
    return false;
  }
  struct RemoteFile {
    std::string rel;
    uint64_t size;
  };
  std::vector<RemoteFile> files;
  std::vector<std::string> dirs = {""};
  for (size_t i = 0; i < dirs.size() && !cancel; i++) {
    const std::string dir = dirs[i];  // "" or "DGO/"
    std::vector<FtpEntry> entries;
    if (!ftp.list(remote_root + (dir.empty() ? "" : "/" + dir.substr(0, dir.size() - 1)),
                  entries)) {
      err = ftp.error();
      return false;
    }
    for (const auto& e : entries) {
      // names come from the network: none may lead out of the folder
      if (e.name.empty() || e.name == "." || e.name == ".." ||
          e.name.find_first_of("/\\:") != std::string::npos) {
        continue;
      }
      if (e.is_dir) {
        if (std::count(dir.begin(), dir.end(), '/') < 8) {
          dirs.push_back(dir + e.name + "/");
        }
      } else {
        files.push_back({dir + e.name, e.size});
        total += e.size;
      }
    }
  }
  if (cancel) {
    return false;
  }
  if (files.empty()) {
    err = "The copy of the disc on the PS4 is empty. Copy the disc again in the launcher.";
    return false;
  }
  std::error_code ec;
  const auto space = fs::space(to.parent_path().parent_path(), ec);
  if (!ec && space.available < total) {
    err = "This PC's drive needs " + format_bytes((double)total.load()) +
          " of free space for the copy of the disc.";
    return false;
  }
  fs::remove_all(to, ec);
  uint64_t before = 0;
  for (const auto& f : files) {
    const fs::path dst = to / utf8_to_path(f.rel);
    fs::create_directories(dst.parent_path(), ec);
    bool ok = false;
    for (int attempt = 0; attempt < 3 && !ok && !cancel; attempt++) {
      if (attempt > 0) {
        g_log.add("Retrying " + f.rel + "...", LogLevel::Warn);
        std::this_thread::sleep_for(std::chrono::seconds(2));
        if (!ftp.connected() && !ftp.connect(ip, port)) {
          continue;
        }
      }
      ok = ftp.download(remote_root + "/" + f.rel, dst, [&](uint64_t n) {
        done = before + n;
        return !cancel.load();
      });
      // a connection that drops can look like the end of the file
      ok = ok && fs::file_size(dst, ec) == f.size && !ec;
    }
    if (cancel) {
      return false;
    }
    if (!ok) {
      err = "Couldn't get " + f.rel + " from the PS4. " + ftp.error();
      return false;
    }
    before += f.size;
    done = before;
  }
  return true;
}

// ---------------------------------------------------------------------------------------------
// Extraction (runs the extractor)
// ---------------------------------------------------------------------------------------------

enum class ExtractStage {
  Idle,
  CopyingDisc,
  Extracting,
  Decompiling,
  Compiling,
  Done,
  Failed,
  Cancelled
};

const char* extract_stage_name(ExtractStage s) {
  switch (s) {
    case ExtractStage::CopyingDisc:
      return "Copying the disc";
    case ExtractStage::Extracting:
      return "Reading the disc image";
    case ExtractStage::Decompiling:
      return "Decompiling the game";
    case ExtractStage::Compiling:
      return "Building the game data";
    default:
      return "";
  }
}

std::string extractor_error_text(int code) {
  switch (code) {
    case 3990:
    case 3991:
      return "The extractor didn't understand the input. Pick an .iso file.";
    case 4000:
    case 4001:
    case 4002:
      return "This disc image isn't a version of the game OpenGOAL knows.";
    case 4010:
    case 4011:
    case 4012:
    case 4020:
      return "The disc image doesn't match a known dump. It may be damaged or modified.";
    case 4030:
      return "Decompiling failed. Open the details below for the reason.";
    case 4040:
      return "The disc image path doesn't work. Pick the .iso file again.";
    case 4041:
      return "The disc image looks too small or damaged.";
    case 4050:
      return "The extractor couldn't find its data folder. Keep this app next to extractor.exe.";
    default:
      return "The extractor stopped with error " + std::to_string(code) +
             ". Open the details below for the reason.";
  }
}

struct Extraction {
  ProcessRunner runner;
  std::atomic<ExtractStage> stage{ExtractStage::Idle};
  std::atomic<int> compile_percent{0};
  std::atomic<bool> cancel_requested{false};
  SharedString last_line;
  SharedString result;
  SharedString wrong_game;  // the game this disc is for, when it isn't the chosen one
  std::chrono::steady_clock::time_point started;
  // a disc drive or the PS4: copied first on this thread, then the extractor runs on the copy
  std::thread copy_thread;
  std::atomic<bool> copy_running{false};
  std::atomic<bool> copy_ok{false};
  std::atomic<uint64_t> copy_done{0};
  std::atomic<uint64_t> copy_total{0};
  SharedString copy_error;
  fs::path copy_dest;

  ~Extraction() {
    cancel_requested = true;
    if (copy_thread.joinable()) {
      copy_thread.join();
    }
  }

  void on_line(const std::string& raw) {
    const std::string line = trim(raw);
    if (line.empty()) {
      return;
    }
    g_log.add(line, line.find("[error]") != std::string::npos ? LogLevel::Error : LogLevel::Info);
    last_line.set(line);
    // "Serial 'SCUS-97265' is for jak2, expecting an ISO for jak1": it would carry on regardless
    const auto is_for = line.find(" is for ");
    if (is_for != std::string::npos && line.find("expecting an ISO for") != std::string::npos) {
      const auto start = is_for + 8;
      wrong_game.set(line.substr(start, line.find(',', start) - start));
    }
    // goalc's make prints "[ 42%] [goalc   ] file"
    if (line.size() > 6 && line[0] == '[' && line.find("%]") != std::string::npos) {
      const int pct = atoi(line.c_str() + 1);
      if (pct >= 0 && pct <= 100) {
        compile_percent = pct;
        stage = ExtractStage::Compiling;
      }
      return;
    }
    if (stage == ExtractStage::Extracting &&
        (line.find("ecompil") != std::string::npos || line.find("[Decomp") != std::string::npos ||
         line.find("Reading") != std::string::npos)) {
      // the extractor logs its decompiler config once it moves on from the disc image
      if (line.find("ecompil") != std::string::npos || line.find("config") != std::string::npos) {
        stage = ExtractStage::Decompiling;
      }
    }
    if (stage != ExtractStage::Compiling &&
        (line.find("Compil") != std::string::npos || line.find("[goalc") != std::string::npos)) {
      stage = ExtractStage::Compiling;
    }
  }

  // Overall progress, roughly weighted by how long each stage takes.
  float progress() const {
    switch (stage.load()) {
      case ExtractStage::CopyingDisc:
        return copy_total ? (float)((double)copy_done / (double)copy_total) : 0.f;
      case ExtractStage::Extracting:
        return 0.03f;
      case ExtractStage::Decompiling:
        return 0.08f;
      case ExtractStage::Compiling:
        return 0.15f + 0.85f * compile_percent / 100.f;
      case ExtractStage::Done:
        return 1.f;
      default:
        return 0.f;
    }
  }
};

// ---------------------------------------------------------------------------------------------
// Console (FTP) work, one job at a time on a worker thread
// ---------------------------------------------------------------------------------------------

enum class ConnState { Unknown, Connecting, Connected, Failed };
enum class SendState { Idle, Scanning, Sending, Done, Failed, Cancelled };

struct ConsoleWork {
  std::thread worker;
  std::atomic<bool> busy{false};
  std::atomic<bool> cancel{false};

  std::atomic<ConnState> conn{ConnState::Unknown};
  SharedString conn_message;
  SharedString server_name;
  std::atomic<bool> console_has_game{false};

  std::atomic<SendState> send{SendState::Idle};
  std::atomic<uint64_t> bytes_total{0};
  std::atomic<uint64_t> bytes_done{0};
  std::atomic<uint64_t> bytes_skipped{0};
  std::atomic<int> files_total{0};
  std::atomic<int> files_done{0};
  SharedString current_file;
  SharedString send_message;
  std::chrono::steady_clock::time_point send_started;
  // smoothed transfer speed for the ETA
  std::mutex speed_mutex;
  double speed_bps = 0;
  uint64_t speed_last_bytes = 0;
  std::chrono::steady_clock::time_point speed_last_time;

  SharedString logs_message;
  std::atomic<bool> logs_ok{false};

  ~ConsoleWork() {
    cancel = true;
    if (worker.joinable()) {
      worker.join();
    }
  }

  template <typename F>
  bool run(F&& job) {
    if (busy) {
      return false;
    }
    if (worker.joinable()) {
      worker.join();
    }
    busy = true;
    cancel = false;
    worker = std::thread([this, job = std::forward<F>(job)]() mutable {
      job();
      busy = false;
    });
    return true;
  }
};

bool has_game_data(FtpClient& ftp, const std::string& data_dir, const std::string& game) {
  std::vector<FtpEntry> entries;
  const std::string iso = data_dir + "/out/" + game + "/iso";
  bool has_game = false;
  if (ftp.list(iso, entries)) {
    bool kernel = false, game_cgo = false;
    for (auto& e : entries) {
      kernel |= e.name == "KERNEL.CGO";
      game_cgo |= e.name == "GAME.CGO";
    }
    has_game = kernel && game_cgo;
  }
  return has_game;
}

bool check_console(FtpClient& ftp, ConsoleWork& w, const std::string& game) {
  const bool has_game = has_game_data(ftp, console_data_dir(game), game);
  w.console_has_game = has_game;
  return has_game;
}

std::string server_label(const std::string& welcome) {
  std::string first = welcome.substr(0, welcome.find('\n'));
  if (first.size() > 60) {
    first = first.substr(0, 57) + "...";
  }
  return first;
}

void job_connect(ConsoleWork& w, std::string ip, int port, std::string game) {
  w.conn = ConnState::Connecting;
  w.conn_message.set("Connecting to " + ip + ":" + std::to_string(port) + "...");
  g_log.add("Connecting to " + ip + ":" + std::to_string(port));
  FtpClient ftp;
  if (!ftp.connect(ip, port)) {
    w.conn = ConnState::Failed;
    w.conn_message.set(ftp.error());
    g_log.add(ftp.error(), LogLevel::Error);
    return;
  }
  w.server_name.set(server_label(ftp.welcome()));
  g_log.add("Connected: " + ftp.welcome(), LogLevel::Good);
  if (!ftp.dir_exists("/data")) {
    w.conn = ConnState::Failed;
    w.conn_message.set(
        "Connected, but the console has no /data folder. Is this a PS4 with a homebrew enabler?");
    g_log.add(w.conn_message.get(), LogLevel::Warn);
    return;
  }
  const bool has = check_console(ftp, w, game);
  w.conn = ConnState::Connected;
  const std::string title = game_title(game);
  // the first release kept Jak 1 in /data/opengoal/data; the launcher moves it when it starts
  const bool old_place =
      !has && game == "jak1" && has_game_data(ftp, std::string(kConsoleRoot) + "/data", game);
  w.conn_message.set(
      has ? title + " is already on it. Sending again only fills in what's missing or changed."
      : old_place ? title +
                        " is on it in the old folder. Start the new version on your PS4 once "
                        "to move it, then check again. There's no need to send it."
                  : "It doesn't have " + title + " yet.");
  g_log.add(w.conn_message.get());
}

void job_send(ConsoleWork& w,
              fs::path data_dir,
              std::string ip,
              int port,
              std::string game,
              bool everything,
              bool skip_existing) {
  w.send = SendState::Scanning;
  w.bytes_done = 0;
  w.bytes_skipped = 0;
  w.files_done = 0;
  w.send_message.set("Looking at the game data...");
  w.current_file.set("");
  uint64_t total = 0;
  auto files = scan_data(data_dir, game, everything, &total);
  w.bytes_total = total;
  w.files_total = (int)files.size();
  g_log.add("Sending " + std::to_string(files.size()) + " files (" + format_bytes((double)total) +
            ") to " + ip);
  if (files.empty()) {
    w.send = SendState::Failed;
    w.send_message.set("There's no game data to send. Make it in step 1 first.");
    return;
  }

  FtpClient ftp;
  w.send_message.set("Connecting...");
  if (!ftp.connect(ip, port)) {
    w.send = SendState::Failed;
    w.conn = ConnState::Failed;
    w.conn_message.set(ftp.error());
    w.send_message.set(ftp.error());
    g_log.add(ftp.error(), LogLevel::Error);
    return;
  }
  w.conn = ConnState::Connected;
  w.server_name.set(server_label(ftp.welcome()));

  const std::string remote_root = console_data_dir(game);
  std::set<std::string> made_dirs;
  std::unordered_map<std::string, std::unordered_map<std::string, uint64_t>> remote_sizes;

  w.send = SendState::Sending;
  w.send_started = std::chrono::steady_clock::now();
  {
    std::lock_guard<std::mutex> lock(w.speed_mutex);
    w.speed_bps = 0;
    w.speed_last_bytes = 0;
    w.speed_last_time = w.send_started;
  }
  w.send_message.set("");
  int sent = 0, skipped = 0;
  uint64_t base_done = 0;

  for (auto& f : files) {
    if (w.cancel) {
      break;
    }
    const auto slash = f.rel.rfind('/');
    const std::string rel_dir = slash == std::string::npos ? "" : f.rel.substr(0, slash);
    const std::string name = slash == std::string::npos ? f.rel : f.rel.substr(slash + 1);
    const std::string remote_dir = rel_dir.empty() ? remote_root : remote_root + "/" + rel_dir;
    const std::string remote_path = remote_dir + "/" + name;
    w.current_file.set(f.rel);

    if (!made_dirs.count(remote_dir)) {
      if (skip_existing) {
        std::vector<FtpEntry> entries;
        auto& sizes = remote_sizes[remote_dir];
        if (ftp.list(remote_dir, entries)) {
          for (auto& e : entries) {
            if (!e.is_dir) {
              sizes[e.name] = e.size;
            }
          }
        }
      }
      if (!ftp.make_dirs(remote_dir)) {
        w.send = SendState::Failed;
        w.send_message.set(ftp.error());
        g_log.add(ftp.error(), LogLevel::Error);
        return;
      }
      made_dirs.insert(remote_dir);
    }

    if (skip_existing) {
      auto& sizes = remote_sizes[remote_dir];
      auto it = sizes.find(name);
      if (it != sizes.end() && it->second == f.size) {
        skipped++;
        base_done += f.size;
        w.bytes_skipped += f.size;
        w.bytes_done = base_done;
        w.files_done++;
        continue;
      }
    }

    // A dropped connection (the console went to rest mode, Wi-Fi hiccup) gets a few retries.
    bool ok = false;
    for (int attempt = 0; attempt < 3 && !ok && !w.cancel; attempt++) {
      if (attempt > 0) {
        g_log.add("Retrying " + f.rel + "...", LogLevel::Warn);
        std::this_thread::sleep_for(std::chrono::seconds(2));
        if (!ftp.connected() && !ftp.connect(ip, port)) {
          continue;
        }
      }
      ok = ftp.upload(f.local, remote_path, [&](uint64_t done) {
        w.bytes_done = base_done + done;
        return !w.cancel.load();
      });
      if (!ok) {
        g_log.add(ftp.error(), LogLevel::Warn);
      }
    }
    if (w.cancel) {
      break;
    }
    if (!ok) {
      w.send = SendState::Failed;
      w.send_message.set("Couldn't send " + f.rel + ". " + ftp.error());
      g_log.add(w.send_message.get(), LogLevel::Error);
      return;
    }
    sent++;
    base_done += f.size;
    w.bytes_done = base_done;
    w.files_done++;
  }

  if (w.cancel) {
    w.send = SendState::Cancelled;
    w.send_message.set("Stopped. Sending again picks up where it left off.");
    g_log.add("Sending cancelled.", LogLevel::Warn);
    return;
  }
  if (check_console(ftp, w, game)) {
    w.conn_message.set(game_title(game) + " is on it.");
  }
  w.send = SendState::Done;
  const double secs =
      std::chrono::duration<double>(std::chrono::steady_clock::now() - w.send_started).count();
  char buf[256];
  snprintf(buf, sizeof(buf), "Sent %d files in %s%s.", sent, format_duration(secs).c_str(),
           skipped ? (", " + std::to_string(skipped) + " were already there").c_str() : "");
  w.send_message.set(buf);
  g_log.add(buf, LogLevel::Good);
}

void job_get_logs(ConsoleWork& w, std::string ip, int port, fs::path out_root) {
  w.logs_ok = false;
  w.logs_message.set("Fetching logs...");
  FtpClient ftp;
  if (!ftp.connect(ip, port)) {
    w.logs_message.set(ftp.error());
    g_log.add(ftp.error(), LogLevel::Error);
    return;
  }
  char stamp[64];
  const std::time_t now = std::time(nullptr);
  std::strftime(stamp, sizeof(stamp), "%Y-%m-%d_%H-%M-%S", std::localtime(&now));
  const fs::path out = out_root / stamp;
  std::error_code ec;
  fs::create_directories(out, ec);

  int count = 0;
  auto fetch_dir = [&](const std::string& remote_dir, const fs::path& local_dir) {
    std::vector<FtpEntry> entries;
    if (!ftp.list(remote_dir, entries)) {
      return;
    }
    for (auto& e : entries) {
      if (e.is_dir) {
        continue;
      }
      const std::string n = e.name;
      const bool interesting = n.find(".log") != std::string::npos ||
                               n.find(".txt") != std::string::npos ||
                               n.find("crash") != std::string::npos;
      if (!interesting) {
        continue;
      }
      fs::create_directories(local_dir, ec);
      if (ftp.download(remote_dir + "/" + n, local_dir / utf8_to_path(n), nullptr)) {
        count++;
        g_log.add("Got " + remote_dir + "/" + n);
      }
    }
  };
  fetch_dir(kConsoleRoot, out);
  fetch_dir(std::string(kConsoleRoot) + "/diag", out / "diag");
  fetch_dir(std::string(kConsoleRoot) + "/user/jak1/log", out / "log");
  fetch_dir(std::string(kConsoleRoot) + "/data/log", out / "log");
  for (const auto& g : kGames) {
    fetch_dir(console_data_dir(g.name) + "/log", out / "log");
  }

  if (count == 0) {
    w.logs_message.set("The console has no logs yet. Run the game once first.");
    fs::remove(out, ec);
    return;
  }
  w.logs_ok = true;
  w.logs_message.set("Saved " + std::to_string(count) + " log files to " + path_to_utf8(out));
  g_log.add(w.logs_message.get(), LogLevel::Good);
  const std::string url = "file:///" + path_to_utf8(out);
  SDL_OpenURL(url.c_str());
}

// ---------------------------------------------------------------------------------------------
// UI helpers
// ---------------------------------------------------------------------------------------------

struct Fonts {
  ImFont* regular = nullptr;
  ImFont* bold = nullptr;
};
Fonts g_fonts;

void load_fonts(const fs::path& data_dir) {
  ImGuiIO& io = ImGui::GetIO();
  std::vector<std::pair<fs::path, fs::path>> candidates = {
#ifdef _WIN32
      {"C:/Windows/Fonts/segoeui.ttf", "C:/Windows/Fonts/seguisb.ttf"},
#endif
      {"/usr/share/fonts/truetype/inter/Inter-Regular.ttf",
       "/usr/share/fonts/truetype/inter/Inter-SemiBold.ttf"},
      {"/usr/share/fonts/truetype/noto/NotoSans-Regular.ttf",
       "/usr/share/fonts/truetype/noto/NotoSans-SemiBold.ttf"},
      {"/usr/share/fonts/truetype/dejavu/DejaVuSans.ttf",
       "/usr/share/fonts/truetype/dejavu/DejaVuSans-Bold.ttf"},
      {data_dir / "game/assets/fonts/NotoSansJP-Medium.ttf",
       data_dir / "game/assets/fonts/NotoSansJP-Medium.ttf"},
  };
  std::error_code ec;
  for (auto& [reg, bold] : candidates) {
    if (fs::exists(reg, ec)) {
      g_fonts.regular = io.Fonts->AddFontFromFileTTF(path_to_utf8(reg).c_str(), 17.f);
      if (g_fonts.regular) {
        g_fonts.bold = fs::exists(bold, ec)
                           ? io.Fonts->AddFontFromFileTTF(path_to_utf8(bold).c_str(), 17.f)
                           : g_fonts.regular;
        if (!g_fonts.bold) {
          g_fonts.bold = g_fonts.regular;
        }
        return;
      }
    }
  }
  g_fonts.regular = io.Fonts->AddFontDefault();
  g_fonts.bold = g_fonts.regular;
}

void apply_theme(float scale) {
  ImGuiStyle& s = ImGui::GetStyle();
  s = ImGuiStyle();
  s.WindowPadding = ImVec2(0, 0);
  s.WindowRounding = 0;
  s.ChildRounding = 12;
  s.FrameRounding = 8;
  s.PopupRounding = 8;
  s.GrabRounding = 8;
  s.ScrollbarRounding = 8;
  s.FramePadding = ImVec2(12, 8);
  s.ItemSpacing = ImVec2(10, 10);
  s.ItemInnerSpacing = ImVec2(8, 6);
  s.ChildBorderSize = 1;
  s.FrameBorderSize = 0;
  s.WindowBorderSize = 0;
  s.ScrollbarSize = 12;
  s.ScaleAllSizes(scale);
  s.FontScaleDpi = scale;

  ImVec4* c = s.Colors;
  c[ImGuiCol_Text] = kText;
  c[ImGuiCol_TextDisabled] = kTextDim;
  c[ImGuiCol_WindowBg] = kBg;
  c[ImGuiCol_ChildBg] = kCard;
  c[ImGuiCol_PopupBg] = kCard;
  c[ImGuiCol_Border] = kCardBorder;
  c[ImGuiCol_FrameBg] = kField;
  c[ImGuiCol_FrameBgHovered] = rgb(40, 48, 62);
  c[ImGuiCol_FrameBgActive] = rgb(46, 55, 71);
  c[ImGuiCol_Button] = rgb(44, 53, 68);
  c[ImGuiCol_ButtonHovered] = rgb(56, 67, 85);
  c[ImGuiCol_ButtonActive] = rgb(66, 78, 98);
  c[ImGuiCol_CheckMark] = kAccent;
  c[ImGuiCol_SliderGrab] = kAccent;
  c[ImGuiCol_SliderGrabActive] = kAccentActive;
  c[ImGuiCol_Header] = rgb(44, 53, 68);
  c[ImGuiCol_HeaderHovered] = rgb(56, 67, 85);
  c[ImGuiCol_HeaderActive] = rgb(66, 78, 98);
  c[ImGuiCol_PlotHistogram] = kAccent;
  c[ImGuiCol_ScrollbarBg] = ImVec4(0, 0, 0, 0);
  c[ImGuiCol_ScrollbarGrab] = rgb(56, 67, 85);
  c[ImGuiCol_ScrollbarGrabHovered] = rgb(70, 82, 102);
  c[ImGuiCol_ScrollbarGrabActive] = rgb(80, 94, 116);
  c[ImGuiCol_TextSelectedBg] = rgb(255, 145, 46, 0.35f);
  c[ImGuiCol_NavCursor] = kAccent;
  c[ImGuiCol_Separator] = kCardBorder;
}

bool accent_button(const char* label, const ImVec2& size = ImVec2(0, 0), bool enabled = true) {
  ImGui::BeginDisabled(!enabled);
  ImGui::PushStyleColor(ImGuiCol_Button, kAccent);
  ImGui::PushStyleColor(ImGuiCol_ButtonHovered, kAccentHover);
  ImGui::PushStyleColor(ImGuiCol_ButtonActive, kAccentActive);
  ImGui::PushStyleColor(ImGuiCol_Text, rgb(24, 16, 8));
  ImGui::PushFont(g_fonts.bold, 0.f);
  const bool pressed = ImGui::Button(label, size);
  ImGui::PopFont();
  ImGui::PopStyleColor(4);
  ImGui::EndDisabled();
  return pressed;
}

bool plain_button(const char* label, const ImVec2& size = ImVec2(0, 0), bool enabled = true) {
  ImGui::BeginDisabled(!enabled);
  const bool pressed = ImGui::Button(label, size);
  ImGui::EndDisabled();
  return pressed;
}

// One choice of a row of them; the chosen one is on.
bool segment_button(const char* label, bool on, float width) {
  ImGui::PushStyleColor(ImGuiCol_Button, on ? col(kAccent, 0.2f) : col(kField));
  ImGui::PushStyleColor(ImGuiCol_ButtonHovered, on ? col(kAccent, 0.28f) : col(rgb(40, 48, 62)));
  ImGui::PushStyleColor(ImGuiCol_Text, on ? kAccent : kTextDim);
  ImGui::PushStyleVar(ImGuiStyleVar_FrameBorderSize, on ? 1.f : 0.f);
  ImGui::PushStyleColor(ImGuiCol_Border, kAccent);
  ImGui::PushFont(on ? g_fonts.bold : g_fonts.regular, 0.f);
  const bool pressed = ImGui::Button(label, ImVec2(width, 0));
  ImGui::PopFont();
  ImGui::PopStyleColor(4);
  ImGui::PopStyleVar();
  return pressed;
}

// A rounded status pill, right aligned on the current line.
void status_chip(const char* text, const ImVec4& color, float right_edge) {
  const ImGuiStyle& st = ImGui::GetStyle();
  const ImVec2 ts = ImGui::CalcTextSize(text);
  const float pad_x = 10 * st.FontScaleDpi, pad_y = 4 * st.FontScaleDpi;
  const float dot = 7 * st.FontScaleDpi;
  const float w = ts.x + pad_x * 2 + dot + 6 * st.FontScaleDpi;
  const float h = ts.y + pad_y * 2;
  const ImVec2 p(right_edge - w, ImGui::GetCursorScreenPos().y);
  ImDrawList* dl = ImGui::GetWindowDrawList();
  dl->AddRectFilled(p, ImVec2(p.x + w, p.y + h), col(color, 0.14f), h * 0.5f);
  dl->AddRect(p, ImVec2(p.x + w, p.y + h), col(color, 0.45f), h * 0.5f);
  dl->AddCircleFilled(ImVec2(p.x + pad_x + dot * 0.5f, p.y + h * 0.5f), dot * 0.5f, col(color));
  dl->AddText(ImVec2(p.x + pad_x + dot + 6 * st.FontScaleDpi, p.y + pad_y), col(color), text);
}

// A slim progress bar with rounded ends. indeterminate shows a moving stripe.
void progress_bar(float fraction, float height, const ImVec4& color, bool indeterminate = false) {
  const ImVec2 p = ImGui::GetCursorScreenPos();
  const float w = ImGui::GetContentRegionAvail().x;
  ImDrawList* dl = ImGui::GetWindowDrawList();
  const float r = height * 0.5f;
  dl->AddRectFilled(p, ImVec2(p.x + w, p.y + height), col(kField), r);
  if (indeterminate) {
    const float t = (float)fmod(ImGui::GetTime() * 0.6, 1.0);
    const float seg = w * 0.25f;
    const float x0 = p.x + (w + seg) * t - seg;
    dl->PushClipRect(p, ImVec2(p.x + w, p.y + height), true);
    dl->AddRectFilled(ImVec2(x0, p.y), ImVec2(x0 + seg, p.y + height), col(color), r);
    dl->PopClipRect();
  } else {
    fraction = std::clamp(fraction, 0.f, 1.f);
    if (fraction > 0) {
      const float fw = std::max(height, w * fraction);
      dl->AddRectFilledMultiColor(ImVec2(p.x, p.y), ImVec2(p.x + fw, p.y + height),
                                  col(color, 0.75f), col(color), col(color), col(color, 0.75f));
      // round the ends by masking with the background color at the corners
      dl->AddRect(ImVec2(p.x - 1, p.y - 1), ImVec2(p.x + w + 1, p.y + height + 1), col(kCard),
                  r + 1, 0, 2.f);
    }
  }
  ImGui::Dummy(ImVec2(w, height));
}

// Draws the step number badge (or a check mark when done) and the card title.
void card_header(int number,
                 const char* title,
                 const char* subtitle,
                 bool done,
                 bool active,
                 const char* chip,
                 const ImVec4& chip_color) {
  const float sc = ImGui::GetStyle().FontScaleDpi;
  ImDrawList* dl = ImGui::GetWindowDrawList();
  const ImVec2 p = ImGui::GetCursorScreenPos();
  const float radius = 17 * sc;
  const ImVec2 center(p.x + radius, p.y + radius);
  if (done) {
    dl->AddCircleFilled(center, radius, col(kGreen));
    const float s = radius * 0.45f;
    const ImVec2 pts[3] = {ImVec2(center.x - s, center.y + 0.05f * s),
                           ImVec2(center.x - 0.25f * s, center.y + 0.75f * s),
                           ImVec2(center.x + s, center.y - 0.65f * s)};
    dl->AddPolyline(pts, 3, col(kBg), 0, 3.0f * sc);
  } else {
    dl->AddCircleFilled(center, radius, active ? col(kAccent, 0.18f) : col(kField));
    dl->AddCircle(center, radius, active ? col(kAccent) : col(kCardBorder), 0, 2.f * sc);
    char num[8];
    snprintf(num, sizeof(num), "%d", number);
    ImGui::PushFont(g_fonts.bold, 0.f);
    const ImVec2 ts = ImGui::CalcTextSize(num);
    dl->AddText(ImVec2(center.x - ts.x * 0.5f, center.y - ts.y * 0.5f),
                active ? col(kAccent) : col(kTextDim), num);
    ImGui::PopFont();
  }
  const float text_x = p.x + radius * 2 + 14 * sc;
  ImGui::SetCursorScreenPos(ImVec2(text_x, p.y - 2 * sc));
  ImGui::PushFont(g_fonts.bold, ImGui::GetStyle().FontSizeBase * 1.2f);
  ImGui::TextUnformatted(title);
  ImGui::PopFont();
  ImGui::SetCursorScreenPos(ImVec2(text_x, ImGui::GetCursorScreenPos().y - 8 * sc));
  const float right =
      ImGui::GetWindowPos().x + ImGui::GetWindowWidth() - ImGui::GetStyle().WindowPadding.x;
  // keep the subtitle clear of the status chip on the right
  const float chip_w = ImGui::CalcTextSize(chip).x + 50 * sc;
  ImGui::PushStyleColor(ImGuiCol_Text, kTextDim);
  ImGui::PushTextWrapPos(right - chip_w - ImGui::GetWindowPos().x - 16 * sc);
  ImGui::TextUnformatted(subtitle);
  ImGui::PopTextWrapPos();
  ImGui::PopStyleColor();
  const ImVec2 after = ImGui::GetCursorScreenPos();
  ImGui::SetCursorScreenPos(ImVec2(p.x, p.y + 6 * sc));
  status_chip(chip, chip_color, right);
  ImGui::SetCursorScreenPos(ImVec2(p.x, std::max(after.y, p.y + radius * 2) + 8 * sc));
}

// A card is a child window with padding; it grows to fit its contents.
bool begin_card(const char* id, bool enabled) {
  const float sc = ImGui::GetStyle().FontScaleDpi;
  ImGui::PushStyleVar(ImGuiStyleVar_WindowPadding, ImVec2(22 * sc, 18 * sc));
  ImGui::PushStyleColor(ImGuiCol_Border, enabled ? kCardBorder : rgb(33, 39, 50));
  const bool open = ImGui::BeginChild(id, ImVec2(0, 0),
                                      ImGuiChildFlags_Borders | ImGuiChildFlags_AutoResizeY |
                                          ImGuiChildFlags_AlwaysUseWindowPadding);
  if (!enabled) {
    ImGui::PushStyleVar(ImGuiStyleVar_Alpha, 0.55f);
  }
  return open;
}

void end_card(bool enabled) {
  if (!enabled) {
    ImGui::PopStyleVar();
  }
  ImGui::EndChild();
  ImGui::PopStyleColor();
  ImGui::PopStyleVar();
}

void hint(const char* text) {
  ImGui::PushStyleColor(ImGuiCol_Text, kTextDim);
  ImGui::PushTextWrapPos(0.f);
  ImGui::TextUnformatted(text);
  ImGui::PopTextWrapPos();
  ImGui::PopStyleColor();
}

void colored_wrapped(const ImVec4& c, const std::string& text) {
  ImGui::PushStyleColor(ImGuiCol_Text, c);
  ImGui::PushTextWrapPos(0.f);
  ImGui::TextUnformatted(text.c_str());
  ImGui::PopTextWrapPos();
  ImGui::PopStyleColor();
}

// Loads a PNG into a GL texture for the header logo.
struct Texture {
  ImTextureID id = 0;
  int w = 0, h = 0;
};

Texture load_texture(const fs::path& path) {
  Texture t;
  int n = 0;
  FILE* f = nullptr;
#ifdef _WIN32
  f = _wfopen(path.wstring().c_str(), L"rb");
#else
  f = fopen(path.string().c_str(), "rb");
#endif
  if (!f) {
    return t;
  }
  unsigned char* pixels = stbi_load_from_file(f, &t.w, &t.h, &n, 4);
  fclose(f);
  if (!pixels) {
    return t;
  }
  // imgui's OpenGL backend loads GL itself; these are GL 1.1 entry points every driver exports
  using GenTex = void (*)(int, unsigned int*);
  using BindTex = void (*)(unsigned int, unsigned int);
  using TexParam = void (*)(unsigned int, unsigned int, int);
  using TexImage =
      void (*)(unsigned int, int, int, int, int, int, unsigned int, unsigned int, const void*);
  auto glGenTextures_ = (GenTex)SDL_GL_GetProcAddress("glGenTextures");
  auto glBindTexture_ = (BindTex)SDL_GL_GetProcAddress("glBindTexture");
  auto glTexParameteri_ = (TexParam)SDL_GL_GetProcAddress("glTexParameteri");
  auto glTexImage2D_ = (TexImage)SDL_GL_GetProcAddress("glTexImage2D");
  if (glGenTextures_ && glBindTexture_ && glTexParameteri_ && glTexImage2D_) {
    unsigned int tex = 0;
    glGenTextures_(1, &tex);
    glBindTexture_(0x0DE1 /*GL_TEXTURE_2D*/, tex);
    glTexParameteri_(0x0DE1, 0x2801 /*MIN_FILTER*/, 0x2601 /*LINEAR*/);
    glTexParameteri_(0x0DE1, 0x2800 /*MAG_FILTER*/, 0x2601);
    glTexImage2D_(0x0DE1, 0, 0x8058 /*RGBA8*/, t.w, t.h, 0, 0x1908 /*RGBA*/,
                  0x1401 /*UNSIGNED_BYTE*/, pixels);
    t.id = (ImTextureID)(intptr_t)tex;
  }
  stbi_image_free(pixels);
  return t;
}

void set_window_icon(SDL_Window* window, const fs::path& path) {
  int w, h, n;
  FILE* f = nullptr;
#ifdef _WIN32
  f = _wfopen(path.wstring().c_str(), L"rb");
#else
  f = fopen(path.string().c_str(), "rb");
#endif
  if (!f) {
    return;
  }
  unsigned char* pixels = stbi_load_from_file(f, &w, &h, &n, 4);
  fclose(f);
  if (!pixels) {
    return;
  }
  SDL_Surface* s = SDL_CreateSurfaceFrom(w, h, SDL_PIXELFORMAT_RGBA32, pixels, w * 4);
  if (s) {
    SDL_SetWindowIcon(window, s);
    SDL_DestroySurface(s);
  }
  stbi_image_free(pixels);
}

// ---------------------------------------------------------------------------------------------
// The app
// ---------------------------------------------------------------------------------------------

struct App {
  SDL_Window* window = nullptr;
  fs::path base_dir;
  fs::path data_dir;
  fs::path extractor;
  Settings settings;
  Settings saved_settings;

  Extraction extraction;
  ConsoleWork console;

  bool data_ready = false;
  double last_data_check = -100;
  uint64_t data_size = 0;
  int data_files = 0;
  bool data_size_dirty = true;

  std::mutex dialog_mutex;
  std::string dialog_result;
  bool dialog_has_result = false;

  bool show_details = false;
  uint64_t log_seen_version = 0;
  bool log_scroll_to_bottom = true;
  Texture logo;
  std::string ip_error;

  void init_paths() {
    const char* base = SDL_GetBasePath();
    base_dir = base ? utf8_to_path(base) : fs::current_path();
    data_dir = base_dir / "data";
#ifdef _WIN32
    extractor = base_dir / "extractor.exe";
#else
    extractor = base_dir / "extractor";
#endif
  }

  void refresh_data_state(bool force = false) {
    const double now = ImGui::GetTime();
    if (!force && now - last_data_check < 2.0) {
      return;
    }
    last_data_check = now;
    const bool ready = game_data_ready(data_dir, settings.game);
    if (ready != data_ready) {
      data_size_dirty = true;
    }
    data_ready = ready;
    if (data_ready && data_size_dirty) {
      uint64_t total = 0;
      data_files = (int)scan_data(data_dir, settings.game, settings.send_everything, &total).size();
      data_size = total;
      data_size_dirty = false;
    }
  }

  // The other game's progress and results don't apply to this one.
  void choose_game(const std::string& name) {
    settings.game = name;
    data_size_dirty = true;
    refresh_data_state(true);
    extraction.stage = ExtractStage::Idle;
    extraction.result.set("");
    console.send = SendState::Idle;
    console.send_message.set("");
    console.console_has_game = false;
    if (console.conn == ConnState::Connected) {
      connect();
    }
  }

  void connect() {
    console.run([this, ip = trim(settings.console_ip), port = settings.console_port,
                 game = settings.game]() { job_connect(console, ip, port, game); });
  }

  bool extracting() const {
    return extraction.runner.running() || extraction.copy_running ||
           extraction.stage == ExtractStage::CopyingDisc;
  }

  // Disc drives are looked for on a background thread (an empty drive can take a moment).
  std::mutex drives_mutex;
  std::vector<DiscDrive> drives;
  int drive_index = 0;
  std::thread drive_thread;
  std::atomic<bool> quitting{false};
  std::atomic<bool> drive_scan_now{true};

  void start_drive_scanner() {
    drive_thread = std::thread([this]() {
      int ticks = 0;
      while (!quitting) {
        if (drive_scan_now || ticks >= 30) {
          drive_scan_now = false;
          ticks = 0;
          auto found = find_disc_drives();
          std::lock_guard<std::mutex> lock(drives_mutex);
          drives = std::move(found);
        }
        std::this_thread::sleep_for(std::chrono::milliseconds(100));
        ticks++;
      }
    });
  }

  void stop_drive_scanner() {
    quitting = true;
    if (drive_thread.joinable()) {
      drive_thread.join();
    }
  }

  void begin_run() {
    extraction.compile_percent = 0;
    extraction.cancel_requested = false;
    extraction.result.set("");
    extraction.wrong_game.set("");
    extraction.last_line.set("Starting...");
    extraction.started = std::chrono::steady_clock::now();
  }

  bool check_extractor() {
    std::error_code ec;
    if (fs::exists(extractor, ec)) {
      return true;
    }
    extraction.result.set(path_to_utf8(extractor.filename()) +
                          " isn't next to this app. Keep the app in the OpenGOAL tools folder.");
    extraction.stage = ExtractStage::Failed;
    return false;
  }

  void launch_extractor(const fs::path& input, bool folder) {
    std::vector<std::string> args = {"-g", settings.game, "-e", "-d", "-c"};
    if (folder) {
      args.push_back("-f");
    }
    args.push_back(path_to_utf8(input));
    g_log.add("Running extractor on " + path_to_utf8(input));
    extraction.stage = ExtractStage::Extracting;
    if (!extraction.runner.start(extractor, args, base_dir,
                                 [this](const std::string& l) { extraction.on_line(l); })) {
      extraction.stage = ExtractStage::Failed;
      extraction.result.set(extraction.runner.error());
    }
  }

  void start_extract() {
    if (!check_extractor()) {
      return;
    }
    if (settings.source != Source::Image) {
      const bool from_console = settings.source == Source::Console;
      DiscDrive drive;
      if (from_console) {
        if (!ip_valid()) {
          extraction.result.set("Enter your PS4's IP address in step 2 first.");
          extraction.stage = ExtractStage::Failed;
          return;
        }
        drive.label = "the copy on the PS4";
      } else {
        std::lock_guard<std::mutex> lock(drives_mutex);
        if (drives.empty()) {
          extraction.result.set("Put the game disc in the drive first.");
          extraction.stage = ExtractStage::Failed;
          return;
        }
        drive = drives[std::clamp(drive_index, 0, (int)drives.size() - 1)];
      }
      begin_run();
      extraction.copy_dest = data_dir / "iso_data" / settings.game;
      extraction.copy_ok = false;
      extraction.copy_done = 0;
      extraction.copy_total = 0;
      extraction.copy_error.set("");
      extraction.stage = ExtractStage::CopyingDisc;
      extraction.last_line.set("Reading " + drive.label);
      g_log.add("Copying the disc from " + drive.label + " to " +
                path_to_utf8(extraction.copy_dest));
      if (extraction.copy_thread.joinable()) {
        extraction.copy_thread.join();
      }
      extraction.copy_running = true;
      extraction.copy_thread =
          std::thread([this, from_console, root = drive.root, ip = trim(settings.console_ip),
                       port = settings.console_port, game = settings.game]() {
            std::string err;
            extraction.copy_ok =
                from_console
                    ? copy_console_disc(ip, port, game, extraction.copy_dest, extraction.copy_done,
                                        extraction.copy_total, extraction.cancel_requested, err)
                    : copy_disc(root, extraction.copy_dest, extraction.copy_done,
                                extraction.copy_total, extraction.cancel_requested, err);
            extraction.copy_error.set(err);
            extraction.copy_running = false;
          });
      return;
    }
    std::error_code ec;
    const fs::path iso = utf8_to_path(trim(settings.iso_path));
    if (settings.iso_path.empty() || !fs::exists(iso, ec)) {
      extraction.result.set("Pick your game's .iso file first.");
      extraction.stage = ExtractStage::Failed;
      return;
    }
    begin_run();
    launch_extractor(iso, fs::is_directory(iso, ec));
  }

  void poll_extract() {
    const ExtractStage s = extraction.stage;
    if (s == ExtractStage::CopyingDisc) {
      if (extraction.copy_running) {
        return;
      }
      if (extraction.copy_thread.joinable()) {
        extraction.copy_thread.join();
      }
      if (extraction.cancel_requested) {
        extraction.stage = ExtractStage::Cancelled;
        extraction.result.set("Stopped.");
      } else if (!extraction.copy_ok) {
        extraction.stage = ExtractStage::Failed;
        extraction.result.set(extraction.copy_error.get());
        g_log.add(extraction.result.get(), LogLevel::Error);
      } else {
        g_log.add(
            "Copied " + format_bytes((double)extraction.copy_total.load()) + " from the disc.",
            LogLevel::Good);
        launch_extractor(extraction.copy_dest, true);
      }
      return;
    }
    const bool active = s == ExtractStage::Extracting || s == ExtractStage::Decompiling ||
                        s == ExtractStage::Compiling;
    const std::string wrong_game = extraction.wrong_game.get();
    if (active && !wrong_game.empty() && extraction.runner.running()) {
      extraction.runner.kill();
    }
    if (!active || extraction.runner.running()) {
      return;
    }
    const int code = extraction.runner.exit_code();
    data_size_dirty = true;
    refresh_data_state(true);
    if (extraction.cancel_requested) {
      extraction.stage = ExtractStage::Cancelled;
      extraction.result.set("Stopped.");
    } else if (!wrong_game.empty()) {
      extraction.stage = ExtractStage::Failed;
      extraction.result.set("This is a " + game_title(wrong_game) + " disc, not " +
                            game_title(settings.game) + ". Choose " + game_title(wrong_game) +
                            " at the top, then make the game data again.");
      g_log.add(extraction.result.get(), LogLevel::Error);
    } else if (code == 0 && data_ready) {
      extraction.stage = ExtractStage::Done;
      const double secs =
          std::chrono::duration<double>(std::chrono::steady_clock::now() - extraction.started)
              .count();
      extraction.result.set("Game data made in " + format_duration(secs) + ".");
      g_log.add(extraction.result.get(), LogLevel::Good);
    } else {
      extraction.stage = ExtractStage::Failed;
      extraction.result.set(code == 0 ? "The extractor finished but no game data was made. Open "
                                        "the details below for the reason."
                                      : extractor_error_text(code));
      g_log.add(extraction.result.get(), LogLevel::Error);
      show_details = true;
    }
  }

  void open_iso_dialog() {
    static const SDL_DialogFileFilter filters[] = {{"Disc images (*.iso)", "iso;ISO"},
                                                   {"All files", "*"}};
    SDL_ShowOpenFileDialog(
        [](void* userdata, const char* const* files, int) {
          App* app = (App*)userdata;
          if (files && files[0]) {
            std::lock_guard<std::mutex> lock(app->dialog_mutex);
            app->dialog_result = files[0];
            app->dialog_has_result = true;
          }
        },
        this, window, filters, 2, settings.iso_path.empty() ? nullptr : settings.iso_path.c_str(),
        false);
  }

  bool ip_valid() const {
    const std::string ip = trim(settings.console_ip);
    if (ip.empty()) {
      return false;
    }
    for (char c : ip) {
      if (!(isalnum((unsigned char)c) || c == '.' || c == '-' || c == ':')) {
        return false;
      }
    }
    return settings.console_port > 0 && settings.console_port < 65536;
  }

  // -------------------------------------------------------------------------------------------

  void draw_header(float width) {
    const float sc = ImGui::GetStyle().FontScaleDpi;
    const float h = 104 * sc;
    ImDrawList* dl = ImGui::GetWindowDrawList();
    const ImVec2 p = ImGui::GetCursorScreenPos();
    dl->AddRectFilledMultiColor(p, ImVec2(p.x + width, p.y + h), col(rgb(36, 26, 20)),
                                col(rgb(20, 28, 42)), col(rgb(16, 20, 28)), col(rgb(22, 19, 18)));
    dl->AddLine(ImVec2(p.x, p.y + h - 1), ImVec2(p.x + width, p.y + h - 1), col(kCardBorder));
    // soft orange glow behind the logo
    const ImVec2 logo_c(p.x + 28 * sc + 28 * sc, p.y + h * 0.5f);
    for (int i = 6; i > 0; i--) {
      dl->AddCircleFilled(logo_c, 22 * sc + i * 6 * sc, col(kAccent, 0.018f * (7 - i)));
    }
    const float logo_size = 56 * sc;
    const ImVec2 lp(p.x + 28 * sc, p.y + (h - logo_size) * 0.5f);
    if (logo.id) {
      dl->AddImageRounded(logo.id, lp, ImVec2(lp.x + logo_size, lp.y + logo_size), ImVec2(0, 0),
                          ImVec2(1, 1), IM_COL32_WHITE, 12 * sc);
    } else {
      dl->AddCircleFilled(logo_c, logo_size * 0.5f, col(kAccent));
    }
    const float tx = lp.x + logo_size + 18 * sc;
    ImGui::PushFont(g_fonts.bold, ImGui::GetStyle().FontSizeBase * 1.6f);
    const float title_h = ImGui::GetFontSize();
    dl->AddText(ImVec2(tx, p.y + h * 0.5f - title_h + 2 * sc), col(kText), "OpenGOAL");
    const float og_w = ImGui::CalcTextSize("OpenGOAL ").x;
    dl->AddText(ImVec2(tx + og_w, p.y + h * 0.5f - title_h + 2 * sc), col(kAccent),
                "Console Setup");
    ImGui::PopFont();
    dl->AddText(ImVec2(tx, p.y + h * 0.5f + 6 * sc), col(kTextDim),
                "Put the Jak games from your own discs onto your PS4.");
    ImGui::Dummy(ImVec2(width, h));
  }

  void draw_game_choice() {
    const float sc = ImGui::GetStyle().FontScaleDpi;
    ImGui::BeginDisabled(extracting() || console.busy);
    ImGui::AlignTextToFramePadding();
    ImGui::TextUnformatted("Game");
    for (const auto& g : kGames) {
      ImGui::SameLine(0, (&g == kGames ? 14 : 4) * sc);
      if (segment_button(g.title, settings.game == g.name, 170 * sc) && settings.game != g.name) {
        choose_game(g.name);
      }
    }
    ImGui::EndDisabled();
    if (settings.game != "jak1") {
      hint(("(DEV IN PROGRESS) " + game_title(settings.game) + " may not start on the PS4 yet.")
               .c_str());
    }
  }

  void draw_step_disc() {
    const ExtractStage st = extraction.stage;
    const bool running = extracting();
    const bool done = data_ready && !running;
    const char* chip = running ? "Working" : done ? "Ready" : "Not made yet";
    const ImVec4 chip_c = running ? kBlue : done ? kGreen : kTextDim;

    begin_card("##disc", true);
    const std::string title = game_title(settings.game);
    card_header(1, "Make the game data",
                ("Use your " + title + " disc or a disc image of it, to build the game on this PC.")
                    .c_str(),
                done, !done, chip, chip_c);
    const float sc = ImGui::GetStyle().FontScaleDpi;

    ImGui::BeginDisabled(running);
    {
      struct Choice {
        Source source;
        const char* label;
      };
      for (const auto& c :
           {Choice{Source::Image, "Disc image (.iso)"}, Choice{Source::Drive, "Disc drive"},
            Choice{Source::Console, "Copied on the PS4"}}) {
        if (c.source != Source::Image) {
          ImGui::SameLine(0, 4 * sc);
        }
        if (segment_button(c.label, settings.source == c.source, 170 * sc)) {
          settings.source = c.source;
          drive_scan_now = c.source == Source::Drive;
        }
      }
    }
    const float browse_w = 110 * sc;
    const float make_w = 170 * sc;
    bool have_source = false;
    if (settings.source == Source::Console) {
      have_source = ip_valid();
      std::string from = have_source ? "The disc copied on the PS4 at " + trim(settings.console_ip)
                                     : "Enter your PS4's IP address in step 2 first";
      ImGui::SetNextItemWidth(ImGui::GetContentRegionAvail().x - make_w -
                              ImGui::GetStyle().ItemSpacing.x);
      ImGui::InputText("##console_disc", &from, ImGuiInputTextFlags_ReadOnly);
    } else if (settings.source == Source::Drive) {
      std::vector<DiscDrive> list;
      {
        std::lock_guard<std::mutex> lock(drives_mutex);
        list = drives;
      }
      drive_index = std::clamp(drive_index, 0, std::max(0, (int)list.size() - 1));
      have_source = !list.empty();
      ImGui::SetNextItemWidth(ImGui::GetContentRegionAvail().x - browse_w - make_w -
                              ImGui::GetStyle().ItemSpacing.x * 2);
      const char* preview = list.empty() ? "No game disc found. Put it in the drive."
                                         : list[drive_index].label.c_str();
      if (ImGui::BeginCombo("##drive", preview)) {
        for (int i = 0; i < (int)list.size(); i++) {
          if (ImGui::Selectable(list[i].label.c_str(), i == drive_index)) {
            drive_index = i;
          }
        }
        ImGui::EndCombo();
      }
      ImGui::SameLine();
      if (ImGui::Button("Look again", ImVec2(browse_w, 0))) {
        drive_scan_now = true;
      }
    } else {
      have_source = !trim(settings.iso_path).empty();
      ImGui::SetNextItemWidth(ImGui::GetContentRegionAvail().x - browse_w - make_w -
                              ImGui::GetStyle().ItemSpacing.x * 2);
      ImGui::InputTextWithHint("##iso", "Drop your .iso here, or browse for it",
                               &settings.iso_path);
      ImGui::SameLine();
      if (ImGui::Button("Browse...", ImVec2(browse_w, 0))) {
        open_iso_dialog();
      }
    }
    ImGui::EndDisabled();
    ImGui::SameLine();
    if (running) {
      if (plain_button("Stop", ImVec2(make_w, 0))) {
        extraction.cancel_requested = true;
        extraction.runner.kill();
      }
    } else if (accent_button(done ? "Make it again" : "Make game data", ImVec2(make_w, 0),
                             have_source)) {
      start_extract();
    }

    if (running) {
      ImGui::Spacing();
      const double secs =
          std::chrono::duration<double>(std::chrono::steady_clock::now() - extraction.started)
              .count();
      const float frac = extraction.progress();
      ImGui::PushFont(g_fonts.bold, 0.f);
      ImGui::TextUnformatted(extract_stage_name(st));
      ImGui::PopFont();
      ImGui::SameLine();
      ImGui::PushStyleColor(ImGuiCol_Text, kTextDim);
      if (st == ExtractStage::CopyingDisc) {
        ImGui::Text("%s of %s  -  %s", format_bytes((double)extraction.copy_done.load()).c_str(),
                    format_bytes((double)extraction.copy_total.load()).c_str(),
                    format_duration(secs).c_str());
      } else if (st == ExtractStage::Compiling) {
        ImGui::Text("%d%%  -  %s", (int)(frac * 100), format_duration(secs).c_str());
      } else {
        ImGui::Text("%s", format_duration(secs).c_str());
      }
      ImGui::PopStyleColor();
      progress_bar(frac, 8 * sc, kBlue,
                   st != ExtractStage::Compiling && st != ExtractStage::CopyingDisc);
      ImGui::PushStyleColor(ImGuiCol_Text, kTextDim);
      std::string line = extraction.last_line.get();
      if (line.size() > 120) {
        line = line.substr(0, 117) + "...";
      }
      ImGui::TextUnformatted(line.c_str());
      ImGui::PopStyleColor();
    } else if (st == ExtractStage::Failed || st == ExtractStage::Cancelled) {
      colored_wrapped(st == ExtractStage::Failed ? kRed : kYellow, extraction.result.get());
    } else if (done) {
      std::string msg = st == ExtractStage::Done ? extraction.result.get() + " " : "";
      msg += "Found game data in " + path_to_utf8(data_dir) + ".";
      colored_wrapped(kGreen, msg);
    } else {
      hint(
          settings.source == Source::Console
              ? "For a PC without a disc drive. On your PS4, choose the game in the launcher, "
                "press "
                "Triangle and copy the disc. This gets that copy over FTP and builds the game."
          : settings.source == Source::Drive
              ? "The disc is copied to this PC first (a few minutes), then built. Building takes "
                "around 10 to 30 minutes the first time, depending on your PC."
              : "This runs the extractor next to this app. The first time takes around 10 to 30 "
                "minutes depending on your PC. Only use a disc image you made from your own copy.");
    }
    end_card(true);
  }

  void draw_step_console() {
    const ConnState cs = console.conn;
    const bool busy = console.busy;
    const char* chip = cs == ConnState::Connected    ? "Connected"
                       : cs == ConnState::Connecting ? "Connecting"
                       : cs == ConnState::Failed     ? "Can't connect"
                                                     : "Not connected";
    const ImVec4 chip_c = cs == ConnState::Connected    ? kGreen
                          : cs == ConnState::Connecting ? kBlue
                          : cs == ConnState::Failed     ? kRed
                                                        : kTextDim;
    begin_card("##console", true);
    card_header(2, "Connect to your PS4",
                "Turn on your homebrew enabler's FTP server and enter the address it shows.",
                cs == ConnState::Connected, data_ready && cs != ConnState::Connected, chip, chip_c);
    const float sc = ImGui::GetStyle().FontScaleDpi;

    ImGui::BeginDisabled(busy);
    ImGui::AlignTextToFramePadding();
    ImGui::TextUnformatted("IP address");
    ImGui::SameLine();
    ImGui::SetNextItemWidth(200 * sc);
    const bool enter_ip = ImGui::InputTextWithHint(
        "##ip", "192.168.1.50", &settings.console_ip,
        ImGuiInputTextFlags_EnterReturnsTrue | ImGuiInputTextFlags_CharsNoBlank);
    ImGui::SameLine(0, 18 * sc);
    ImGui::AlignTextToFramePadding();
    ImGui::TextUnformatted("Port");
    ImGui::SameLine();
    ImGui::SetNextItemWidth(90 * sc);
    ImGui::InputInt("##port", &settings.console_port, 0, 0);
    settings.console_port = std::clamp(settings.console_port, 1, 65535);
    ImGui::SameLine(0, 18 * sc);
    const bool connect_clicked =
        accent_button(cs == ConnState::Connected ? "Check again" : "Connect",
                      ImVec2(ImGui::GetContentRegionAvail().x, 0), ip_valid());
    ImGui::EndDisabled();
    if ((connect_clicked || (enter_ip && ip_valid())) && !busy) {
      connect();
    }

    const std::string msg = console.conn_message.get();
    if (cs == ConnState::Connecting) {
      ImGui::Spacing();
      progress_bar(0, 4 * sc, kBlue, true);
    } else if (cs == ConnState::Connected) {
      const std::string name = console.server_name.get();
      colored_wrapped(kGreen, (name.empty() ? "" : name + ". ") + msg);
    } else if (cs == ConnState::Failed) {
      colored_wrapped(kRed, msg);
    } else {
      hint(
          "GoldHEN: Settings > Server > FTP Server on. It uses port 2121 and shows the IP "
          "address in its notification. You can also find the IP in Settings > Network > View "
          "Connection Status.");
    }
    end_card(true);
  }

  void draw_step_send() {
    const SendState ss = console.send;
    const bool sending = console.busy && (ss == SendState::Scanning || ss == SendState::Sending);
    const bool can_send = data_ready && ip_valid() && !console.busy && !extracting();
    const bool done = ss == SendState::Done;
    const char* chip = sending                    ? "Sending"
                       : done                     ? "Done"
                       : ss == SendState::Failed  ? "Stopped"
                       : console.console_has_game ? "On console"
                                                  : "Waiting";
    const ImVec4 chip_c = sending                    ? kBlue
                          : done                     ? kGreen
                          : ss == SendState::Failed  ? kRed
                          : console.console_has_game ? kGreen
                                                     : kTextDim;
    const bool enabled = data_ready;
    begin_card("##send", enabled);
    card_header(
        3, "Send it to the console",
        ("Copies the game data to " + console_data_dir(settings.game) + " on your PS4.").c_str(),
        done, data_ready && console.conn == ConnState::Connected && !done, chip, chip_c);
    const float sc = ImGui::GetStyle().FontScaleDpi;

    if (sending) {
      const uint64_t total = console.bytes_total, sent = console.bytes_done;
      const float frac = total ? (float)((double)sent / (double)total) : 0.f;
      const auto now = std::chrono::steady_clock::now();
      double speed = 0;
      {
        std::lock_guard<std::mutex> lock(console.speed_mutex);
        const double dt = std::chrono::duration<double>(now - console.speed_last_time).count();
        if (dt >= 0.5) {
          const uint64_t real_sent = sent - console.bytes_skipped;
          const double inst =
              (double)(real_sent - std::min(real_sent, console.speed_last_bytes)) / dt;
          console.speed_bps = console.speed_bps == 0 ? inst : console.speed_bps * 0.7 + inst * 0.3;
          console.speed_last_bytes = real_sent;
          console.speed_last_time = now;
        }
        speed = console.speed_bps;
      }
      const double remaining = speed > 1 ? (double)(total - sent) / speed : -1;

      ImGui::PushFont(g_fonts.bold, ImGui::GetStyle().FontSizeBase * 1.35f);
      ImGui::Text("%d%%", (int)(frac * 100));
      ImGui::PopFont();
      ImGui::SameLine();
      ImGui::PushStyleColor(ImGuiCol_Text, kTextDim);
      ImGui::SetCursorPosY(ImGui::GetCursorPosY() + 4 * sc);
      ImGui::Text("%s of %s   -   %s/s   -   %s left", format_bytes((double)sent).c_str(),
                  format_bytes((double)total).c_str(), format_bytes(speed).c_str(),
                  format_duration(remaining).c_str());
      ImGui::PopStyleColor();
      progress_bar(frac, 10 * sc, kAccent, ss == SendState::Scanning);
      ImGui::PushStyleColor(ImGuiCol_Text, kTextDim);
      ImGui::Text("File %d of %d:  %s",
                  std::min(console.files_done.load() + 1, console.files_total.load()),
                  console.files_total.load(), console.current_file.get().c_str());
      ImGui::PopStyleColor();
      if (plain_button("Stop", ImVec2(120 * sc, 0))) {
        console.cancel = true;
      }
    } else {
      if (data_ready) {
        ImGui::PushStyleColor(ImGuiCol_Text, kTextDim);
        ImGui::Text("%d files, %s to send", data_files, format_bytes((double)data_size).c_str());
        ImGui::PopStyleColor();
      } else {
        hint("Make the game data in step 1 first.");
      }
      ImGui::BeginDisabled(!data_ready);
      if (ImGui::Checkbox("Skip files that are already on the console", &settings.skip_existing)) {
      }
      ImGui::SameLine(0, 24 * sc);
      if (ImGui::Checkbox("Send the whole data folder", &settings.send_everything)) {
        data_size_dirty = true;
        refresh_data_state(true);
      }
      ImGui::SetItemTooltip(
          "Normally only what the game needs on the console is sent (the built game, its "
          "assets and shaders).\nTick this to send the whole data folder instead, except the "
          "decompiler output and the copy of the disc.");
      ImGui::EndDisabled();
      ImGui::Spacing();
      if (accent_button("Send to PS4", ImVec2(220 * sc, 44 * sc), can_send)) {
        console.run(
            [this, data = data_dir, ip = trim(settings.console_ip), port = settings.console_port,
             every = settings.send_everything, skip = settings.skip_existing,
             game = settings.game]() { job_send(console, data, ip, port, game, every, skip); });
      }
      ImGui::SameLine();
      ImGui::BeginDisabled(!ip_valid() || console.busy);
      if (ImGui::Button("Get logs from console", ImVec2(0, 44 * sc))) {
        console.run([this, ip = trim(settings.console_ip), port = settings.console_port]() {
          job_get_logs(console, ip, port, base_dir / "console-logs");
        });
      }
      ImGui::SetItemTooltip(
          "Copies the game's logs and crash reports from the console into a\nconsole-logs "
          "folder next to this app, for sharing when something goes wrong.");
      ImGui::EndDisabled();

      const std::string msg = console.send_message.get();
      if (ss == SendState::Done) {
        colored_wrapped(kGreen, msg + " Choose " + game_title(settings.game) +
                                    " in the launcher on your PS4 to play.");
      } else if (ss == SendState::Failed || ss == SendState::Cancelled) {
        colored_wrapped(ss == SendState::Failed ? kRed : kYellow, msg);
      }
      const std::string logs = console.logs_message.get();
      if (!logs.empty()) {
        colored_wrapped(console.busy ? kTextDim : console.logs_ok ? kGreen : kYellow, logs);
      }
    }
    end_card(enabled);
  }

  void draw_details() {
    const float sc = ImGui::GetStyle().FontScaleDpi;
    ImGui::PushStyleColor(ImGuiCol_Text, kTextDim);
    const char* label = show_details ? "Hide details" : "Show details";
    ImGui::PushStyleColor(ImGuiCol_Button, ImVec4(0, 0, 0, 0));
    if (ImGui::Button(label)) {
      show_details = !show_details;
    }
    ImGui::PopStyleColor(2);
    if (show_details) {
      ImGui::SameLine();
      ImGui::PushStyleColor(ImGuiCol_Button, ImVec4(0, 0, 0, 0));
      ImGui::PushStyleColor(ImGuiCol_Text, kTextDim);
      if (ImGui::Button("Copy")) {
        SDL_SetClipboardText(g_log.all_text().c_str());
      }
      ImGui::SameLine();
      if (ImGui::Button("Clear")) {
        g_log.clear();
      }
      ImGui::PopStyleColor(2);
      uint64_t version = 0;
      auto lines = g_log.snapshot(&version);
      ImGui::PushStyleColor(ImGuiCol_ChildBg, rgb(10, 12, 17));
      ImGui::PushStyleVar(ImGuiStyleVar_WindowPadding, ImVec2(12 * sc, 10 * sc));
      ImGui::BeginChild("##log", ImVec2(0, 200 * sc),
                        ImGuiChildFlags_Borders | ImGuiChildFlags_AlwaysUseWindowPadding);
      const bool at_bottom = ImGui::GetScrollY() >= ImGui::GetScrollMaxY() - 4;
      ImGuiListClipper clipper;
      clipper.Begin((int)lines.size());
      while (clipper.Step()) {
        for (int i = clipper.DisplayStart; i < clipper.DisplayEnd; i++) {
          const auto& l = lines[i];
          const ImVec4 c = l.level == LogLevel::Good    ? kGreen
                           : l.level == LogLevel::Warn  ? kYellow
                           : l.level == LogLevel::Error ? kRed
                                                        : rgb(170, 180, 195);
          ImGui::PushStyleColor(ImGuiCol_Text, c);
          ImGui::TextUnformatted(l.text.c_str());
          ImGui::PopStyleColor();
        }
      }
      if (version != log_seen_version && (at_bottom || log_scroll_to_bottom)) {
        ImGui::SetScrollHereY(1.0f);
        log_scroll_to_bottom = false;
      }
      log_seen_version = version;
      ImGui::EndChild();
      ImGui::PopStyleVar();
      ImGui::PopStyleColor();
    }
  }

  void frame() {
    {
      std::lock_guard<std::mutex> lock(dialog_mutex);
      if (dialog_has_result) {
        settings.iso_path = dialog_result;
        dialog_has_result = false;
      }
    }
    poll_extract();
    refresh_data_state();

    const ImGuiViewport* vp = ImGui::GetMainViewport();
    ImGui::SetNextWindowPos(vp->WorkPos);
    ImGui::SetNextWindowSize(vp->WorkSize);
    ImGui::Begin("##main", nullptr,
                 ImGuiWindowFlags_NoDecoration | ImGuiWindowFlags_NoMove |
                     ImGuiWindowFlags_NoSavedSettings | ImGuiWindowFlags_NoBringToFrontOnFocus);
    const float sc = ImGui::GetStyle().FontScaleDpi;
    draw_header(vp->WorkSize.x);

    const float margin = 26 * sc;
    ImGui::SetCursorPos(ImVec2(margin, ImGui::GetCursorPosY() + 18 * sc));
    ImGui::PushStyleVar(ImGuiStyleVar_WindowPadding, ImVec2(0, 0));
    ImGui::BeginChild("##body", ImVec2(vp->WorkSize.x - margin * 2, 0), ImGuiChildFlags_None,
                      ImGuiWindowFlags_NoBackground);
    ImGui::PopStyleVar();
    ImGui::PushStyleVar(ImGuiStyleVar_ItemSpacing, ImVec2(10 * sc, 14 * sc));
    draw_game_choice();
    draw_step_disc();
    draw_step_console();
    draw_step_send();
    ImGui::PopStyleVar();
    ImGui::PushStyleVar(ImGuiStyleVar_ItemSpacing, ImVec2(10 * sc, 8 * sc));
    draw_details();
    ImGui::PopStyleVar();
    ImGui::Dummy(ImVec2(0, 12 * sc));
    ImGui::EndChild();
    ImGui::End();

    // Save settings when they change (not while typing every frame: compare first).
    if (settings.game != saved_settings.game || settings.iso_path != saved_settings.iso_path ||
        settings.source != saved_settings.source ||
        settings.console_ip != saved_settings.console_ip ||
        settings.console_port != saved_settings.console_port ||
        settings.send_everything != saved_settings.send_everything ||
        settings.skip_existing != saved_settings.skip_existing) {
      if (!ImGui::IsAnyItemActive()) {
        save_settings(settings);
        saved_settings = settings;
      }
    }
  }
};

}  // namespace

int main(int argc, char** argv) {
  (void)argc;
  (void)argv;
  if (!SDL_Init(SDL_INIT_VIDEO | SDL_INIT_EVENTS)) {
    SDL_ShowSimpleMessageBox(SDL_MESSAGEBOX_ERROR, kAppTitle, SDL_GetError(), nullptr);
    return 1;
  }
  SDL_GL_SetAttribute(SDL_GL_CONTEXT_MAJOR_VERSION, 3);
  SDL_GL_SetAttribute(SDL_GL_CONTEXT_MINOR_VERSION, 0);
  SDL_GL_SetAttribute(SDL_GL_DOUBLEBUFFER, 1);

  const float scale = std::max(1.f, SDL_GetDisplayContentScale(SDL_GetPrimaryDisplay()));
  SDL_Window* window =
      SDL_CreateWindow(kAppTitle, (int)(880 * scale), (int)(900 * scale),
                       SDL_WINDOW_OPENGL | SDL_WINDOW_RESIZABLE | SDL_WINDOW_HIDDEN);
  if (!window) {
    SDL_ShowSimpleMessageBox(SDL_MESSAGEBOX_ERROR, kAppTitle, SDL_GetError(), nullptr);
    return 1;
  }
  SDL_SetWindowMinimumSize(window, (int)(640 * scale), (int)(560 * scale));
  SDL_GLContext gl = SDL_GL_CreateContext(window);
  if (!gl) {
    SDL_ShowSimpleMessageBox(SDL_MESSAGEBOX_ERROR, kAppTitle,
                             "Couldn't start OpenGL. Update your graphics driver.", window);
    return 1;
  }
  SDL_GL_MakeCurrent(window, gl);
  SDL_GL_SetSwapInterval(1);
  SDL_SetWindowPosition(window, SDL_WINDOWPOS_CENTERED, SDL_WINDOWPOS_CENTERED);
  SDL_ShowWindow(window);

  IMGUI_CHECKVERSION();
  ImGui::CreateContext();
  ImGuiIO& io = ImGui::GetIO();
  io.IniFilename = nullptr;
  io.ConfigFlags |= ImGuiConfigFlags_NavEnableKeyboard;

  auto app = std::make_unique<App>();
  app->window = window;
  app->init_paths();
  app->settings = load_settings();
  app->saved_settings = app->settings;
  app->start_drive_scanner();

  load_fonts(app->data_dir);
  apply_theme(scale);
  ImGui_ImplSDL3_InitForOpenGL(window, gl);
  ImGui_ImplOpenGL3_Init("#version 130");

  const fs::path icon = app->data_dir / "game/assets/jak1/app256.png";
  set_window_icon(window, icon);
  app->logo = load_texture(icon);
  g_log.add(std::string(kAppTitle) + " - tools folder: " + path_to_utf8(app->base_dir));

  // Screenshot mode for docs and tests: --screenshot out.bmp renders a few frames, saves, exits.
  std::string screenshot;
  for (int i = 1; i + 1 < argc; i++) {
    if (std::string(argv[i]) == "--screenshot") {
      screenshot = argv[i + 1];
    }
  }
  int frame_count = 0;

  bool running = true;
  while (running) {
    SDL_Event e;
    // Sleep while idle; wake a few times a second while work is running to animate progress.
    const bool animating = app->extracting() || app->console.busy;
    if (!animating && screenshot.empty()) {
      SDL_WaitEventTimeout(nullptr, 250);
    }
    while (SDL_PollEvent(&e)) {
      ImGui_ImplSDL3_ProcessEvent(&e);
      if (e.type == SDL_EVENT_QUIT || (e.type == SDL_EVENT_WINDOW_CLOSE_REQUESTED &&
                                       e.window.windowID == SDL_GetWindowID(window))) {
        running = false;
      }
      if (e.type == SDL_EVENT_DROP_FILE && e.drop.data && !app->extracting()) {
        app->settings.iso_path = e.drop.data;
        app->settings.source = Source::Image;
      }
    }
    if (SDL_GetWindowFlags(window) & SDL_WINDOW_MINIMIZED) {
      SDL_Delay(50);
      continue;
    }
    ImGui_ImplOpenGL3_NewFrame();
    ImGui_ImplSDL3_NewFrame();
    ImGui::NewFrame();
    app->frame();
    ImGui::Render();
    int w, h;
    SDL_GetWindowSizeInPixels(window, &w, &h);
    using Viewport = void (*)(int, int, int, int);
    using ClearColor = void (*)(float, float, float, float);
    using Clear = void (*)(unsigned int);
    static auto glViewport_ = (Viewport)SDL_GL_GetProcAddress("glViewport");
    static auto glClearColor_ = (ClearColor)SDL_GL_GetProcAddress("glClearColor");
    static auto glClear_ = (Clear)SDL_GL_GetProcAddress("glClear");
    glViewport_(0, 0, w, h);
    glClearColor_(kBg.x, kBg.y, kBg.z, 1.f);
    glClear_(0x4000 /*COLOR_BUFFER_BIT*/);
    ImGui_ImplOpenGL3_RenderDrawData(ImGui::GetDrawData());
    if (!screenshot.empty() && ++frame_count == 4) {
      std::vector<unsigned char> px((size_t)w * h * 4);
      using ReadPixels = void (*)(int, int, int, int, unsigned int, unsigned int, void*);
      auto glReadPixels_ = (ReadPixels)SDL_GL_GetProcAddress("glReadPixels");
      glReadPixels_(0, 0, w, h, 0x1908, 0x1401, px.data());
      SDL_Surface* s = SDL_CreateSurface(w, h, SDL_PIXELFORMAT_RGBA32);
      for (int y = 0; y < h; y++) {
        memcpy((unsigned char*)s->pixels + (size_t)y * s->pitch, &px[(size_t)(h - 1 - y) * w * 4],
               (size_t)w * 4);
      }
      SDL_SaveBMP(s, screenshot.c_str());
      SDL_DestroySurface(s);
      running = false;
    }
    SDL_GL_SwapWindow(window);
  }

  save_settings(app->settings);
  app->console.cancel = true;
  app->extraction.cancel_requested = true;
  app->extraction.runner.kill();
  app->stop_drive_scanner();
  app.reset();
  ImGui_ImplOpenGL3_Shutdown();
  ImGui_ImplSDL3_Shutdown();
  ImGui::DestroyContext();
  SDL_GL_DestroyContext(gl);
  SDL_DestroyWindow(window);
  SDL_Quit();
  return 0;
}
