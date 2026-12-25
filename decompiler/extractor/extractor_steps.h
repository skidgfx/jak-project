#pragma once

#include <functional>
#include <string>

#include "decompiler/extractor/extractor_util.h"
#include "goalc/emitter/InstructionSet.h"

// The two long steps of the extractor, on the files of a disc in a folder and in the project
// folder that file_util::setup_project_path set. The extractor program runs them, and the PS4
// build's launcher (game/system/ps4/ps4_game_builder.cpp).

// Unpacks the assets into decompiler_out/<data_subfolder> and out/<game>/fr3.
ExtractorErrorCode decompile(const fs::path& in_folder,
                             const std::string& data_subfolder,
                             const std::string& config_override);

// How far compile() is: done of total build steps, and the file that is next.
using CompileProgress = std::function<void(int done, int total, const std::string& next)>;

// Compiles the game into out/<game>/iso. Throws if a file can't be built. Without example_level, it
// leaves out Jak 1's example custom level, which needs more memory than all the rest.
ExtractorErrorCode compile(const fs::path& iso_data_path,
                           const std::string& data_subfolder,
                           emitter::InstructionSet instr_set,
                           const CompileProgress& progress = {},
                           bool example_level = true);
