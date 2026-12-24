#pragma once

#include <string>

#include "ps4_disc_copy.h"

// The title screen for the three games: shows which ones are installed under root, starts one, or
// installs one that isn't there. Its data is made from the player's own disc, so nothing can be
// downloaded: the launcher copies the disc in the PS4's drive and builds the game from the copy
// (ps4_game_builder.h), for the games that have an archive in tools. The others are built on a PC.
//
// After a build the app has to start again before it can run a game: then this writes the choice to
// <root>/start-next.txt, which main() reads, and doesn't return.
//
// initial_game is selected first; an empty string selects the first installed game. With
// show_install, its install steps are already open. Returns the game to start (jak1, jak2 or
// jak3), or an empty string when the app should close.
//
// SDL's video and gamepad subsystems are left running for the game (see the end of the .cpp).
std::string ps4_run_launcher(const std::string& root,
                             const std::string& initial_game,
                             bool show_install,
                             const DiscPaths& disc_paths = {},
                             const std::string& tools = "/app0/build");
