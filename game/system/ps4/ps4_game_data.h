#pragma once

#include <string>

// Where each game's data lives on the console. Every game has its own folder under
// OG_CONSOLE_DATA_ROOT, so installing or updating one never touches another:
//
//   <root>/<game>/data/out/<game>/iso/KERNEL.CGO, ...
//
// The first release had only Jak 1, in <root>/data. ps4_migrate_legacy_data moves it.
// (Settings and saves are already kept per game, in <root>/user/OpenGOAL/<game>.)

// Moves Jak 1's data from <root>/data to <root>/jak1/data. Does nothing when there is nothing to
// move or jak1's folder already has something in it.
void ps4_migrate_legacy_data(const std::string& root);

// The data folder to run game from: its own folder, or the old <root>/data when Jak 1 is still
// complete there and not in its own folder (the move failed, or a new copy is half sent).
std::string ps4_game_data_dir(const std::string& root, const std::string& game);

// Whether game has built data; if not, *missing (optional) is the first file that isn't there.
bool ps4_game_installed(const std::string& root,
                        const std::string& game,
                        std::string* missing = nullptr);
