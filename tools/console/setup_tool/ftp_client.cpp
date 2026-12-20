#include "ftp_client.h"

#include <algorithm>
#include <cstdio>
#include <cstring>
#include <memory>
#include <sstream>

#ifdef _WIN32
#ifndef NOMINMAX
#define NOMINMAX
#endif
#include <winsock2.h>
#include <ws2tcpip.h>
using sock_t = SOCKET;
#define CLOSESOCK closesocket
#else
#include <cerrno>
#include <fcntl.h>
#include <netdb.h>
#include <unistd.h>

#include <arpa/inet.h>
#include <netinet/in.h>
#include <netinet/tcp.h>
#include <sys/select.h>
#include <sys/socket.h>
using sock_t = int;
#define CLOSESOCK close
#endif

namespace console_setup {

namespace {

constexpr int kConnectTimeoutSec = 5;
constexpr int kIoTimeoutSec = 30;
constexpr size_t kChunk = 256 * 1024;

#ifdef _WIN32
struct WinsockInit {
  WinsockInit() {
    WSADATA data;
    WSAStartup(MAKEWORD(2, 2), &data);
  }
  ~WinsockInit() { WSACleanup(); }
};
WinsockInit g_winsock;
#endif

sock_t to_sock(std::intptr_t s) {
  return (sock_t)s;
}

bool is_valid(sock_t s) {
#ifdef _WIN32
  return s != INVALID_SOCKET;
#else
  return s >= 0;
#endif
}

void set_nonblocking(sock_t s, bool on) {
#ifdef _WIN32
  u_long mode = on ? 1 : 0;
  ioctlsocket(s, FIONBIO, &mode);
#else
  int flags = fcntl(s, F_GETFL, 0);
  fcntl(s, F_SETFL, on ? (flags | O_NONBLOCK) : (flags & ~O_NONBLOCK));
#endif
}

void set_timeouts(sock_t s, int seconds) {
#ifdef _WIN32
  DWORD ms = seconds * 1000;
  setsockopt(s, SOL_SOCKET, SO_RCVTIMEO, (const char*)&ms, sizeof(ms));
  setsockopt(s, SOL_SOCKET, SO_SNDTIMEO, (const char*)&ms, sizeof(ms));
#else
  timeval tv{};
  tv.tv_sec = seconds;
  setsockopt(s, SOL_SOCKET, SO_RCVTIMEO, &tv, sizeof(tv));
  setsockopt(s, SOL_SOCKET, SO_SNDTIMEO, &tv, sizeof(tv));
#endif
}

// Connects with a timeout so a wrong address doesn't hang for a minute.
sock_t connect_to(const std::string& host, int port, std::string& err) {
  addrinfo hints{};
  hints.ai_family = AF_INET;
  hints.ai_socktype = SOCK_STREAM;
  addrinfo* res = nullptr;
  const std::string port_str = std::to_string(port);
  if (getaddrinfo(host.c_str(), port_str.c_str(), &hints, &res) != 0 || !res) {
    err = "Couldn't understand the address \"" + host + "\".";
    return (sock_t)-1;
  }
  sock_t s = socket(res->ai_family, res->ai_socktype, res->ai_protocol);
  if (!is_valid(s)) {
    freeaddrinfo(res);
    err = "Couldn't open a network socket.";
    return (sock_t)-1;
  }
  set_nonblocking(s, true);
  int rc = ::connect(s, res->ai_addr, (int)res->ai_addrlen);
  freeaddrinfo(res);
  bool ok = rc == 0;
  if (!ok) {
#ifdef _WIN32
    const bool in_progress = WSAGetLastError() == WSAEWOULDBLOCK;
#else
    const bool in_progress = errno == EINPROGRESS;
#endif
    if (in_progress) {
      fd_set wfds, efds;
      FD_ZERO(&wfds);
      FD_ZERO(&efds);
      FD_SET(s, &wfds);
      FD_SET(s, &efds);
      timeval tv{};
      tv.tv_sec = kConnectTimeoutSec;
      if (select((int)s + 1, nullptr, &wfds, &efds, &tv) > 0 && FD_ISSET(s, &wfds)) {
        int so_err = 0;
        socklen_t len = sizeof(so_err);
        getsockopt(s, SOL_SOCKET, SO_ERROR, (char*)&so_err, &len);
        ok = so_err == 0;
        if (!ok) {
#ifdef _WIN32
          const bool refused = so_err == WSAECONNREFUSED;
#else
          const bool refused = so_err == ECONNREFUSED;
#endif
          err = refused ? "The console refused the connection on port " + port_str +
                              ". Is the FTP server running (enable it in your homebrew enabler)?"
                        : "Couldn't reach " + host + ":" + port_str +
                              ". Check the IP address and that the console is on the same "
                              "network.";
        }
      } else {
        err = "No answer from " + host + ":" + port_str +
              ". Check the IP address and that the console is on the same network.";
      }
    } else {
      err = "Couldn't connect to " + host + ":" + port_str + ".";
    }
  }
  if (!ok) {
    CLOSESOCK(s);
    return (sock_t)-1;
  }
  set_nonblocking(s, false);
  set_timeouts(s, kIoTimeoutSec);
  int one = 1;
  setsockopt(s, IPPROTO_TCP, TCP_NODELAY, (const char*)&one, sizeof(one));
  return s;
}

bool send_all(sock_t s, const char* data, size_t len) {
  while (len > 0) {
    int n = send(s, data, (int)std::min<size_t>(len, 1 << 20), 0);
    if (n <= 0) {
      return false;
    }
    data += n;
    len -= n;
  }
  return true;
}

struct FileCloser {
  void operator()(FILE* f) const {
    if (f) {
      fclose(f);
    }
  }
};
using FilePtr = std::unique_ptr<FILE, FileCloser>;

FilePtr open_file(const std::filesystem::path& p, bool write) {
#ifdef _WIN32
  return FilePtr(_wfopen(p.wstring().c_str(), write ? L"wb" : L"rb"));
#else
  return FilePtr(fopen(p.string().c_str(), write ? "wb" : "rb"));
#endif
}

// Parses one line of a Unix style LIST ("drwxr-xr-x 1 root root 512 Jan 1 00:00 name").
bool parse_list_line(const std::string& line, FtpEntry& e) {
  if (line.size() < 10) {
    return false;
  }
  std::istringstream ss(line);
  std::string perms, links, owner, group, size, mon, day, timeyear;
  if (!(ss >> perms >> links >> owner >> group >> size >> mon >> day >> timeyear)) {
    return false;
  }
  std::string name;
  std::getline(ss, name);
  const auto start = name.find_first_not_of(' ');
  if (start == std::string::npos) {
    return false;
  }
  name = name.substr(start);
  if (perms[0] == 'l') {
    const auto arrow = name.find(" -> ");
    if (arrow != std::string::npos) {
      name = name.substr(0, arrow);
    }
  }
  if (name == "." || name == "..") {
    return false;
  }
  e.name = name;
  e.is_dir = perms[0] == 'd';
  e.size = strtoull(size.c_str(), nullptr, 10);
  return true;
}

}  // namespace

FtpClient::FtpClient() = default;

FtpClient::~FtpClient() {
  disconnect();
}

bool FtpClient::fail(const std::string& what) {
  m_error = what;
  if (!m_reply.empty()) {
    m_error += " (server said: " + m_reply + ")";
  }
  return false;
}

bool FtpClient::connect(const std::string& host,
                        int port,
                        const std::string& user,
                        const std::string& pass) {
  disconnect();
  m_error.clear();
  m_reply.clear();
  m_pending.clear();
  std::string err;
  sock_t s = connect_to(host, port, err);
  if (!is_valid(s)) {
    m_error = err;
    return false;
  }
  m_ctrl = (std::intptr_t)s;
  m_host = host;
  int code = read_reply();
  if (code != 220) {
    disconnect();
    return fail("That doesn't look like an FTP server.");
  }
  m_welcome = m_reply;
  code = command("USER " + user);
  if (code == 331) {
    code = command("PASS " + pass);
  }
  if (code != 230 && code != 202) {
    disconnect();
    return fail("The FTP server didn't accept the login.");
  }
  if (command("TYPE I") != 200) {
    disconnect();
    return fail("The FTP server can't do binary transfers.");
  }
  return true;
}

void FtpClient::disconnect() {
  if (m_ctrl != -1) {
    const char quit[] = "QUIT\r\n";
    send(to_sock(m_ctrl), quit, sizeof(quit) - 1, 0);
    CLOSESOCK(to_sock(m_ctrl));
    m_ctrl = -1;
  }
}

int FtpClient::read_reply() {
  // Replies are "NNN text" or a multi-line "NNN-text ... NNN text".
  std::string first_code;
  std::string text;
  while (true) {
    size_t nl;
    while ((nl = m_pending.find('\n')) == std::string::npos) {
      char buf[2048];
      int n = recv(to_sock(m_ctrl), buf, sizeof(buf), 0);
      if (n <= 0) {
        m_reply = "connection lost";
        CLOSESOCK(to_sock(m_ctrl));
        m_ctrl = -1;
        return -1;
      }
      m_pending.append(buf, n);
    }
    std::string line = m_pending.substr(0, nl);
    m_pending.erase(0, nl + 1);
    if (!line.empty() && line.back() == '\r') {
      line.pop_back();
    }
    if (first_code.empty()) {
      if (line.size() < 3) {
        continue;
      }
      first_code = line.substr(0, 3);
    }
    if (line.size() >= 4 && line.compare(0, 3, first_code) == 0) {
      text += (text.empty() ? "" : "\n") + line.substr(4);
      if (line[3] == ' ') {
        break;
      }
    } else {
      text += (text.empty() ? "" : "\n") + line;
    }
  }
  m_reply = text;
  return atoi(first_code.c_str());
}

int FtpClient::command(const std::string& cmd) {
  if (m_ctrl == -1) {
    m_reply = "not connected";
    return -1;
  }
  const std::string line = cmd + "\r\n";
  if (!send_all(to_sock(m_ctrl), line.data(), line.size())) {
    m_reply = "connection lost";
    return -1;
  }
  return read_reply();
}

std::intptr_t FtpClient::open_passive() {
  if (command("PASV") != 227) {
    fail("The FTP server wouldn't open a data connection.");
    return -1;
  }
  // "Entering Passive Mode (h1,h2,h3,h4,p1,p2)". Console FTP servers sometimes report a wrong or
  // zero address here, so only the port is used, with the address we're already connected to.
  const auto open = m_reply.find('(');
  int h[4], p[2];
  if (open == std::string::npos || sscanf(m_reply.c_str() + open + 1, "%d,%d,%d,%d,%d,%d", &h[0],
                                          &h[1], &h[2], &h[3], &p[0], &p[1]) != 6) {
    fail("Couldn't read the FTP server's data port.");
    return -1;
  }
  std::string err;
  sock_t s = connect_to(m_host, p[0] * 256 + p[1], err);
  if (!is_valid(s)) {
    fail(err);
    return -1;
  }
  return (std::intptr_t)s;
}

bool FtpClient::noop() {
  return command("NOOP") == 200;
}

bool FtpClient::list(const std::string& dir, std::vector<FtpEntry>& out) {
  out.clear();
  std::intptr_t data = open_passive();
  if (data == -1) {
    return false;
  }
  int code = command("LIST " + dir);
  if (code != 150 && code != 125) {
    CLOSESOCK(to_sock(data));
    return fail("Couldn't list " + dir + ".");
  }
  std::string text;
  char buf[16384];
  int n;
  while ((n = recv(to_sock(data), buf, sizeof(buf), 0)) > 0) {
    text.append(buf, n);
  }
  CLOSESOCK(to_sock(data));
  code = read_reply();
  if (code != 226 && code != 250) {
    return fail("Listing " + dir + " didn't finish.");
  }
  std::istringstream ss(text);
  std::string line;
  while (std::getline(ss, line)) {
    if (!line.empty() && line.back() == '\r') {
      line.pop_back();
    }
    FtpEntry e;
    if (parse_list_line(line, e)) {
      out.push_back(e);
    }
  }
  return true;
}

bool FtpClient::dir_exists(const std::string& dir) {
  if (command("CWD " + dir) != 250) {
    return false;
  }
  command("CWD /");
  return true;
}

bool FtpClient::make_dirs(const std::string& dir) {
  std::string path;
  size_t pos = 0;
  while (pos < dir.size()) {
    size_t next = dir.find('/', pos + 1);
    if (next == std::string::npos) {
      next = dir.size();
    }
    path = dir.substr(0, next);
    pos = next;
    if (path.empty() || path == "/") {
      continue;
    }
    if (!dir_exists(path)) {
      const int code = command("MKD " + path);
      if (code != 257 && !dir_exists(path)) {
        return fail("Couldn't create the folder " + path + " on the console.");
      }
    }
  }
  return true;
}

bool FtpClient::upload(const std::filesystem::path& local_path,
                       const std::string& remote_path,
                       const Progress& cb) {
  FilePtr f = open_file(local_path, false);
  if (!f) {
    m_reply.clear();
    return fail("Couldn't open " + local_path.string() + ".");
  }
  std::intptr_t data = open_passive();
  if (data == -1) {
    return false;
  }
  int code = command("STOR " + remote_path);
  if (code != 150 && code != 125) {
    CLOSESOCK(to_sock(data));
    return fail("The console wouldn't accept " + remote_path + ".");
  }
  std::vector<char> buf(kChunk);
  uint64_t done = 0;
  bool ok = true;
  bool cancelled = false;
  size_t n;
  while ((n = fread(buf.data(), 1, buf.size(), f.get())) > 0) {
    if (!send_all(to_sock(data), buf.data(), n)) {
      ok = false;
      break;
    }
    done += n;
    if (cb && !cb(done)) {
      cancelled = true;
      break;
    }
  }
  CLOSESOCK(to_sock(data));
  code = read_reply();
  if (cancelled) {
    m_reply.clear();
    return fail("Cancelled.");
  }
  if (!ok || (code != 226 && code != 250)) {
    return fail("Sending " + remote_path + " failed.");
  }
  return true;
}

bool FtpClient::download(const std::string& remote_path,
                         const std::filesystem::path& local_path,
                         const Progress& cb) {
  std::intptr_t data = open_passive();
  if (data == -1) {
    return false;
  }
  int code = command("RETR " + remote_path);
  if (code != 150 && code != 125) {
    CLOSESOCK(to_sock(data));
    return fail("Couldn't read " + remote_path + " from the console.");
  }
  FilePtr f = open_file(local_path, true);
  if (!f) {
    CLOSESOCK(to_sock(data));
    read_reply();
    m_reply.clear();
    return fail("Couldn't write " + local_path.string() + ".");
  }
  std::vector<char> buf(kChunk);
  uint64_t done = 0;
  bool ok = true;
  int n;
  while ((n = recv(to_sock(data), buf.data(), (int)buf.size(), 0)) > 0) {
    if (fwrite(buf.data(), 1, n, f.get()) != (size_t)n) {
      ok = false;
      break;
    }
    done += n;
    if (cb && !cb(done)) {
      ok = false;
      break;
    }
  }
  CLOSESOCK(to_sock(data));
  code = read_reply();
  if (!ok || (code != 226 && code != 250)) {
    return fail("Reading " + remote_path + " failed.");
  }
  return true;
}

bool FtpClient::remove_file(const std::string& remote_path) {
  return command("DELE " + remote_path) == 250;
}

}  // namespace console_setup
