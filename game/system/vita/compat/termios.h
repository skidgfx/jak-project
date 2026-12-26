#pragma once
// The Vita has no terminals, so all of these functions fail.
#include <errno.h>

typedef unsigned int tcflag_t;
typedef unsigned char cc_t;
typedef unsigned int speed_t;

struct termios {
  tcflag_t c_iflag, c_oflag, c_cflag, c_lflag;
  cc_t c_cc[32];
};

enum { BRKINT = 2, ICRNL = 0400, INPCK = 020, ISTRIP = 040, IXON = 02000, OPOST = 1, ONLCR = 4 };
enum { CS8 = 060, ECHO = 010, ICANON = 2, IEXTEN = 0100000, ISIG = 1 };
enum { VTIME = 5, VMIN = 6, TCSANOW = 0, TCSADRAIN = 1, TCSAFLUSH = 2 };

static inline int tcgetattr(int fd, struct termios* t) {
  (void)fd;
  (void)t;
  errno = ENOTTY;
  return -1;
}

static inline int tcsetattr(int fd, int action, const struct termios* t) {
  (void)fd;
  (void)action;
  (void)t;
  errno = ENOTTY;
  return -1;
}
