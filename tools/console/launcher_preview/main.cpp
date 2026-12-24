// Runs the PS4 launcher on a PC, on a folder laid out like /data/opengoal on the console:
//
//   launcher_preview <root> [buttons] [game]
//
// buttons is a comma-separated list pressed on a virtual controller, one a second, the way the
// PS4's own controller reaches SDL (game/system/ps4/SDL_ps4video.c): left, right, stick-left,
// stick-right, cross, circle, triangle, square, wait, or quit (close the app). With game, the
// launcher opens on that game's install steps. Prints the choice, then makes a second window, GL
// context and controller as the game does, to check the handover.
//
// The disc is looked for in $OG_DISC_MOUNT (a folder with a disc's files, instead of /mnt/disc) and
// $OG_DISC_DEVICE (an .iso file, instead of /dev/cd0), and the build files in $OG_BUILD_DATA (a
// folder with make-build-data.sh's archives, instead of /app0/build).
#include <atomic>
#include <chrono>
#include <cstdio>
#include <cstdlib>
#include <sstream>
#include <string>
#include <thread>
#include <vector>

#include "game/system/ps4/ps4_game_data.h"
#include "game/system/ps4/ps4_launcher.h"

#include "third-party/SDL/include/SDL3/SDL.h"

int main(int argc, char** argv) {
  if (argc < 2) {
    printf("usage: launcher_preview <root> [buttons] [game]\n");
    return 1;
  }
  const std::string root = argv[1];
  std::vector<std::string> buttons;
  std::stringstream list(argc > 2 ? argv[2] : "");
  for (std::string b; std::getline(list, b, ',');) {
    buttons.push_back(b);
  }

  // The controller belongs to the system on the PS4: it is there before the launcher starts.
  SDL_Init(SDL_INIT_GAMEPAD);
  SDL_VirtualJoystickDesc desc;
  SDL_INIT_INTERFACE(&desc);
  desc.type = SDL_JOYSTICK_TYPE_GAMEPAD;
  desc.naxes = SDL_GAMEPAD_AXIS_COUNT;
  desc.nbuttons = SDL_GAMEPAD_BUTTON_DPAD_RIGHT + 1;
  desc.name = "PS4 Controller";
  SDL_Joystick* joystick = nullptr;
  if (!buttons.empty()) {
    joystick = SDL_OpenJoystick(SDL_AttachVirtualJoystick(&desc));
  }
  std::atomic<bool> stop{false};
  std::thread presser([&]() {
    auto sleep = [](int ms) { std::this_thread::sleep_for(std::chrono::milliseconds(ms)); };
    for (const auto& b : buttons) {
      sleep(900);
      if (stop) {
        return;
      }
      if (b == "stick-left" || b == "stick-right") {
        SDL_SetJoystickVirtualAxis(joystick, SDL_GAMEPAD_AXIS_LEFTX,
                                   b == "stick-left" ? -32000 : 32000);
        sleep(100);
        SDL_SetJoystickVirtualAxis(joystick, SDL_GAMEPAD_AXIS_LEFTX, 0);
      } else if (b == "quit") {
        SDL_Event e{};
        e.type = SDL_EVENT_QUIT;
        SDL_PushEvent(&e);
      } else if (b != "wait") {
        const int button = b == "left"       ? SDL_GAMEPAD_BUTTON_DPAD_LEFT
                           : b == "right"    ? SDL_GAMEPAD_BUTTON_DPAD_RIGHT
                           : b == "cross"    ? SDL_GAMEPAD_BUTTON_SOUTH
                           : b == "triangle" ? SDL_GAMEPAD_BUTTON_NORTH
                           : b == "square"   ? SDL_GAMEPAD_BUTTON_WEST
                                             : SDL_GAMEPAD_BUTTON_EAST;
        SDL_SetJoystickVirtualButton(joystick, button, true);
        sleep(100);
        SDL_SetJoystickVirtualButton(joystick, button, false);
      }
    }
  });

  DiscPaths disc;
  if (const char* mount = getenv("OG_DISC_MOUNT")) {
    disc.mount = mount;
  }
  if (const char* device = getenv("OG_DISC_DEVICE")) {
    disc.device = device;
  }
  const char* tools = getenv("OG_BUILD_DATA");
  ps4_migrate_legacy_data(root);
  const std::string initial = argc > 3 ? argv[3] : "";
  const std::string game =
      ps4_run_launcher(root, initial, !initial.empty(), disc, tools ? tools : "");
  stop = true;
  presser.join();
  if (game.empty()) {
    printf("closed\n");
    return 0;
  }
  printf("start %s from %s\n", game.c_str(), ps4_game_data_dir(root, game).c_str());

  SDL_Init(SDL_INIT_VIDEO);
  SDL_InitSubSystem(SDL_INIT_GAMEPAD);
  SDL_Window* window = SDL_CreateWindow("game", 640, 480, SDL_WINDOW_OPENGL);
  SDL_GLContext gl = window ? SDL_GL_CreateContext(window) : nullptr;
  int pads = 0;
  SDL_free(SDL_GetGamepads(&pads));
  printf("handover: second GL context %s, %d controller(s)\n", gl ? "ok" : SDL_GetError(), pads);
  SDL_Quit();
  return gl ? 0 : 1;
}
