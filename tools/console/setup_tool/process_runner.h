#pragma once

// Runs a program (the extractor) in the background and hands its output over line by line.

#include <atomic>
#include <filesystem>
#include <functional>
#include <string>
#include <thread>
#include <vector>

namespace console_setup {

class ProcessRunner {
 public:
  using LineCallback = std::function<void(const std::string&)>;
  ~ProcessRunner();

  // Starts exe with args in working_dir. on_line is called from a worker thread.
  bool start(const std::filesystem::path& exe,
             const std::vector<std::string>& args,
             const std::filesystem::path& working_dir,
             LineCallback on_line);
  bool running() const { return m_running; }
  int exit_code() const { return m_exit_code; }
  void kill();
  const std::string& error() const { return m_error; }

 private:
  void wait_thread();
  std::thread m_thread;
  std::atomic<bool> m_running{false};
  std::atomic<int> m_exit_code{0};
  std::intptr_t m_process = 0;  // HANDLE on Windows, pid elsewhere
  std::string m_error;
};

}  // namespace console_setup
