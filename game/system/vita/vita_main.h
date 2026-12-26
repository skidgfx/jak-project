#pragma once

/*!
 * @file vita_main.h
 * Setup of gk on the PlayStation Vita.
 */

#include <string>
#include <vector>

/*!
 * Show the log on the screen and write it to OG_CONSOLE_DATA_ROOT/log.txt. While there's no
 * renderer for the Vita, this is all that's displayed.
 */
void vita_init_log();

/*!
 * The command line arguments, from OG_CONSOLE_DATA_ROOT/gk-args.txt or the defaults.
 */
std::vector<std::string> vita_get_args();

/*!
 * Allocate a large block of zeroed memory. Returns nullptr on failure.
 */
void* vita_alloc_memory(const char* name, size_t size);
