/*!
 * @file main.cpp
 * Main for the game. Launches the runtime.
 */

#define STBI_WINDOWS_UTF8

#include <algorithm>
#include <fstream>
#include <string>

#include "runtime.h"

#include "common/global_profiler/GlobalProfiler.h"
#include "common/log/log.h"
#include "common/util/FileUtil.h"
#include "common/util/dialogs.h"
#include "common/util/os.h"
#include "common/util/term_util.h"
#include "common/util/unicode_util.h"
#include "common/versions/versions.h"

#include "game/common/game_common_types.h"
#include "graphics/gfx_test.h"

#include "third-party/CLI11.hpp"

#ifdef OG_PLATFORM_PS4
#include <cstdlib>

#include <sys/stat.h>
void ps4_sync_stats_start();  // system/ps4/ps4_diag.cpp
#include "game/system/ps4/ps4_game_data.h"
#include "game/system/ps4/ps4_launcher.h"
#endif

#ifdef _WIN32
extern "C" {
__declspec(dllexport) unsigned long NvOptimusEnablement = 0x00000001;
__declspec(dllexport) int AmdPowerXpressRequestHighPerformance = 1;
}
#endif

/*!
 * Set up logging system to log to file.
 * @param verbose : should we print debug-level messages to stdout?
 */
void setup_logging(const std::string& game_name, bool verbose, bool disable_ansi_colors) {
  lg::set_file(game_name);
  if (verbose) {
    lg::set_file_level(lg::level::debug);
    lg::set_stdout_level(lg::level::debug);
    lg::set_flush_level(lg::level::debug);
  } else {
    lg::set_file_level(lg::level::debug);
    lg::set_stdout_level(lg::level::info);
    lg::set_flush_level(lg::level::warn);
  }
  if (disable_ansi_colors) {
    lg::disable_ansi_colors();
  }
  lg::initialize();
}

std::string game_arg_documentation() {
  // clang-format off
  std::string output = fmt::format(fmt::emphasis::bold, "Game Args (passed through to the game runtime after '--')\n");
  output += fmt::format(fmt::fg(fmt::color::gray), "Order matters, some args will negate others (see kmachine.cpp for details)\n");
  output += fmt::format(fmt::fg(fmt::color::gray), "Args with `*` are not well supported\n\n");
  // Common args
  output += fmt::format(fmt::emphasis::bold, "Common:\n");
  output += "  -cd          * Use the DVD drive for everything. This is how the game runs in retail\n";
  output += "  -cddata      * Use the DVD drive for everything but IOP modules\n";
  output += "  -deviso      * One of two modes for testing without the need for DVDs\n";
  output += "  -fakeiso       The other of two modes for testing without the need for DVDs\n";
  output += "  -boot          Used to set GOAL up for running the game in retail mode\n";
  output += "  -debug         Used to set GOAL up for debugging/development\n";
  output += "  -debug-mem     Used to set up GOAL in debug mode, but not to load debug-segments\n";
  output += "  -nokernel      An added mode to allow booting without a KERNEL.CGO for testing\n";
  output += "  -level [name]  Used to inform the game to boot a specific level the default level is `#f`\n";
  // Jak 1 Related
  output += fmt::format(fmt::emphasis::bold | fmt::fg(fmt::color::orange), "Jak 1:\n");
  output += "  -demo          Boot the game in demo mode\n";
  // Jak 2 only
  output += fmt::format(fmt::emphasis::bold | fmt::fg(fmt::color::purple), "Jak 2:\n");
  output += "  -demo          Boot the game in demo mode\n";
  output += "  -kiosk         Boot the game in kiosk demo mode\n";
  output += "  -preview       Boot the game in preview demo mode\n";
  output += "  -debug-boot    Used to boot the game in retail mode, but with debug segments\n";
  output += "  -user [name]   Specify the debugging username, the default is `unknown`\n";
  output += "  -art [name]    Specify the art-group name to set `DebugBootArtGroup`, there is no default\n";
  // clang-format on
  return output;
}

/*!
 * Entry point for the game.
 */
int main(int argc, char** argv) {
  ArgumentGuard u8_guard(argc, argv);

  // CLI flags
  bool show_version = false;
  std::string game_name = "jak1";
  bool verbose_logging = false;
  bool disable_avx2 = false;
  bool disable_display = false;
  bool enable_profiling = false;
  bool enable_portable = false;
  bool disable_save_location_override = false;
  std::string profile_until_event = "";
  std::string gpu_test = "";
  std::string gpu_test_out_path = "";
  int port_number = -1;
  fs::path project_path_override;
  fs::path user_config_dir_override;
  std::vector<std::string> game_args;
  CLI::App app{"OpenGOAL Game Runtime"};
  app.add_flag("--version", show_version, "Display the built revision");
  app.add_option("-g,--game", game_name, "The game name: 'jak1' or 'jak2'");
  app.add_flag("-v,--verbose", verbose_logging, "Enable verbose logging on stdout");
  app.add_flag(
      "--port", port_number,
      "Specify port number for listener connection (default is 8112 for Jak 1 and 8113 for Jak 2)");
  app.add_flag("--no-avx2", disable_avx2, "Disable AVX2 for testing");
  app.add_flag("--no-display", disable_display, "Disable video display");
  app.add_flag("--profile", enable_profiling, "Enables profiling immediately from startup");
  app.add_flag("--portable", enable_portable,
               "Save settings and saves relative to the game's executable, takes precedence over "
               "--config-path");
  app.add_flag("--disable_save_location_override", disable_save_location_override,
               "If --config-path is provided along with this flag, saves will still be loaded and "
               "stored to the default location");
  app.add_option("--profile-until-event", profile_until_event,
                 "Stops recording profile events once an event with this name is seen");
  app.add_option("--gpu-test", gpu_test,
                 "Tests for minimum graphics requirements.  Valid Options are: [opengl]");
  app.add_option("--gpu-test-out-path", gpu_test_out_path,
                 "Where to store the gpu test result file");
  app.add_option("--proj-path", project_path_override,
                 "Specify the location of the 'data/' folder");
  app.add_option("--config-path", user_config_dir_override,
                 "Override the location where all user configuration and saves are saved");
  app.footer(game_arg_documentation());
  app.add_option("Game Args", game_args,
                 "Remaining arguments (after '--') that are passed-through to the game itself");
  define_common_cli_arguments(app);
  app.allow_extras();
#ifdef OG_PLATFORM_PLAYSTATION
  // A console starts the program with no arguments. Take them from
  // OG_CONSOLE_DATA_ROOT/gk-args.txt when it exists (the same arguments as on a PC, e.g.
  // "-g jak1 -- -boot"), otherwise boot without the REPL the game picked in the launcher.
  bool console_launcher = false;
#ifdef OG_PLATFORM_PS4
  // Mesa keeps compiled shaders here, so later launches skip the compile stutter.
  mkdir((std::string(OG_CONSOLE_DATA_ROOT) + "/shader-cache").c_str(), 0777);
  setenv("MESA_SHADER_CACHE_DIR", (std::string(OG_CONSOLE_DATA_ROOT) + "/shader-cache").c_str(), 0);
  ps4_sync_stats_start();
#endif
  std::vector<std::string> console_args = {argc > 0 ? argv[0] : "gk"};
  if (argc <= 1) {
    std::ifstream args_file(std::string(OG_CONSOLE_DATA_ROOT) + "/gk-args.txt");
    std::string word;
    while (args_file >> word) {
      console_args.push_back(word);
    }
#ifdef OG_PLATFORM_PS4
    // The launcher built a game and started the app again to run it (ps4_launcher.cpp).
    const std::string next_path = std::string(OG_CONSOLE_DATA_ROOT) + "/start-next.txt";
    std::string next_game;
    std::ifstream(next_path) >> next_game;
    remove(next_path.c_str());
    if (console_args.size() == 1 && ps4_game_installed(OG_CONSOLE_DATA_ROOT, next_game)) {
      console_args.insert(console_args.end(), {"-g", next_game, "--", "-boot"});
      if (next_game != "jak1") {
        console_args.push_back("-fakeiso");  // see below
      }
    }
#endif
    if (console_args.size() == 1) {
      console_args.insert(console_args.end(), {"-g", "jak1", "--", "-boot"});
      console_launcher = true;
    }
  } else {
    console_args.assign(argv, argv + argc);
  }
  std::vector<char*> console_argv;
  for (auto& arg : console_args) {
    console_argv.push_back(arg.data());
  }
  console_argv.push_back(nullptr);
  argc = (int)console_args.size();
  argv = console_argv.data();
#endif
  CLI11_PARSE(app, argc, argv);

  // Log the version the game is compiled against so we don't have to guess
  lg::info("Compiled Version: {}", build_revision());

  // Override the user's config dir, potentially (either because it was explicitly provided
  // or because it's portable mode)
  if (enable_portable) {
    lg::info("Portable mod enabled");
    user_config_dir_override = fs::path(file_util::get_current_executable_path()).parent_path();
  }
  if (!user_config_dir_override.empty()) {
    lg::info("Overriding config directory with: {}", user_config_dir_override.string());
    file_util::override_user_config_dir(user_config_dir_override, !disable_save_location_override);
  }

  if (show_version) {
    lg::print("{}", build_revision());
    return 0;
  }

  if (!gpu_test.empty() && !gpu_test_out_path.empty()) {
    const auto output = tests::run_gpu_test(gpu_test);
    json data = output;
    try {
      file_util::write_text_file(gpu_test_out_path, data.dump(2));
    } catch (std::exception& e) {
      return 1;
    }
    return 0;
  }

  prof().set_enable(enable_profiling);
  prof().set_waiting_for_event(profile_until_event);

#ifdef OG_PLATFORM_PS4
  // The title screen for the three games. Arguments that name a game skip it, unless that game's
  // data isn't on the console (it's built from the player's own disc on a PC): then it opens on
  // how to install it, instead of failing on a black screen.
  if (project_path_override.empty()) {
    const std::string root = OG_CONSOLE_DATA_ROOT;
    ps4_migrate_legacy_data(root);
    if (console_launcher || !ps4_game_installed(root, game_name)) {
      game_name = ps4_run_launcher(root, console_launcher ? "" : game_name, !console_launcher);
      if (game_name.empty()) {
        return 0;
      }
      // Jak II and Jak 3 default to reading a DVD, which stops them at boot. Jak 1 doesn't.
      if (game_name != "jak1" &&
          std::find(game_args.begin(), game_args.end(), "-fakeiso") == game_args.end()) {
        game_args.push_back("-fakeiso");
      }
    }
    project_path_override = ps4_game_data_dir(root, game_name);
  }
#endif

  // Create struct with all non-kmachine handled args to pass to the runtime
  GameLaunchOptions game_options;
  game_options.disable_display = disable_display;
  game_options.game_version = game_name_to_version(game_name);
  game_options.server_port =
      port_number == -1 ? DECI2_PORT - 1 + (int)game_options.game_version : port_number;

  // Figure out if the CPU has AVX2 to enable higher performance AVX2 versions of functions.
  setup_cpu_info();
  // If the CPU doesn't have AVX, GOAL code won't work and we exit.
  if (!get_cpu_info().has_avx) {
// Check if we are on a modern enough version of macOS so that AVX can be
// emulated via rosetta
#ifdef __APPLE__
    auto macos_major_version = get_macos_major_version();
    if (macos_major_version < 15.0) {
      lg::info(
          "Your CPU does not support AVX. But the newer version of Rosetta supports it, update to "
          "atleast Sequoia to run OpenGOAL!");
      dialogs::create_error_message_dialog(
          "Unmet Requirements",
          "Your CPU does not support AVX. But the newer version of Rosetta supports it, update to "
          "atleast Sequoia to run OpenGOAL!");
      return -1;
    }
#else
    lg::info("Your CPU does not support AVX, which is required for OpenGOAL.");
    dialogs::create_error_message_dialog(
        "Unmet Requirements", "Your CPU does not support AVX, which is required for OpenGOAL.");
    return -1;
#endif
  }

  // set up file paths for resources. This is the full repository when developing, and the data
  // directory (a subset of the full repo) in release versions
  if (project_path_override.empty()) {
    lg::info("No project path provided, looking for data/ folder in current directory");
    if (!file_util::setup_project_path({})) {
      return 1;
    }
  } else if (!file_util::setup_project_path(project_path_override)) {
    return 1;
  }

  if (disable_avx2) {
    // for debugging the non-avx2 code paths, there's a flag to manually disable.
    lg::info("Note: AVX2 code has been manually disabled.");
    get_cpu_info().has_avx2 = false;
  }

#ifndef __AVX2__
  if (get_cpu_info().has_avx2) {
    // printf("Note: your CPU supports AVX2, but this build was not compiled with AVX2 support\n");
    get_cpu_info().has_avx2 = false;
  }
#endif

  if (get_cpu_info().has_avx2) {
    lg::info("AVX2 mode enabled");
  } else {
    lg::info("AVX2 mode disabled");
  }

  try {
    setup_logging(game_name, verbose_logging, _cli_flag_disable_ansi);
  } catch (const std::exception& e) {
    lg::error("Failed to setup logging: {}", e.what());
    return 1;
  }

  bool force_debug_next_time = false;
  bool force_retail_next_time = false;
  // always start with an empty arg, as internally kmachine starts at `1` not `0`
  std::vector<const char*> arg_ptrs = {""};
  for (auto& str : game_args) {
    arg_ptrs.push_back(str.data());
  }

  while (true) {
    if (force_debug_next_time) {
      // I'd like to check and not add duplicates, unfortunately since the game
      // cares about ordering...that's likely error prone if the user passed args in the wrong order
      // ie. -debug -boot (we'd skip adding things, but the order would be wrong).
      game_args.push_back("-boot");
      game_args.push_back("-debug");
      force_debug_next_time = false;
      arg_ptrs = {""};  // see above for rationale
      for (auto& str : game_args) {
        arg_ptrs.push_back(str.data());
      }
    }
    if (force_retail_next_time) {
      force_retail_next_time = false;
      arg_ptrs = {""};  // see above for rationale
      for (auto& str : game_args) {
        if (str != "-debug") {
          arg_ptrs.push_back(str.data());
        }
      }
    }

    // run the runtime in a loop so we can reset the game and have it restart cleanly
    lg::info("OpenGOAL Runtime {}.{}", versions::GOAL_VERSION_MAJOR, versions::GOAL_VERSION_MINOR);
    try {
      MasterExit = RuntimeExitStatus::RUNNING;
      auto exit_status = exec_runtime(game_options, arg_ptrs.size(), arg_ptrs.data());
      switch (exit_status) {
        case RuntimeExitStatus::EXIT:
          return 0;
        case RuntimeExitStatus::RESTART_RUNTIME:
        case RuntimeExitStatus::RUNNING:
          break;
        case RuntimeExitStatus::RESTART_IN_DEBUG:
          force_debug_next_time = true;
          break;
        case RuntimeExitStatus::RESTART_IN_RETAIL:
          force_retail_next_time = true;
          break;
      }
    } catch (std::exception& ex) {
      lg::error("Unexpected exception occurred - {}", ex.what());
      throw ex;
    }
  }
  return 0;
}
