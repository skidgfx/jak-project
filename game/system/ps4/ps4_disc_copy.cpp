#include "ps4_disc_copy.h"

#include <algorithm>
#include <cerrno>
#include <chrono>
#include <cstdarg>
#include <cstdio>
#include <cstdlib>
#include <cstring>
#include <dirent.h>
#include <fcntl.h>
#include <unistd.h>

#include "common/common_types.h"
#include "common/log/log.h"

#include <sys/stat.h>
#include <sys/statvfs.h>
#ifdef OG_PLATFORM_PS4
#include <signal.h>
#endif

namespace {

constexpr u64 kSector = 2048;
constexpr size_t kChunk = 128 * 1024;  // the most the drive transfers at once
constexpr int kReadTries = 3;

// --- log ---------------------------------------------------------------------------------------

std::string g_log_path;

void disc_log(const char* format, ...) {
  char line[512];
  va_list args;
  va_start(args, format);
  vsnprintf(line, sizeof(line), format, args);
  va_end(args);
  lg::info("disc: {}", line);
  if (FILE* f = fopen(g_log_path.c_str(), "a")) {
    fprintf(f, "%s\n", line);
    fclose(f);
  }
}

// --- sandbox -----------------------------------------------------------------------------------

#ifdef OG_PLATFORM_PS4
// GoldHEN's own system call lets an app out of its sandbox, and back in with what it saved.
// The numbers and the struct are from GoldHEN_Plugins_SDK (include/GoldHEN.h).
struct GoldhenBackup {
  u32 cr_uid, cr_ruid, cr_rgid, cr_groups;
  u64 cr_paid;
  u64 cr_caps[2];
  void* cr_prison;
  void* fd_cdir;
  void* fd_jdir;
  void* fd_rdir;
};
constexpr long kGoldhenVersion = 0, kGoldhenJailbreak = 2, kGoldhenUnjailbreak = 3;

// Returns the result, or -errno. As the SDK does it: call 0, which takes the number (500) first.
long goldhen_call(long cmd, void* data) {
  long result = 0, number = 500;
  u8 failed = 0;
  asm volatile("syscall; setc %1"
               : "+a"(result), "=q"(failed), "+D"(number), "+S"(cmd), "+d"(data)
               :
               : "rcx", "r8", "r9", "r10", "r11", "memory", "cc");
  return failed ? -result : result;
}
#endif

// Outside the sandbox for as long as it lives.
class SandboxExit {
 public:
  bool open() {
#ifdef OG_PLATFORM_PS4
    if (m_open || m_tried) {
      return m_open;
    }
    m_tried = true;
    // Without GoldHEN there is no such call, and the kernel answers with SIGSYS, which would end
    // the app. (FreeBSD's number: the C library's header has Linux's.)
    constexpr int kSigsys = 12;
    struct sigaction ignore, old;
    memset(&ignore, 0, sizeof(ignore));
    memset(&old, 0, sizeof(old));
    ignore.sa_handler = SIG_IGN;
    sigaction(kSigsys, &ignore, &old);
    const long version = goldhen_call(kGoldhenVersion, nullptr);
    if (version > 0) {
      const long result = goldhen_call(kGoldhenJailbreak, &m_backup);
      m_open = result == 0;
      disc_log("GoldHEN SDK 0x%lx, leaving the sandbox: %ld", version, result);
    } else {
      disc_log("no GoldHEN SDK (%ld)", version);
    }
    sigaction(kSigsys, &old, nullptr);
#endif
    return m_open;
  }
  ~SandboxExit() {
#ifdef OG_PLATFORM_PS4
    if (m_open) {
      disc_log("back in the sandbox: %ld", goldhen_call(kGoldhenUnjailbreak, &m_backup));
    }
#endif
  }

 private:
#ifdef OG_PLATFORM_PS4
  GoldhenBackup m_backup{};
  bool m_tried = false;
#endif
  bool m_open = false;
};

// --- reading the disc --------------------------------------------------------------------------

struct DiscFile {
  std::string name;    // where it goes: "DGO/GAME.CGO"
  std::string source;  // its path, on a mounted disc
  u64 offset = 0;      // where it starts, on the drive itself
  u64 size = 0;
};

struct Disc {
  bool top_only = false;  // leave out folders: enough to tell which disc it is, and quick
  bool raw = false;       // read from the drive itself, not from the mounted disc
  std::vector<DiscFile> files;
};

// The disc's own spelling of a name, whichever way the file system shows it: upper case and
// without the version (";1").
std::string disc_name(std::string name) {
  name = name.substr(0, name.find(';'));
  std::transform(name.begin(), name.end(), name.begin(),
                 [](char c) { return c >= 'a' && c <= 'z' ? char(c - 32) : c; });
  // as in common/util/read_iso_file.cpp
  return name == "WATER_AN.CGO" ? "WATER-AN.CGO" : name;
}

bool list_mount(const std::string& dir, const std::string& prefix, int depth, Disc* out) {
  DIR* d = opendir(dir.c_str());
  if (!d) {
    return false;
  }
  bool ok = true;
  errno = 0;
  while (dirent* e = readdir(d)) {
    const std::string name = e->d_name;
    if (name == "." || name == "..") {
      continue;
    }
    const std::string path = dir + "/" + name;
    struct stat st;
    if (stat(path.c_str(), &st) != 0) {
      ok = false;
      break;
    }
    if (S_ISDIR(st.st_mode)) {
      if (out->top_only) {
        continue;
      }
      if (depth >= 8 || !list_mount(path, prefix + disc_name(name) + "/", depth + 1, out)) {
        ok = false;
        break;
      }
    } else if (S_ISREG(st.st_mode)) {
      out->files.push_back({prefix + disc_name(name), path, 0, (u64)st.st_size});
    }
    errno = 0;
  }
  ok = ok && errno == 0;
  const int error = errno;
  closedir(d);
  errno = error;
  return ok;
}

// Reads whole sectors, which is all the drive does.
bool read_sectors(int fd, u64 offset, u8* out, size_t size) {
  size_t done = 0;
  while (done < size) {
    ssize_t got = -1;
    for (int i = 0; i < kReadTries && got <= 0; i++) {
      if (lseek(fd, (off_t)(offset + done), SEEK_SET) < 0) {
        return false;
      }
      got = read(fd, out + done, std::min(size - done, kChunk));
    }
    if (got <= 0 || got % kSector != 0) {
      errno = got < 0 ? errno : EIO;
      return false;
    }
    done += got;
  }
  return true;
}

u32 read_u32(const u8* p) {
  return p[0] | p[1] << 8 | p[2] << 16 | (u32)p[3] << 24;
}

bool list_iso_dir(int fd, u32 sector, u32 size, const std::string& prefix, int depth, Disc* out) {
  if (depth > 8 || size == 0 || size > 1024 * 1024) {
    errno = EINVAL;
    return false;
  }
  std::vector<u8> data((size + kSector - 1) / kSector * kSector);
  if (!read_sectors(fd, sector * kSector, data.data(), data.size())) {
    return false;
  }
  for (size_t at = 0; at < size;) {
    const u8* rec = data.data() + at;
    const size_t length = rec[0];
    if (length == 0) {  // records don't cross sectors: the rest of this one is empty
      at = (at / kSector + 1) * kSector;
      continue;
    }
    const size_t name_length = length > 33 ? rec[32] : 0;
    if (name_length == 0 || 33 + name_length > length || at + length > data.size()) {
      errno = EINVAL;
      return false;
    }
    at += length;
    if (name_length == 1 && rec[33] <= 1) {  // "." and ".."
      continue;
    }
    const std::string name = disc_name(std::string((const char*)rec + 33, name_length));
    if (name.empty() || name == "." || name == ".." || name.find('/') != std::string::npos ||
        name.find('\0') != std::string::npos) {
      errno = EINVAL;
      return false;
    }
    const u32 start = read_u32(rec + 2), bytes = read_u32(rec + 10);
    if (rec[25] & 2) {
      if (out->top_only) {
        continue;
      }
      if (!list_iso_dir(fd, start, bytes, prefix + name + "/", depth + 1, out)) {
        return false;
      }
    } else {
      out->files.push_back({prefix + name, "", start * kSector, bytes});
    }
  }
  return true;
}

bool list_device(int fd, Disc* out) {
  std::vector<u8> pvd(kSector);
  if (!read_sectors(fd, 16 * kSector, pvd.data(), pvd.size())) {
    return false;
  }
  if (pvd[0] != 1 || memcmp(pvd.data() + 1, "CD001", 5) != 0) {
    errno = EINVAL;
    return false;
  }
  out->raw = true;
  return list_iso_dir(fd, read_u32(&pvd[156 + 2]), read_u32(&pvd[156 + 10]), "", 0, out);
}

const DiscFile* find_file(const Disc& disc, const std::string& name) {
  for (const auto& f : disc.files) {
    if (f.name == name) {
      return &f;
    }
  }
  return nullptr;
}

// One file of the disc, read from start to end.
class DiscFileReader {
 public:
  DiscFileReader(const Disc& disc, const DiscFile& file, const std::string& device)
      : m_raw(disc.raw), m_file(file) {
    m_fd = open(m_raw ? device.c_str() : file.source.c_str(), O_RDONLY);
  }
  ~DiscFileReader() {
    if (m_fd >= 0) {
      close(m_fd);
    }
  }
  // buffer holds kChunk bytes. Returns how many were read, 0 at the end, -1 on an error (errno).
  ssize_t next(u8* buffer) {
    if (m_fd < 0) {
      return -1;
    }
    const size_t want = (size_t)std::min<u64>(m_file.size - m_at, kChunk);
    if (want == 0) {
      return 0;
    }
    if (m_raw) {
      if (!read_sectors(m_fd, m_file.offset + m_at, buffer,
                        (want + kSector - 1) / kSector * kSector)) {
        return -1;
      }
      m_at += want;
      return (ssize_t)want;
    }
    for (int i = 0; i < kReadTries; i++) {
      if (lseek(m_fd, (off_t)m_at, SEEK_SET) < 0) {
        return -1;
      }
      const ssize_t got = read(m_fd, buffer, want);
      if (got > 0) {
        m_at += got;
        return got;
      }
      errno = got < 0 ? errno : EIO;  // it ended before its size
    }
    return -1;
  }

 private:
  const bool m_raw;
  const DiscFile& m_file;
  int m_fd = -1;
  u64 m_at = 0;
};

// Finds the disc's files. When there is none, the errors are the errnos of both ways to it.
bool list_disc(const DiscPaths& paths,
               bool top_only,
               Disc* disc,
               int* mount_error,
               int* device_error) {
  disc->top_only = top_only;
  errno = 0;
  if (!paths.mount.empty() && list_mount(paths.mount, "", 0, disc) && !disc->files.empty()) {
    return true;
  }
  *mount_error = errno;
  *disc = {};
  disc->top_only = top_only;
  const int fd = open(paths.device.c_str(), O_RDONLY);
  bool ok = fd >= 0 && list_device(fd, disc) && !disc->files.empty();
  *device_error = ok ? 0 : errno;
  if (fd >= 0) {
    close(fd);
  }
  return ok;
}

// --- which game --------------------------------------------------------------------------------

struct Release {
  const char* serial;
  const char* game;
};
// The discs in decompiler/extractor/extractor_util.cpp, which the PC tools can build from.
constexpr Release kReleases[] = {
    {"SCUS-97124", "jak1"}, {"SCES-50361", "jak1"}, {"SCPS-15021", "jak1"}, {"SCPS-56003", "jak1"},
    {"SCUS-97265", "jak2"}, {"SCES-51608", "jak2"}, {"SCPS-15057", "jak2"}, {"SCKA-20010", "jak2"},
    {"SCUS-97330", "jak3"}, {"SCUS-97516", "jak3"}, {"SCKA-20040", "jak3"}, {"SCES-52460", "jak3"},
};

const char* game_title(const std::string& game) {
  return game == "jak1" ? "Jak and Daxter" : game == "jak2" ? "Jak II" : "Jak 3";
}

// SYSTEM.CNF names the program to start: BOOT2 = cdrom0:\SCUS_971.24;1 is SCUS-97124.
std::string read_serial(const Disc& disc, const DiscPaths& paths) {
  const DiscFile* cnf = find_file(disc, "SYSTEM.CNF");
  if (!cnf || cnf->size > 4096) {
    return "";
  }
  std::vector<u8> buffer(kChunk);
  DiscFileReader reader(disc, *cnf, paths.device);
  const ssize_t got = reader.next(buffer.data());
  if (got <= 0) {
    return "";
  }
  const std::string text(buffer.begin(), buffer.begin() + got);
  auto at = text.find("BOOT2");
  if (at == std::string::npos) {
    return "";
  }
  std::string line = text.substr(at, text.find_first_of("\r\n", at) - at);
  line = line.substr(0, line.find(';'));
  line = line.substr(line.find_last_of("\\/:= ") + 1);
  if (line.size() != 11 || line[4] != '_' || line[8] != '.') {
    return "";
  }
  return line.substr(0, 4) + "-" + line.substr(5, 3) + line.substr(9, 2);
}

// --- writing the copy --------------------------------------------------------------------------

// Deletes a folder this file made. Doesn't follow links.
void remove_tree(const std::string& path) {
  if (DIR* d = opendir(path.c_str())) {
    std::vector<std::string> names;
    while (dirent* e = readdir(d)) {
      const std::string name = e->d_name;
      if (name != "." && name != "..") {
        names.push_back(name);
      }
    }
    closedir(d);
    for (const auto& name : names) {
      const std::string child = path + "/" + name;
      struct stat st;
      if (lstat(child.c_str(), &st) == 0 && S_ISDIR(st.st_mode)) {
        remove_tree(child);
      } else {
        unlink(child.c_str());
      }
    }
    rmdir(path.c_str());
  }
}

void make_parents(const std::string& root, const std::string& name) {
  for (auto slash = name.find('/'); slash != std::string::npos; slash = name.find('/', slash + 1)) {
    mkdir((root + "/" + name.substr(0, slash)).c_str(), 0777);
  }
}

bool write_all(int fd, const u8* data, size_t size) {
  while (size > 0) {
    const ssize_t wrote = write(fd, data, size);
    if (wrote <= 0) {
      errno = wrote < 0 ? errno : ENOSPC;
      return false;
    }
    data += wrote;
    size -= wrote;
  }
  return true;
}

std::string copy_dir(const std::string& root, const std::string& game) {
  return root + "/" + game + "/disc";
}

// The folder only gets its final name when everything is in it.
bool have_copy(const std::string& root, const std::string& game) {
  struct stat st;
  return stat((copy_dir(root, game) + "/SYSTEM.CNF").c_str(), &st) == 0;
}

double now_seconds() {
  using namespace std::chrono;
  return duration<double>(steady_clock::now().time_since_epoch()).count();
}

}  // namespace

Ps4DiscCopier::Ps4DiscCopier(std::string root, DiscPaths paths)
    : m_root(std::move(root)), m_paths(std::move(paths)) {
  g_log_path = m_root + "/diag/disc-copy.log";
}

Ps4DiscCopier::~Ps4DiscCopier() {
  unwatch();
  if (m_thread.joinable()) {
    m_thread.join();
  }
}

void Ps4DiscCopier::watch(const std::string& game) {
  unwatch();
  if (m_thread.joinable()) {
    m_thread.join();
  }
  m_game = game;
  m_quit = false;
  m_stop = false;
  m_copy_wanted = false;
  m_status = {};
  m_thread = std::thread([this]() { run(); });
}

void Ps4DiscCopier::unwatch() {
  m_quit = true;
}

void Ps4DiscCopier::start_copy() {
  std::lock_guard<std::mutex> lock(m_mutex);
  if (m_status.disc_ready && m_status.state != DiscState::Copying) {
    m_status.state = DiscState::Copying;
    m_status.message.clear();
    m_status.bytes_done = m_status.bytes_total = 0;
    m_status.seconds = 0;
    m_stop = false;
    m_copy_wanted = true;
  }
}

void Ps4DiscCopier::stop_copy() {
  m_stop = true;
}

bool Ps4DiscCopier::copying() const {
  std::lock_guard<std::mutex> lock(m_mutex);
  return m_status.state == DiscState::Copying;
}

DiscStatus Ps4DiscCopier::status() const {
  std::lock_guard<std::mutex> lock(m_mutex);
  return m_status;
}

void Ps4DiscCopier::set_state(DiscState state, const std::string& message) {
  std::lock_guard<std::mutex> lock(m_mutex);
  if (m_copy_wanted) {
    return;  // a copy was asked for while look() was looking: that stays on screen
  }
  if (m_status.state != state || m_status.message != message) {
    disc_log("%s: state %d %s", m_game.c_str(), (int)state, message.c_str());
  }
  m_status.state = state;
  m_status.message = message;
}

void Ps4DiscCopier::run() {
  mkdir((m_root + "/diag").c_str(), 0777);
  mkdir((m_root + "/" + m_game).c_str(), 0777);
  disc_log("--- looking for the %s disc", m_game.c_str());
  {
    std::lock_guard<std::mutex> lock(m_mutex);
    m_status.have_copy = have_copy(m_root, m_game);
    if (m_status.have_copy) {
      m_status.state = DiscState::Copied;
    }
  }
  SandboxExit sandbox;
  struct stat st;
  if (stat(m_paths.mount.c_str(), &st) != 0) {
    disc_log("%s isn't visible: %s", m_paths.mount.c_str(), strerror(errno));
    sandbox.open();
  }
  double next_look = 0;
  while (!m_quit) {
    if (m_copy_wanted.exchange(false)) {
      copy();
      next_look = now_seconds() + 2;
    } else if (now_seconds() >= next_look) {
      look();
      next_look = now_seconds() + 2;
    }
    usleep(50 * 1000);
  }
}

void Ps4DiscCopier::look() {
  Disc disc;
  int mount_error = 0, device_error = 0;
  const bool found = list_disc(m_paths, true, &disc, &mount_error, &device_error);
  std::string serial = found ? read_serial(disc, m_paths) : "";
  if (found && serial.empty() && !disc.raw) {
    // Files show up in the mount but can't be read, or aren't a PS2 game's. See what the drive
    // itself has, and stay with it if that is one.
    DiscPaths device = m_paths;
    device.mount.clear();
    Disc raw;
    int ignored = 0;
    if (list_disc(device, true, &raw, &ignored, &ignored)) {
      serial = read_serial(raw, device);
      if (!serial.empty()) {
        disc_log("%s has no readable SYSTEM.CNF, using %s", m_paths.mount.c_str(),
                 m_paths.device.c_str());
        m_paths = device;
        disc = raw;
      }
    }
  }
  std::string game;
  for (const auto& r : kReleases) {
    if (serial == r.serial) {
      game = r.game;
    }
  }
  const bool ready = found && game == m_game;
  bool was_ready;
  DiscState state;
  {
    std::lock_guard<std::mutex> lock(m_mutex);
    if (m_status.state == DiscState::Copying) {
      return;  // asked for while this was looking
    }
    was_ready = m_status.disc_ready;
    m_status.disc_ready = ready;
    state = m_status.state;
  }
  if (ready && !was_ready) {
    disc_log("found %s in %s", serial.c_str(),
             disc.raw ? m_paths.device.c_str() : m_paths.mount.c_str());
  }
  // How the last copy went stays on screen until a disc goes in or out.
  if (state == DiscState::Copied ||
      ((state == DiscState::Failed || state == DiscState::Stopped) && ready == was_ready)) {
    return;
  }
  if (ready) {
    set_state(DiscState::Ready);
  } else if (!game.empty()) {
    set_state(DiscState::OtherDisc, std::string("This is the ") + game_title(game) + " disc.");
  } else if (found) {
    set_state(DiscState::OtherDisc,
              serial.empty() ? "This isn't a Jak PS2 disc."
                             : "This disc (" + serial + ") isn't a Jak game the tools know.");
  } else {
    auto blocked = [](int e) { return e == EPERM || e == EACCES || e == ENOENT || e == ENOTDIR; };
    if (blocked(mount_error) && blocked(device_error)) {
      set_state(DiscState::NoAccess,
                std::string(strerror(mount_error)) + " / " + strerror(device_error));
    } else {
      set_state(DiscState::NoDisc);
    }
  }
}

void Ps4DiscCopier::copy() {
  const double start = now_seconds();
  Disc disc;
  int mount_error = 0, device_error = 0;
  if (!list_disc(m_paths, false, &disc, &mount_error, &device_error)) {
    disc_log("%s: %s, %s: %s", m_paths.mount.c_str(), strerror(mount_error), m_paths.device.c_str(),
             strerror(device_error));
    set_state(DiscState::Failed, "Couldn't read the disc. Is it still in the drive?");
    return;
  }
  // All three games have hundreds of files, and their levels in DGO/.
  const bool has_levels = std::any_of(disc.files.begin(), disc.files.end(), [](const DiscFile& f) {
    return f.name.compare(0, 4, "DGO/") == 0;
  });
  if (disc.files.size() < 100 || !has_levels) {
    disc_log("only %d files listed", (int)disc.files.size());
    set_state(DiscState::Failed, "Some of the disc's files are missing. Clean it and try again.");
    return;
  }
  u64 total = 0;
  for (const auto& f : disc.files) {
    total += f.size;
  }
  const std::string done_dir = copy_dir(m_root, m_game);
  const std::string part_dir = done_dir + ".part";
  remove_tree(part_dir);
  struct statvfs space;
  if (statvfs(m_root.c_str(), &space) == 0) {
    const u64 available = (u64)space.f_bavail * space.f_frsize;
    disc_log("%llu bytes to copy, %llu free", (unsigned long long)total,
             (unsigned long long)available);
    if (available > 0 && available < total) {
      char text[128];
      snprintf(text, sizeof(text),
               "Not enough free space: the disc needs %.1f GB, %.1f GB is free.", total / 1e9,
               available / 1e9);
      set_state(DiscState::Failed, text);
      return;
    }
  }
  if (mkdir(part_dir.c_str(), 0777) != 0) {
    set_state(DiscState::Failed, "Couldn't write to " + part_dir + ": " + strerror(errno));
    return;
  }
  {
    std::lock_guard<std::mutex> lock(m_mutex);
    m_status.bytes_total = total;
  }

  std::vector<u8> buffer(kChunk);
  u64 done = 0;
  std::string error;
  for (const auto& file : disc.files) {
    make_parents(part_dir, file.name);
    DiscFileReader reader(disc, file, m_paths.device);
    const std::string path = part_dir + "/" + file.name;
    const int out = open(path.c_str(), O_WRONLY | O_CREAT | O_TRUNC, 0666);
    if (out < 0) {
      error = "Couldn't write " + file.name + ": " + strerror(errno);
      break;
    }
    ssize_t got = 0;
    while (error.empty() && !m_stop && !m_quit && (got = reader.next(buffer.data())) > 0) {
      if (!write_all(out, buffer.data(), got)) {
        error = errno == ENOSPC ? "The PS4's drive is full."
                                : "Couldn't write " + file.name + ": " + strerror(errno);
        break;
      }
      done += got;
      std::lock_guard<std::mutex> lock(m_mutex);
      m_status.bytes_done = done;
      m_status.seconds = now_seconds() - start;
    }
    if (got < 0) {
      disc_log("reading %s: %s", file.name.c_str(), strerror(errno));
      error = "Couldn't read " + file.name + ". Clean the disc and try again.";
    }
    if (close(out) != 0 && error.empty()) {
      error = "Couldn't write " + file.name + ": " + strerror(errno);
    }
    if (!error.empty() || m_stop || m_quit) {
      break;
    }
  }

  if (!error.empty() || m_stop || m_quit) {
    remove_tree(part_dir);
    set_state(error.empty() ? DiscState::Stopped : DiscState::Failed, error);
    return;
  }
  remove_tree(done_dir);
  if (rename(part_dir.c_str(), done_dir.c_str()) != 0) {
    set_state(DiscState::Failed, "Couldn't finish the copy: " + std::string(strerror(errno)));
    return;
  }
  disc_log("copied %d files, %llu bytes in %.0f s", (int)disc.files.size(),
           (unsigned long long)done, now_seconds() - start);
  {
    std::lock_guard<std::mutex> lock(m_mutex);
    m_status.have_copy = true;
  }
  set_state(DiscState::Copied);
}
