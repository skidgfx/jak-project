#pragma once

// A small blocking FTP client, enough to talk to the FTP servers that PS4 / PS5 homebrew enablers
// run (GoldHEN, etHEN, the ftps5 / ftp payloads): passive mode, binary transfers, LIST, STOR, RETR.
// Every call blocks, so use it from a worker thread.

#include <cstdint>
#include <filesystem>
#include <functional>
#include <string>
#include <vector>

namespace console_setup {

struct FtpEntry {
  std::string name;
  bool is_dir = false;
  uint64_t size = 0;
};

class FtpClient {
 public:
  FtpClient();
  ~FtpClient();
  FtpClient(const FtpClient&) = delete;
  FtpClient& operator=(const FtpClient&) = delete;

  // Connects and logs in (anonymous unless a user is given). On failure, error() says why.
  bool connect(const std::string& host,
               int port,
               const std::string& user = "anonymous",
               const std::string& pass = "anonymous");
  void disconnect();
  bool connected() const { return m_ctrl != -1; }

  // The server's welcome text (it often names the payload, like "GoldHEN FTP").
  const std::string& welcome() const { return m_welcome; }
  const std::string& error() const { return m_error; }

  bool noop();
  bool list(const std::string& dir, std::vector<FtpEntry>& out);
  // true when the path is an existing directory (tried with CWD, then put back)
  bool dir_exists(const std::string& dir);
  // Makes every missing directory along an absolute path, like mkdir -p.
  bool make_dirs(const std::string& dir);

  // Progress callback: bytes of this file done so far. Return false to cancel.
  using Progress = std::function<bool(uint64_t)>;
  bool upload(const std::filesystem::path& local_path,
              const std::string& remote_path,
              const Progress& cb);
  bool download(const std::string& remote_path,
                const std::filesystem::path& local_path,
                const Progress& cb);
  bool remove_file(const std::string& remote_path);

 private:
  int command(const std::string& cmd);  // sends a command, returns the reply code (or -1)
  int read_reply();
  std::intptr_t open_passive();  // opens the data connection, -1 on failure
  bool fail(const std::string& what);

  std::intptr_t m_ctrl = -1;  // control socket (a SOCKET on Windows)
  std::string m_host;
  std::string m_reply;  // text of the last reply
  std::string m_welcome;
  std::string m_error;
  std::string m_pending;  // received control data not yet consumed
};

}  // namespace console_setup
