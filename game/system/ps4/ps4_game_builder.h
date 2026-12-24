#pragma once

#include <atomic>
#include <cstdint>
#include <map>
#include <mutex>
#include <pthread.h>
#include <string>
#include <vector>

// Builds a game's data on the console, from the disc that Ps4DiscCopier copied to
// <root>/<game>/disc: the same extractor and compiler as in the PC tools, on a worker thread. The
// GOAL sources and the other files they need come with the app, in <tools>/<game>.tar.zst
// (scripts/console/make-build-data.sh).
//
// Everything is made in <root>/<game>/build. Only a finished build goes to <root>/<game>/data, so
// an installed game keeps working until then, and also when the build fails.
//
// The log is <root>/diag/build.log. The extractor treats some surprises as fatal and ends the app;
// <root>/<game>/build-running is there while a build runs, so that the next start can tell.

enum class BuildState {
  Idle,
  Running,
  Done,
  Stopped,
  Failed,  // message says why
};

struct BuildStatus {
  BuildState state = BuildState::Idle;
  std::string message;
  int step = 0;  // from 1 to kSteps
  std::string step_name;
  int done = 0, total = 0;  // within the step; total is 0 when that isn't known
  double seconds = 0;       // since the build started
};

class Ps4GameBuilder {
 public:
  static constexpr int kSteps = 4;

  // Reads the archives in tools right away: the app's own folder is out of sight while the disc
  // copier is out of the sandbox.
  Ps4GameBuilder(std::string root, const std::string& tools);
  ~Ps4GameBuilder();
  Ps4GameBuilder(const Ps4GameBuilder&) = delete;
  Ps4GameBuilder& operator=(const Ps4GameBuilder&) = delete;

  // Whether the app came with what this game needs.
  bool can_build(const std::string& game) const;
  // Whether the last build of this game ended together with the app. Forgets it.
  bool take_crashed(const std::string& game);
  void start(const std::string& game);
  // Takes effect at the next file, or after unpacking the levels, which can't be interrupted.
  void stop() { m_stop = true; }
  bool running() const;
  // A build ran since the app started. The tools leave memory behind, and settings that belong to
  // the game they built, so the app should be started again before it runs a game.
  bool used() const { return m_used; }
  BuildStatus status() const;

 private:
  static void* thread_main(void* self);
  void run();
  void build();
  void check_stop() const;
  void set_step(int step, const std::string& name);
  void set_progress(int done, int total);

  const std::string m_root;
  std::map<std::string, std::vector<uint8_t>> m_archives;  // by game
  std::string m_game;
  pthread_t m_thread{};
  bool m_have_thread = false;
  bool m_used = false;
  std::atomic<bool> m_stop{false};
  mutable std::mutex m_mutex;  // for m_status and m_start
  BuildStatus m_status;
  double m_start = 0;
};
