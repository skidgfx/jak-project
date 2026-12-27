#pragma once

/*!
 * @file frame_timer.h
 * Measures the frames for the game, in place of a timer of the PS2.
 *
 * At the start of each frame, the game looks at how much time passed and moves everything by a
 * whole number of 60ths of a second. It always rounds up, because on a PS2 or a fast PC a frame
 * takes a hair more or less than a multiple of that. That's not the case on the PS Vita, where it
 * would make everything too fast, and jump between two speeds.
 */

#include "common/common_types.h"

namespace vita_frame_timer {

/*!
 * Call this when a new frame starts. Decides how many 60ths of a second the last one took.
 */
void next_frame();

/*!
 * The value of the timer, in the same unit as read_ee_timer. Only changes in next_frame.
 */
u64 read();

}  // namespace vita_frame_timer
