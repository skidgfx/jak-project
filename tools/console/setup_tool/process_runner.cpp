#include "process_runner.h"

#ifdef _WIN32
#ifndef NOMINMAX
#define NOMINMAX
#endif
#include <windows.h>
#else
#include <signal.h>
#include <unistd.h>

#include <sys/wait.h>
#endif

namespace console_setup {

namespace {

// Splits output into lines (on \n or \r, as progress output rewrites lines with \r) and drops
// terminal color codes.
class LineSplitter {
 public:
  explicit LineSplitter(ProcessRunner::LineCallback cb) : m_cb(std::move(cb)) {}
  void feed(const char* data, size_t len) {
    for (size_t i = 0; i < len; i++) {
      const char c = data[i];
      if (m_in_escape) {
        if ((c >= 'A' && c <= 'Z') || (c >= 'a' && c <= 'z')) {
          m_in_escape = false;
        }
        continue;
      }
      if (c == 0x1b) {
        m_in_escape = true;
        continue;
      }
      if (c == '\n' || c == '\r') {
        flush();
        continue;
      }
      m_line.push_back(c);
    }
  }
  void flush() {
    if (!m_line.empty()) {
      m_cb(m_line);
      m_line.clear();
    }
  }

 private:
  ProcessRunner::LineCallback m_cb;
  std::string m_line;
  bool m_in_escape = false;
};

#ifdef _WIN32
std::wstring widen(const std::string& s) {
  if (s.empty()) {
    return {};
  }
  const int n = MultiByteToWideChar(CP_UTF8, 0, s.data(), (int)s.size(), nullptr, 0);
  std::wstring w(n, L'\0');
  MultiByteToWideChar(CP_UTF8, 0, s.data(), (int)s.size(), w.data(), n);
  return w;
}

// Quotes one argument the way CommandLineToArgvW reads it back.
std::wstring quote_arg(const std::wstring& arg) {
  if (!arg.empty() && arg.find_first_of(L" \t\"") == std::wstring::npos) {
    return arg;
  }
  std::wstring out = L"\"";
  size_t backslashes = 0;
  for (wchar_t c : arg) {
    if (c == L'\\') {
      backslashes++;
    } else if (c == L'"') {
      out.append(backslashes * 2 + 1, L'\\');
      out.push_back(c);
      backslashes = 0;
    } else {
      out.append(backslashes, L'\\');
      out.push_back(c);
      backslashes = 0;
    }
  }
  out.append(backslashes * 2, L'\\');
  out.push_back(L'"');
  return out;
}
#endif

}  // namespace

ProcessRunner::~ProcessRunner() {
  kill();
  wait_thread();
}

void ProcessRunner::wait_thread() {
  if (m_thread.joinable()) {
    m_thread.join();
  }
}

bool ProcessRunner::start(const std::filesystem::path& exe,
                          const std::vector<std::string>& args,
                          const std::filesystem::path& working_dir,
                          LineCallback on_line) {
  if (m_running) {
    return false;
  }
  wait_thread();
  m_error.clear();
  m_exit_code = 0;

#ifdef _WIN32
  SECURITY_ATTRIBUTES sa{sizeof(sa), nullptr, TRUE};
  HANDLE read_end = nullptr, write_end = nullptr;
  if (!CreatePipe(&read_end, &write_end, &sa, 0)) {
    m_error = "Couldn't create a pipe for the extractor's output.";
    return false;
  }
  SetHandleInformation(read_end, HANDLE_FLAG_INHERIT, 0);

  std::wstring cmd = quote_arg(exe.wstring());
  for (const auto& a : args) {
    cmd += L" " + quote_arg(widen(a));
  }
  STARTUPINFOW si{};
  si.cb = sizeof(si);
  si.dwFlags = STARTF_USESTDHANDLES;
  si.hStdOutput = write_end;
  si.hStdError = write_end;
  si.hStdInput = GetStdHandle(STD_INPUT_HANDLE);
  PROCESS_INFORMATION pi{};
  const std::wstring wd = working_dir.wstring();
  if (!CreateProcessW(nullptr, cmd.data(), nullptr, nullptr, TRUE, CREATE_NO_WINDOW, nullptr,
                      wd.c_str(), &si, &pi)) {
    CloseHandle(read_end);
    CloseHandle(write_end);
    m_error = "Couldn't start " + exe.filename().string() + ".";
    return false;
  }
  CloseHandle(write_end);
  CloseHandle(pi.hThread);
  m_process = (std::intptr_t)pi.hProcess;
  m_running = true;
  m_thread = std::thread([this, read_end, on_line]() {
    LineSplitter splitter(on_line);
    char buf[4096];
    DWORD n = 0;
    while (ReadFile(read_end, buf, sizeof(buf), &n, nullptr) && n > 0) {
      splitter.feed(buf, n);
    }
    splitter.flush();
    CloseHandle(read_end);
    HANDLE proc = (HANDLE)m_process;
    WaitForSingleObject(proc, INFINITE);
    DWORD code = 1;
    GetExitCodeProcess(proc, &code);
    CloseHandle(proc);
    m_exit_code = (int)code;
    m_running = false;
  });
#else
  int fds[2];
  if (pipe(fds) != 0) {
    m_error = "Couldn't create a pipe for the extractor's output.";
    return false;
  }
  std::vector<std::string> argv_store;
  argv_store.push_back(exe.string());
  argv_store.insert(argv_store.end(), args.begin(), args.end());
  std::vector<char*> argv;
  for (auto& a : argv_store) {
    argv.push_back(a.data());
  }
  argv.push_back(nullptr);
  const std::string wd = working_dir.string();
  pid_t pid = fork();
  if (pid < 0) {
    close(fds[0]);
    close(fds[1]);
    m_error = "Couldn't start " + exe.filename().string() + ".";
    return false;
  }
  if (pid == 0) {
    dup2(fds[1], 1);
    dup2(fds[1], 2);
    close(fds[0]);
    close(fds[1]);
    if (chdir(wd.c_str()) != 0) {
      _exit(127);
    }
    execv(argv[0], argv.data());
    _exit(127);
  }
  close(fds[1]);
  m_process = pid;
  m_running = true;
  const int read_fd = fds[0];
  m_thread = std::thread([this, read_fd, on_line]() {
    LineSplitter splitter(on_line);
    char buf[4096];
    ssize_t n;
    while ((n = read(read_fd, buf, sizeof(buf))) > 0) {
      splitter.feed(buf, n);
    }
    splitter.flush();
    close(read_fd);
    int status = 0;
    waitpid((pid_t)m_process, &status, 0);
    m_exit_code = WIFEXITED(status) ? WEXITSTATUS(status) : 1;
    m_running = false;
  });
#endif
  return true;
}

void ProcessRunner::kill() {
  if (!m_running) {
    return;
  }
#ifdef _WIN32
  TerminateProcess((HANDLE)m_process, 1);
#else
  ::kill((pid_t)m_process, SIGTERM);
#endif
}

}  // namespace console_setup
