/*!
 * @file posix_stubs.c
 * POSIX functions which newlib declares but the Vita doesn't have. They always fail, because the
 * features that use them (subprocesses, shared libraries) aren't available either.
 */

#include <errno.h>
#include <signal.h>
#include <stdio.h>

#include <sys/stat.h>
#include <sys/types.h>

FILE* popen(const char* command, const char* mode) {
  (void)command;
  (void)mode;
  errno = ENOSYS;
  return NULL;
}

int pclose(FILE* file) {
  (void)file;
  errno = ENOSYS;
  return -1;
}

int execvp(const char* file, char* const argv[]) {
  (void)file;
  (void)argv;
  errno = ENOSYS;
  return -1;
}

pid_t waitpid(pid_t pid, int* status, int options) {
  (void)pid;
  (void)status;
  (void)options;
  errno = ENOSYS;
  return -1;
}

void* dlopen(const char* name, int flags) {
  (void)name;
  (void)flags;
  return NULL;
}

void* dlsym(void* handle, const char* name) {
  (void)handle;
  (void)name;
  return NULL;
}

int dlclose(void* handle) {
  (void)handle;
  return -1;
}

int sigaction(int signal, const struct sigaction* action, struct sigaction* old) {
  (void)signal;
  (void)action;
  (void)old;
  errno = ENOSYS;
  return -1;
}

int lockf(int fd, int command, off_t length) {
  (void)fd;
  (void)command;
  (void)length;
  errno = ENOSYS;
  return -1;
}

mode_t umask(mode_t mask) {
  (void)mask;
  return 0;
}

// Each newlib function already locks the file, so only the output of several calls can mix.
void flockfile(FILE* file) {
  (void)file;
}

void funlockfile(FILE* file) {
  (void)file;
}
