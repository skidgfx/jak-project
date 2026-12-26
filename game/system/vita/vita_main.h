#pragma once

/*!
 * @file vita_main.h
 * Setup of gk on the PlayStation Vita.
 */

#include <string>
#include <vector>

/*!
 * Show the log on the screen and write it to OG_CONSOLE_DATA_ROOT/log.txt.
 */
void vita_init_log();

/*!
 * Stop showing the log on the screen, before the renderer uses it.
 */
void vita_stop_screen_log();

/*!
 * Show an error message instead of the game, and stop the calling thread.
 */
[[noreturn]] void vita_show_error(const char* message);

/*!
 * The command line arguments, from OG_CONSOLE_DATA_ROOT/gk-args.txt or the defaults.
 */
std::vector<std::string> vita_get_args();

/*!
 * Allocate a large block of zeroed memory. Returns nullptr on failure.
 */
void* vita_alloc_memory(const char* name, size_t size);
