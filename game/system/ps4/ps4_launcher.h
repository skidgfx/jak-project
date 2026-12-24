#pragma once

#include <string>

#include "ps4_disc_copy.h"

// The title screen for the three games: shows which ones are installed under root, starts one, or
// explains how to install one that isn't there (its data is built from the player's own disc on a
// PC, so nothing can be downloaded). It can also copy the disc in the PS4's drive, for that PC to
// build from.
//
// initial_game is selected first; an empty string selects the first installed game. With
// show_install, its install steps are already open. Returns the game to start (jak1, jak2 or
// jak3), or an empty string when the app should close.
//
// SDL's video and gamepad subsystems are left running for the game (see the end of the .cpp).
std::string ps4_run_launcher(const std::string& root,
                             const std::string& initial_game,
                             bool show_install,
                             const DiscPaths& disc_paths = {});
