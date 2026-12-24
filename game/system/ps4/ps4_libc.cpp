// PS4: C library functions that count on Linux's behavior. gk links with --wrap for them
// (game/CMakeLists.txt).
#include <unistd.h>

#include <sys/stat.h>

extern "C" {
// The C library's remove() tries unlink() and takes EISDIR to mean a folder. The PS4's kernel says
// EPERM there, as FreeBSD does, so no folder was ever removed (std::filesystem's too).
int __wrap_remove(const char* path) {
  struct stat st;
  if (lstat(path, &st) != 0) {
    return -1;
  }
  return S_ISDIR(st.st_mode) ? rmdir(path) : unlink(path);
}
}
