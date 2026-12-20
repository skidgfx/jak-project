#pragma once

#include <string>

// Whether OG_CONSOLE_DATA_ROOT/data has the built game data for game_name (jak1, ...); if not,
// *missing is the first file that isn't there.
bool ps4_game_data_present(const std::string& game_name, std::string* missing);

// Shows how to build and copy the game data, with a QR code to the project page, until the player
// presses Cross or closes the app.
void ps4_show_missing_data_screen(const std::string& game_name, const std::string& missing);
