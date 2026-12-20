// PS4: the screen shown when the game data isn't on the console.
//
// The game data has to be built from the player's own disc on a PC (the extractor), so a fresh
// install has none. Instead of failing with nothing on screen, gk shows how to build and copy it,
// with a QR code to the project page, until the player presses Cross (or closes the app).
#include "ps4_missing_data.h"

#include <string>
#include <vector>

#include "common/common_types.h"
#include "common/log/log.h"

#include "third-party/glad/include/glad/glad.h"
#include "third-party/SDL/include/SDL3/SDL.h"
#include "third-party/imgui/imgui.h"
#include "third-party/imgui/imgui_impl_opengl3.h"
#include "third-party/imgui/imgui_impl_sdl3.h"
#include "third-party/qrcodegen/qrcodegen.h"

namespace {

constexpr const char* kProjectUrl = "https://github.com/skidgfx/jak-project/";

// Draws the QR code for kProjectUrl, dark modules on a white square with the standard 4-module
// quiet zone, top-left corner at the cursor; side is the whole square in pixels.
void draw_qr(const std::vector<uint8_t>& qr, float side) {
  const int n = qrcodegen_getSize(qr.data());
  const int border = 4;
  const float module = side / float(n + 2 * border);
  ImDrawList* dl = ImGui::GetWindowDrawList();
  const ImVec2 at = ImGui::GetCursorScreenPos();
  dl->AddRectFilled(at, ImVec2(at.x + side, at.y + side), IM_COL32(255, 255, 255, 255));
  for (int y = 0; y < n; y++) {
    for (int x = 0; x < n; x++) {
      if (qrcodegen_getModule(qr.data(), x, y)) {
        const ImVec2 a(at.x + (x + border) * module, at.y + (y + border) * module);
        dl->AddRectFilled(a, ImVec2(a.x + module, a.y + module), IM_COL32(0, 0, 0, 255));
      }
    }
  }
  ImGui::Dummy(ImVec2(side, side));
}

}  // namespace

bool ps4_game_data_present(const std::string& game_name, std::string* missing) {
  const std::string iso = std::string(OG_CONSOLE_DATA_ROOT) + "/data/out/" + game_name + "/iso/";
  for (const char* file : {"KERNEL.CGO", "GAME.CGO"}) {
    const std::string path = iso + file;
    if (FILE* f = fopen(path.c_str(), "rb")) {
      fclose(f);
    } else {
      if (missing) {
        *missing = path;
      }
      return false;
    }
  }
  return true;
}

void ps4_show_missing_data_screen(const std::string& game_name, const std::string& missing) {
  lg::error("game data not found ({}): showing the setup screen", missing);

  std::vector<uint8_t> qr(qrcodegen_BUFFER_LEN_MAX), temp(qrcodegen_BUFFER_LEN_MAX);
  const bool have_qr = qrcodegen_encodeText(kProjectUrl, temp.data(), qr.data(), qrcodegen_Ecc_MEDIUM,
                                            qrcodegen_VERSION_MIN, qrcodegen_VERSION_MAX,
                                            qrcodegen_Mask_AUTO, true);

  SDL_SetHint(SDL_HINT_NO_SIGNAL_HANDLERS, "1");
  if (!SDL_Init(SDL_INIT_VIDEO | SDL_INIT_GAMEPAD)) {
    lg::error("setup screen: SDL_Init failed: {}", SDL_GetError());
    return;
  }
  SDL_GL_SetAttribute(SDL_GL_CONTEXT_PROFILE_MASK, SDL_GL_CONTEXT_PROFILE_CORE);
  SDL_GL_SetAttribute(SDL_GL_CONTEXT_MAJOR_VERSION, 4);
  SDL_GL_SetAttribute(SDL_GL_CONTEXT_MINOR_VERSION, 3);
  SDL_Window* window = SDL_CreateWindow("OpenGOAL", 1920, 1080, SDL_WINDOW_OPENGL);
  SDL_GLContext gl = window ? SDL_GL_CreateContext(window) : nullptr;
  if (!gl || !gladLoadGLLoader((GLADloadproc)SDL_GL_GetProcAddress)) {
    lg::error("setup screen: no OpenGL: {}", SDL_GetError());
    SDL_Quit();
    return;
  }
  SDL_GL_SetSwapInterval(1);

  ImGui::CreateContext();
  ImGuiIO& io = ImGui::GetIO();
  io.IniFilename = nullptr;
  io.LogFilename = nullptr;
  ImFontConfig font_cfg;
  font_cfg.SizePixels = 34.0f;
  io.Fonts->AddFontDefaultVector(&font_cfg);
  ImGui_ImplSDL3_InitForOpenGL(window, gl);
  ImGui_ImplOpenGL3_Init("#version 430 core");

  const std::string title = game_name == "jak1" ? "Jak and Daxter: The Precursor Legacy" : game_name;
  std::vector<SDL_Gamepad*> pads;
  bool done = false;
  while (!done) {
    SDL_Event e;
    while (SDL_PollEvent(&e)) {
      ImGui_ImplSDL3_ProcessEvent(&e);
      if (e.type == SDL_EVENT_QUIT) {
        done = true;
      } else if (e.type == SDL_EVENT_GAMEPAD_ADDED) {
        if (SDL_Gamepad* pad = SDL_OpenGamepad(e.gdevice.which)) {
          pads.push_back(pad);
        }
      } else if (e.type == SDL_EVENT_GAMEPAD_BUTTON_DOWN &&
                 e.gbutton.button == SDL_GAMEPAD_BUTTON_SOUTH) {
        done = true;
      }
    }

    ImGui_ImplOpenGL3_NewFrame();
    ImGui_ImplSDL3_NewFrame();
    ImGui::NewFrame();
    ImGui::SetNextWindowPos(ImVec2(0, 0));
    ImGui::SetNextWindowSize(io.DisplaySize);
    ImGui::Begin("setup", nullptr,
                 ImGuiWindowFlags_NoDecoration | ImGuiWindowFlags_NoMove |
                     ImGuiWindowFlags_NoSavedSettings | ImGuiWindowFlags_NoBringToFrontOnFocus);
    // Text column and QR code side by side, the pair centered on the screen, inside the TV-safe
    // area (5% in from each edge).
    const float qr_side = 440.0f;
    const float text_w = 1000.0f;
    const float gap = 100.0f;
    const float left = (io.DisplaySize.x - (text_w + gap + qr_side)) * 0.5f;
    const float top = io.DisplaySize.y * 0.14f;
    ImGui::SetCursorPos(ImVec2(left, top));
    ImGui::BeginGroup();
    ImGui::PushTextWrapPos(left + text_w);
    ImGui::SetWindowFontScale(1.6f);
    ImGui::TextColored(ImVec4(1.0f, 0.8f, 0.2f, 1.0f), "Game data not found");
    ImGui::SetWindowFontScale(1.0f);
    ImGui::Spacing();
    ImGui::TextWrapped(
        "OpenGOAL needs the game data for %s, and it is not included: you build it from your own "
        "copy of the game.",
        title.c_str());
    ImGui::Spacing();
    ImGui::Spacing();
    ImGui::TextWrapped(
        "1. Scan the QR code, or go to github.com/skidgfx/jak-project, and download the PS4 "
        "tools for Windows.");
    ImGui::Spacing();
    ImGui::TextWrapped(
        "2. On your PC, run the extractor on an ISO of your own disc to build the game's content "
        "bundle (the data folder):\n    extractor.exe -e -d -c JAK1.iso");
    ImGui::Spacing();
    ImGui::TextWrapped(
        "3. Copy that data folder, without data/decompiler_out, to %s/data on this PS4 (for "
        "example with FTP), then start the game again.",
        OG_CONSOLE_DATA_ROOT);
    ImGui::Spacing();
    ImGui::Spacing();
    ImGui::TextDisabled("Missing: %s", missing.c_str());
    ImGui::Spacing();
    ImGui::Spacing();
    ImGui::Text("Press Cross to close.");
    ImGui::PopTextWrapPos();
    ImGui::EndGroup();

    if (have_qr) {
      const float qr_x = left + text_w + gap;
      ImGui::SetCursorPos(ImVec2(qr_x, top + 60));
      draw_qr(qr, qr_side);
      // the address without its scheme, centered under the code (the full URL is too wide)
      const char* caption = "github.com/skidgfx/jak-project";
      const float caption_w = ImGui::CalcTextSize(caption).x;
      ImGui::SetCursorPos(ImVec2(qr_x + (qr_side - caption_w) * 0.5f, ImGui::GetCursorPosY() + 12));
      ImGui::TextDisabled("%s", caption);
    }
    ImGui::End();
    ImGui::Render();

    glViewport(0, 0, (int)io.DisplaySize.x, (int)io.DisplaySize.y);
    glClearColor(0.06f, 0.07f, 0.10f, 1.0f);
    glClear(GL_COLOR_BUFFER_BIT);
    ImGui_ImplOpenGL3_RenderDrawData(ImGui::GetDrawData());
    SDL_GL_SwapWindow(window);
  }

  ImGui_ImplOpenGL3_Shutdown();
  ImGui_ImplSDL3_Shutdown();
  ImGui::DestroyContext();
  for (auto* pad : pads) {
    SDL_CloseGamepad(pad);
  }
  SDL_GL_DestroyContext(gl);
  SDL_DestroyWindow(window);
  SDL_Quit();
}
