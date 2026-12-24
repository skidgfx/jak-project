#pragma once

#include <atomic>
#include <cstdint>
#include <memory>
#include <mutex>
#include <string>
#include <thread>
#include <vector>

// Copies the player's own PS2 disc from the PS4's drive to <root>/<game>/disc, so that the setup
// app can build the game from it without a disc drive on the PC (the building itself still needs
// the PC). All file access is on a worker thread; the launcher only asks for the status.
//
// The system mounts the disc at /mnt/disc. If nothing shows up there, the files are read straight
// from the drive (/dev/cd0), which holds the same ISO 9660 image an .iso file does. What happened
// is written to <root>/diag/disc-copy.log.

enum class DiscState {
  NoDisc,     // nothing in the drive yet, or it's still spinning up
  NoAccess,   // the console doesn't let the app see the drive
  OtherDisc,  // not the chosen game: message says what it is
  Ready,      // the chosen game's disc is in the drive
  Copying,
  Copied,
  Stopped,
  Failed,  // message says why
};

struct DiscStatus {
  DiscState state = DiscState::NoDisc;
  std::string message;
  bool disc_ready = false;  // the chosen game's disc is in the drive, whatever the state
  bool have_copy = false;   // a complete copy is on the console
  uint64_t bytes_done = 0;
  uint64_t bytes_total = 0;
  double seconds = 0;  // since the copy started
};

struct DiscPaths {
  std::string mount = "/mnt/disc";
  std::string device = "/dev/cd0";
};

class Ps4DiscCopier {
 public:
  Ps4DiscCopier(std::string root, DiscPaths paths);
  ~Ps4DiscCopier();
  Ps4DiscCopier(const Ps4DiscCopier&) = delete;
  Ps4DiscCopier& operator=(const Ps4DiscCopier&) = delete;

  // Looks for this game's disc until unwatch(), which doesn't wait for the drive: the worker ends
  // soon after, and is gone when the next watch() or the destructor returns. The app only leaves
  // its sandbox while the worker runs.
  void watch(const std::string& game);
  void unwatch();
  void start_copy();
  void stop_copy();
  bool copying() const;
  DiscStatus status() const;

 private:
  void run();
  void look();
  void copy();
  void set_state(DiscState state, const std::string& message = "");

  const std::string m_root;
  DiscPaths m_paths;  // only for the worker
  std::string m_game;
  std::thread m_thread;
  std::atomic<bool> m_quit{false};
  std::atomic<bool> m_copy_wanted{false};
  std::atomic<bool> m_stop{false};
  mutable std::mutex m_mutex;  // for m_status
  DiscStatus m_status;
};
