#include "frame_timer.h"

#include <algorithm>
#include <cmath>

#include "common/util/Timer.h"

namespace vita_frame_timer {

namespace {
constexpr double kFrameSeconds = 1. / 60.;
constexpr u64 kTicksPerFrame = 300'000'000 / 60;

// only used from the game's thread
Timer g_timer;
double g_rest = 0;  // the time that the game is behind (or ahead, if negative), in frames
u64 g_ticks = 0;
}  // namespace

void next_frame() {
  const double frames = g_timer.getSeconds() / kFrameSeconds + g_rest;
  g_timer.start();
  const double rounded = std::max(1., std::round(frames));
  // don't try to catch up after a long frame
  g_rest = std::clamp(frames - rounded, -0.5, 0.5);
  // The game rounds up, so half a frame less gives the right number.
  g_ticks += (u64)rounded * kTicksPerFrame - kTicksPerFrame / 2;
}

u64 read() {
  return g_ticks;
}

}  // namespace vita_frame_timer
