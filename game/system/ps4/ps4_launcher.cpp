// PS4: the launcher, the first thing on screen. See ps4_launcher.h.
//
// Everything is drawn with imgui's draw lists: there are no image files, because at this point no
// game data may be on the console, and the games' logos and box art aren't ours to ship.
#include "ps4_launcher.h"

#include <algorithm>
#include <array>
#include <cmath>
#include <vector>

#include "common/common_types.h"
#include "common/log/log.h"

#include "ps4_game_data.h"

#include "third-party/SDL/include/SDL3/SDL.h"
#include "third-party/glad/include/glad/glad.h"
#include "third-party/imgui/imgui.h"
#include "third-party/imgui/imgui_impl_opengl3.h"
#include "third-party/imgui/imgui_impl_sdl3.h"
#include "third-party/qrcodegen/qrcodegen.h"

namespace {

constexpr const char* kProjectUrl = "https://github.com/skidgfx/jak-project/";
constexpr const char* kProjectUrlShort = "github.com/skidgfx/jak-project";
constexpr float kPi = 3.14159265f;

enum class Emblem { Eco, City, Desert };

struct GameInfo {
  const char* name;  // as in -g and the folder names
  const char* title;
  const char* subtitle;
  bool tested;  // known to run on the PS4
  Emblem emblem;
  ImVec4 accent;
  ImVec4 art_top;
  ImVec4 art_bottom;
};

const std::array<GameInfo, 3> kGames = {{
    {"jak1", "Jak and Daxter", "The Precursor Legacy", true, Emblem::Eco,
     ImVec4(0.30f, 0.80f, 0.95f, 1), ImVec4(0.05f, 0.30f, 0.42f, 1),
     ImVec4(0.03f, 0.12f, 0.20f, 1)},
    {"jak2", "Jak II", "PS2, 2003", false, Emblem::City, ImVec4(0.72f, 0.48f, 1.00f, 1),
     ImVec4(0.24f, 0.13f, 0.42f, 1), ImVec4(0.09f, 0.05f, 0.18f, 1)},
    {"jak3", "Jak 3", "PS2, 2004", false, Emblem::Desert, ImVec4(1.00f, 0.66f, 0.26f, 1),
     ImVec4(0.50f, 0.24f, 0.10f, 1), ImVec4(0.20f, 0.08f, 0.05f, 1)},
}};

const ImVec4 kText(0.93f, 0.95f, 0.98f, 1);
const ImVec4 kDim(0.62f, 0.67f, 0.75f, 1);
const ImVec4 kGreen(0.40f, 0.86f, 0.56f, 1);
const ImVec4 kYellow(1.00f, 0.82f, 0.36f, 1);

ImU32 col(const ImVec4& c, float alpha = 1.f) {
  return ImGui::ColorConvertFloat4ToU32(ImVec4(c.x, c.y, c.z, c.w * alpha));
}

ImVec4 mix(const ImVec4& a, const ImVec4& b, float t) {
  return ImVec4(a.x + (b.x - a.x) * t, a.y + (b.y - a.y) * t, a.z + (b.z - a.z) * t,
                a.w + (b.w - a.w) * t);
}

ImVec2 text_size(float size, const char* text, float wrap = 0.f) {
  return ImGui::GetFont()->CalcTextSizeA(size, FLT_MAX, wrap, text);
}

void draw_text(ImDrawList* dl, ImVec2 at, float size, ImU32 color, const char* text) {
  dl->AddText(ImGui::GetFont(), size, at, color, text);
}

void draw_text_centered(ImDrawList* dl, float cx, float y, float size, ImU32 color, const char* t) {
  draw_text(dl, ImVec2(cx - text_size(size, t).x * 0.5f, y), size, color, t);
}

// Draws wrapped text and returns the y below it.
float draw_text_wrapped(ImDrawList* dl,
                        ImVec2 at,
                        float size,
                        ImU32 color,
                        const std::string& text,
                        float wrap) {
  dl->AddText(ImGui::GetFont(), size, at, color, text.c_str(), nullptr, wrap);
  return at.y + text_size(size, text.c_str(), wrap).y;
}

// The Cross and Circle buttons, which the font has no glyphs for.
void draw_cross(ImDrawList* dl, ImVec2 c, float r, ImU32 color) {
  const float d = r * 0.42f;
  dl->AddCircle(c, r, color, 0, 2.5f);
  dl->AddLine(ImVec2(c.x - d, c.y - d), ImVec2(c.x + d, c.y + d), color, 3.f);
  dl->AddLine(ImVec2(c.x - d, c.y + d), ImVec2(c.x + d, c.y - d), color, 3.f);
}

void draw_circle(ImDrawList* dl, ImVec2 c, float r, ImU32 color) {
  dl->AddCircle(c, r, color, 0, 2.5f);
  dl->AddCircle(c, r * 0.48f, color, 0, 3.f);
}

// Dark modules on a white square with the standard 4-module quiet zone; side is the whole square.
void draw_qr(ImDrawList* dl, const std::vector<uint8_t>& qr, ImVec2 at, float side) {
  const int n = qrcodegen_getSize(qr.data());
  const int border = 4;
  const float module = side / float(n + 2 * border);
  dl->AddRectFilled(at, ImVec2(at.x + side, at.y + side), IM_COL32_WHITE, 10.f);
  for (int y = 0; y < n; y++) {
    for (int x = 0; x < n; x++) {
      if (qrcodegen_getModule(qr.data(), x, y)) {
        const ImVec2 a(at.x + (x + border) * module, at.y + (y + border) * module);
        dl->AddRectFilled(a, ImVec2(a.x + module, a.y + module), IM_COL32_BLACK);
      }
    }
  }
}

// --- card pictures: simple shapes of our own ---------------------------------------------------

void draw_emblem(ImDrawList* dl, const GameInfo& g, ImVec2 min, ImVec2 max, float time) {
  const float w = max.x - min.x, h = max.y - min.y;
  const ImVec2 c((min.x + max.x) * 0.5f, min.y + h * 0.5f);
  dl->PushClipRect(min, max, true);
  switch (g.emblem) {
    case Emblem::Eco: {
      // glowing eco over the sea
      for (int i = 7; i > 0; i--) {
        dl->AddCircleFilled(c, h * (0.12f + 0.045f * i), col(g.accent, 0.05f));
      }
      for (int ring = 0; ring < 3; ring++) {
        const float r = h * (0.20f + 0.07f * ring);
        const float a = time * (0.5f - 0.12f * ring) + ring * 2.1f;
        dl->PathArcTo(c, r, a, a + kPi * 1.25f, 48);
        dl->PathStroke(col(g.accent, 0.75f - 0.2f * ring), 0, 5.f - ring);
      }
      dl->AddCircleFilled(c, h * 0.11f, col(mix(g.accent, kText, 0.65f)));
      for (int wave = 0; wave < 3; wave++) {
        const float base = max.y - h * (0.22f - 0.07f * wave);
        for (float x = min.x; x < max.x; x += 8.f) {
          const float y = base + sinf(x * 0.018f + time * (0.9f + 0.2f * wave) + wave * 1.7f) * 9.f;
          dl->AddRectFilled(ImVec2(x, y), ImVec2(x + 8.f, max.y),
                            col(mix(g.art_bottom, g.accent, 0.16f + 0.10f * wave), 0.55f));
        }
      }
      break;
    }
    case Emblem::City: {
      // a skyline at night, with traffic above it
      static const float heights[] = {0.30f, 0.46f, 0.38f, 0.62f, 0.50f, 0.74f,
                                      0.56f, 0.42f, 0.66f, 0.48f, 0.34f, 0.52f};
      const int n = IM_ARRAYSIZE(heights);
      const float bw = w / n;
      for (int i = 7; i > 0; i--) {
        dl->AddCircleFilled(ImVec2(c.x, max.y - h * 0.2f), h * (0.15f + 0.08f * i),
                            col(g.accent, 0.045f));
      }
      for (int i = 0; i < n; i++) {
        const float x = min.x + i * bw, top = max.y - h * heights[i] * 0.85f;
        const ImU32 wall = col(mix(g.art_bottom, g.accent, i % 2 ? 0.10f : 0.18f));
        dl->AddRectFilled(ImVec2(x + 1, top), ImVec2(x + bw - 1, max.y), wall);
        dl->AddTriangleFilled(ImVec2(x + 1, top), ImVec2(x + bw - 1, top),
                              ImVec2(x + bw * 0.5f, top - h * 0.06f), wall);
        for (float y = top + 14.f; y < max.y - 10.f; y += 22.f) {
          for (int k = 0; k < 2; k++) {
            if ((i * 7 + int(y - top) * 3 + k * 5) % 4 != 0) {
              const float wx = x + bw * (0.26f + 0.36f * k);
              dl->AddRectFilled(ImVec2(wx, y), ImVec2(wx + 6.f, y + 9.f), col(kYellow, 0.55f));
            }
          }
        }
      }
      for (int i = 0; i < 5; i++) {
        const float dir = i % 2 ? 1.f : -1.f;
        const float t = fmodf(time * (0.05f + 0.013f * i) + i * 0.23f, 1.f);
        const float x = dir > 0 ? min.x + t * w : max.x - t * w;
        const float y = min.y + h * (0.12f + 0.055f * i);
        dl->AddLine(ImVec2(x - dir * 34.f, y), ImVec2(x, y), col(g.accent, 0.45f), 3.f);
        dl->AddCircleFilled(ImVec2(x, y), 4.f, col(kText));
      }
      break;
    }
    case Emblem::Desert: {
      // a low sun over dunes
      const ImVec2 sun(c.x, min.y + h * 0.52f);
      for (int i = 0; i < 16; i++) {
        const float a = time * 0.06f + i * kPi / 8.f;
        dl->AddTriangleFilled(
            ImVec2(sun.x + cosf(a - 0.05f) * h * 0.20f, sun.y + sinf(a - 0.05f) * h * 0.20f),
            ImVec2(sun.x + cosf(a + 0.05f) * h * 0.20f, sun.y + sinf(a + 0.05f) * h * 0.20f),
            ImVec2(sun.x + cosf(a) * h * 0.52f, sun.y + sinf(a) * h * 0.52f), col(g.accent, 0.45f));
      }
      dl->AddCircleFilled(sun, h * 0.23f, col(mix(g.accent, kText, 0.35f)));
      for (int dune = 0; dune < 3; dune++) {
        const float base = max.y - h * (0.30f - 0.10f * dune);
        const ImU32 sand = col(mix(g.accent, g.art_bottom, 0.45f + 0.18f * dune));
        for (float x = min.x; x < max.x; x += 4.f) {
          const float y = base + sinf((x - min.x) * (0.008f + 0.002f * dune) + dune * 2.4f) * 22.f;
          dl->AddRectFilled(ImVec2(x, y), ImVec2(x + 4.f, max.y), sand);
        }
      }
      break;
    }
  }
  dl->PopClipRect();
}

// --- the launcher ------------------------------------------------------------------------------

class Launcher {
 public:
  explicit Launcher(const std::string& root) : m_root(root) {
    m_qr.resize(qrcodegen_BUFFER_LEN_MAX);
    std::vector<uint8_t> temp(qrcodegen_BUFFER_LEN_MAX);
    m_have_qr = qrcodegen_encodeText(kProjectUrl, temp.data(), m_qr.data(), qrcodegen_Ecc_MEDIUM,
                                     qrcodegen_VERSION_MIN, qrcodegen_VERSION_MAX,
                                     qrcodegen_Mask_AUTO, true);
    refresh();
  }

  void select_first(const std::string& game, bool show_install) {
    for (size_t i = 0; i < kGames.size(); i++) {
      if (game.empty() ? m_installed[i] : game == kGames[i].name) {
        m_selected = (int)i;
        break;
      }
    }
    m_popup = show_install && !m_installed[m_selected];
  }

  void refresh() {
    for (size_t i = 0; i < kGames.size(); i++) {
      m_installed[i] = ps4_game_installed(m_root, kGames[i].name, &m_missing[i]);
    }
  }

  void move(int dir) {
    if (!m_popup && m_chosen.empty()) {
      m_selected = std::clamp(m_selected + dir, 0, (int)kGames.size() - 1);
    }
  }

  void confirm() {
    if (!m_chosen.empty()) {
      return;
    }
    refresh();
    if (m_installed[m_selected]) {
      m_popup = false;
      m_chosen = kGames[m_selected].name;
    } else {
      m_popup = true;
    }
  }

  void back() { m_popup = false; }

  const std::string& chosen() const { return m_chosen; }

  void draw() {
    const ImGuiIO& io = ImGui::GetIO();
    m_time += io.DeltaTime;
    // Files arrive over FTP while this is on screen: look again every two seconds.
    m_since_refresh += io.DeltaTime;
    if (m_since_refresh > 2.f) {
      m_since_refresh = 0.f;
      refresh();
    }
    for (size_t i = 0; i < kGames.size(); i++) {
      const float target = (int)i == m_selected ? 1.f : 0.f;
      m_focus[i] += (target - m_focus[i]) * std::min(1.f, io.DeltaTime * 12.f);
    }

    ImDrawList* dl = ImGui::GetBackgroundDrawList();
    const float w = io.DisplaySize.x, h = io.DisplaySize.y;
    draw_background(dl, w, h);

    if (!m_chosen.empty()) {
      const std::string text = std::string("Starting ") + kGames[m_selected].title + "...";
      draw_text_centered(dl, w * 0.5f, h * 0.5f - 28.f, 56.f, col(kText), text.c_str());
      return;
    }

    draw_text(dl, ImVec2(kLeft, 92.f), 64.f, col(kText), "Choose a game");
    for (size_t i = 0; i < kGames.size(); i++) {
      draw_card(dl, i);
    }
    draw_hints(dl, h);
    if (m_popup) {
      draw_popup(dl, w, h);
    }
  }

 private:
  // The screen is always 1920x1080. Cards stay inside the TV-safe area (5% in from each edge).
  static constexpr float kCardW = 500.f;
  static constexpr float kCardH = 660.f;
  static constexpr float kGap = 50.f;
  static constexpr float kLeft = (1920.f - 3 * kCardW - 2 * kGap) * 0.5f;
  static constexpr float kTop = 214.f;

  void draw_background(ImDrawList* dl, float w, float h) {
    m_tint = mix(m_tint, kGames[m_selected].art_top, std::min(1.f, ImGui::GetIO().DeltaTime * 4.f));
    const ImU32 bottom = IM_COL32(9, 11, 17, 255);
    const ImU32 top = col(mix(ImVec4(0.035f, 0.045f, 0.07f, 1), m_tint, 0.45f));
    dl->AddRectFilledMultiColor(ImVec2(0, 0), ImVec2(w, h), top, top, bottom, bottom);
    for (int i = 0; i < 40; i++) {
      const float speed = 14.f + (i * 37 % 23);
      const float x = float(i * 263 % 1920) + sinf(m_time * 0.4f + i) * 22.f;
      const float y = h - fmodf(m_time * speed + i * 151.f, h + 40.f) + 20.f;
      dl->AddCircleFilled(ImVec2(x, y), 2.f + i % 3, col(kGames[m_selected].accent, 0.22f));
    }
  }

  void draw_card(ImDrawList* dl, size_t i) {
    const GameInfo& g = kGames[i];
    const float f = m_focus[i];
    const bool installed = m_installed[i];
    const float grow = 10.f * f;
    const ImVec2 a(kLeft + i * (kCardW + kGap) - grow, kTop - grow);
    const ImVec2 b(a.x + kCardW + 2 * grow, a.y + kCardH + 2 * grow);
    const float cx = (a.x + b.x) * 0.5f;

    for (int k = 6; k > 0; k--) {
      const float s = k * 5.f;
      dl->AddRectFilled(ImVec2(a.x - s, a.y - s), ImVec2(b.x + s, b.y + s),
                        col(g.accent, 0.035f * f), 24.f + s);
    }
    dl->AddRectFilled(a, b, IM_COL32(22, 26, 36, 255), 24.f);

    const ImVec2 art_max(b.x, a.y + 340.f + grow);
    dl->AddRectFilled(a, art_max, col(g.art_top), 24.f, ImDrawFlags_RoundCornersTop);
    dl->AddRectFilledMultiColor(ImVec2(a.x, a.y + 24.f), art_max, col(g.art_top), col(g.art_top),
                                col(g.art_bottom), col(g.art_bottom));
    // inset by the corner radius at the top so that nothing pokes out of the rounded corners
    draw_emblem(dl, g, ImVec2(a.x, a.y + 24.f), art_max, m_time + i * 10.f);
    if (!installed) {
      dl->AddRectFilled(a, art_max, IM_COL32(12, 14, 20, 120), 24.f, ImDrawFlags_RoundCornersTop);
    }

    float y = art_max.y + 26.f;
    draw_text_centered(dl, cx, y, 46.f, col(kText), g.title);
    y += 56.f;
    draw_text_centered(dl, cx, y, 30.f, col(kDim), g.subtitle);
    y += 50.f;
    const char* status = installed ? "Installed" : "Not installed";
    const ImVec4 status_color = installed ? kGreen : kDim;
    const float sw = text_size(28.f, status).x;
    dl->AddCircleFilled(ImVec2(cx - sw * 0.5f - 10.f, y + 14.f), 7.f, col(status_color));
    draw_text(dl, ImVec2(cx - sw * 0.5f + 8.f, y), 28.f, col(status_color), status);
    if (!g.tested) {
      draw_text_centered(dl, cx, y + 36.f, 24.f, col(kYellow, 0.85f), "(DEV IN PROGRESS)");
    }

    // the button: filled when this card is selected
    const ImVec2 ba(a.x + 36.f, b.y - 100.f), bb(b.x - 36.f, b.y - 28.f);
    dl->AddRectFilled(ba, bb, col(g.accent, 0.10f + 0.90f * f), 14.f);
    dl->AddRect(ba, bb, col(g.accent, 0.8f), 14.f, 0, 2.f);
    const char* label = installed ? "Play" : "Install";
    const ImU32 ink = col(mix(g.accent, ImVec4(0.04f, 0.05f, 0.08f, 1), f));
    const float lw = text_size(36.f, label).x;
    const float mid = (ba.y + bb.y) * 0.5f;
    if (f > 0.5f) {
      draw_cross(dl, ImVec2(cx - lw * 0.5f - 24.f, mid), 17.f, ink);
      draw_text(dl, ImVec2(cx - lw * 0.5f + 8.f, mid - 18.f), 36.f, ink, label);
    } else {
      draw_text_centered(dl, cx, mid - 18.f, 36.f, ink, label);
    }
    dl->AddRect(a, b, col(mix(ImVec4(0.20f, 0.24f, 0.32f, 1), g.accent, f)), 24.f, 0,
                2.f + 2.f * f);
  }

  void draw_hints(ImDrawList* dl, float h) {
    const float y = h - 128.f;
    float x = kLeft;
    const ImU32 c = col(kDim);
    dl->AddTriangleFilled(ImVec2(x, y + 15), ImVec2(x + 15, y + 5), ImVec2(x + 15, y + 25), c);
    dl->AddTriangleFilled(ImVec2(x + 40, y + 15), ImVec2(x + 25, y + 5), ImVec2(x + 25, y + 25), c);
    draw_text(dl, ImVec2(x + 54, y), 30.f, c, "Choose");
    x += 54 + text_size(30.f, "Choose").x + 60;
    draw_cross(dl, ImVec2(x + 15, y + 15), 15.f, c);
    draw_text(dl, ImVec2(x + 42, y), 30.f, c, m_installed[m_selected] ? "Play" : "How to install");
    const char* note = "Unofficial fan port. Bring your own discs.";
    draw_text(dl, ImVec2(1920.f - kLeft - text_size(26.f, note).x, y + 2), 26.f, col(kDim, 0.7f),
              note);
  }

  void draw_popup(ImDrawList* dl, float w, float h) {
    const GameInfo& g = kGames[m_selected];
    const bool installed = m_installed[m_selected];
    dl->AddRectFilled(ImVec2(0, 0), ImVec2(w, h), IM_COL32(4, 5, 9, 205));
    const ImVec2 size(1560.f, 800.f);
    const ImVec2 a((w - size.x) * 0.5f, (h - size.y) * 0.5f), b(a.x + size.x, a.y + size.y);
    dl->AddRectFilled(a, b, IM_COL32(24, 28, 39, 255), 26.f);
    dl->AddRect(a, b, col(g.accent, 0.8f), 26.f, 0, 3.f);

    const float qr_side = 400.f;
    const float left = a.x + 60.f;
    const float text_w = size.x - 60.f * 3 - qr_side;
    float y = a.y + 48.f;
    draw_text(dl, ImVec2(left, y), 54.f, col(g.accent),
              (std::string(installed ? "Installed: " : "Install ") + g.title).c_str());
    y += 78.f;

    if (installed) {
      y = draw_text_wrapped(dl, ImVec2(left, y), 34.f, col(kGreen),
                            "The game data has arrived. Press Cross to play.", text_w);
    } else {
      y = draw_text_wrapped(dl, ImVec2(left, y), 29.f, col(kDim),
                            std::string("The game itself isn't included. You build it once on a "
                                        "Windows PC from your own PS2 copy of ") +
                                g.title + ".",
                            text_w);
      y += 26.f;
      const std::string steps[] = {
          "On your PC, go to the address under the code, or scan it. Download the Windows tools "
          "from the latest release and unzip them.",
          "On this PS4, turn on your homebrew enabler's FTP server. In GoldHEN it's under "
          "Settings > Server > FTP.",
          std::string("On your PC, run opengoal-console-setup.exe and choose ") + g.title +
              ". It reads your disc or .iso, builds the game and sends it to this PS4.",
      };
      for (int i = 0; i < 3; i++) {
        dl->AddCircleFilled(ImVec2(left + 22.f, y + 20.f), 22.f, col(g.accent, 0.22f));
        const char num[2] = {char('1' + i), 0};
        draw_text_centered(dl, left + 22.f, y + 4.f, 32.f, col(g.accent), num);
        y = draw_text_wrapped(dl, ImVec2(left + 64.f, y), 31.f, col(kText), steps[i],
                              text_w - 64.f) +
            24.f;
      }
      y = draw_text_wrapped(dl, ImVec2(left, y + 4.f), 29.f, col(kText),
                            "This screen notices when the game arrives.", text_w);
      if (!g.tested) {
        y = draw_text_wrapped(dl, ImVec2(left, y + 10.f), 26.f, col(kYellow, 0.9f),
                              std::string("(DEV IN PROGRESS) ") + g.title + " may not start yet.",
                              text_w);
      }
      draw_text_wrapped(dl, ImVec2(left, b.y - 60.f), 22.f, col(kDim, 0.75f),
                        "Waiting for " + m_missing[m_selected], text_w);
    }

    const float qx = b.x - 60.f - qr_side;
    if (m_have_qr) {
      draw_qr(dl, m_qr, ImVec2(qx, a.y + 126.f), qr_side);
    }
    draw_text_centered(dl, qx + qr_side * 0.5f, a.y + 126.f + qr_side + 18.f, 24.f, col(kDim),
                       kProjectUrlShort);

    const char* label = "Back";
    const float bx = b.x - 60.f - text_size(32.f, label).x;
    draw_text(dl, ImVec2(bx, b.y - 68.f), 32.f, col(kText), label);
    draw_circle(dl, ImVec2(bx - 28.f, b.y - 52.f), 16.f, col(kText));
    if (installed) {
      const char* play = "Play";
      const float px = bx - 110.f - text_size(32.f, play).x;
      draw_text(dl, ImVec2(px, b.y - 68.f), 32.f, col(kText), play);
      draw_cross(dl, ImVec2(px - 28.f, b.y - 52.f), 16.f, col(kText));
    }
  }

  std::string m_root;
  std::array<bool, 3> m_installed{};
  std::array<std::string, 3> m_missing;
  std::array<float, 3> m_focus{};
  std::vector<uint8_t> m_qr;
  bool m_have_qr = false;
  int m_selected = 0;
  bool m_popup = false;
  std::string m_chosen;
  float m_time = 0.f;
  float m_since_refresh = 0.f;
  ImVec4 m_tint = kGames[0].art_top;
};

}  // namespace

std::string ps4_run_launcher(const std::string& root,
                             const std::string& initial_game,
                             bool show_install) {
  SDL_SetHint(SDL_HINT_NO_SIGNAL_HANDLERS, "1");
  if (!SDL_Init(SDL_INIT_VIDEO | SDL_INIT_GAMEPAD)) {
    lg::error("launcher: SDL_Init failed: {}", SDL_GetError());
    return "";
  }
  SDL_GL_SetAttribute(SDL_GL_CONTEXT_PROFILE_MASK, SDL_GL_CONTEXT_PROFILE_CORE);
  SDL_GL_SetAttribute(SDL_GL_CONTEXT_MAJOR_VERSION, 4);
  SDL_GL_SetAttribute(SDL_GL_CONTEXT_MINOR_VERSION, 3);
  // The PS4 has one screen surface, made with the first context's settings and then kept, so ask
  // for the depth and stencil that the game's own context wants (graphics/pipelines/opengl.cpp).
  SDL_GL_SetAttribute(SDL_GL_DEPTH_SIZE, 24);
  SDL_GL_SetAttribute(SDL_GL_STENCIL_SIZE, 8);
  SDL_Window* window = SDL_CreateWindow("OpenGOAL", 1920, 1080, SDL_WINDOW_OPENGL);
  SDL_GLContext gl = window ? SDL_GL_CreateContext(window) : nullptr;
  if (!gl || !gladLoadGLLoader((GLADloadproc)SDL_GL_GetProcAddress)) {
    lg::error("launcher: no OpenGL: {}", SDL_GetError());
    SDL_Quit();
    return "";
  }
  SDL_GL_SetSwapInterval(1);

  ImGui::CreateContext();
  ImGuiIO& io = ImGui::GetIO();
  io.IniFilename = nullptr;
  io.LogFilename = nullptr;
  ImFontConfig font_cfg;
  font_cfg.SizePixels = 32.0f;
  io.Fonts->AddFontDefaultVector(&font_cfg);
  ImGui_ImplSDL3_InitForOpenGL(window, gl);
  ImGui_ImplOpenGL3_Init("#version 430 core");

  Launcher launcher(root);
  launcher.select_first(initial_game, show_install);

  std::vector<SDL_Gamepad*> pads;
  bool quit = false;
  bool stick_used = false;  // the stick moves one card per push
  auto confirm_held = [&]() {
    for (auto* pad : pads) {
      if (SDL_GetGamepadButton(pad, SDL_GAMEPAD_BUTTON_SOUTH)) {
        return true;
      }
    }
    return false;
  };
  // After a choice, stay for a moment: long enough to show "Starting..." and for Cross to be let
  // go, so that the game doesn't see it pressed.
  int frames_left = 30, frames_waited = 0;
  while (!quit && (frames_left > 0 || (confirm_held() && frames_waited < 180))) {
    SDL_Event e;
    while (SDL_PollEvent(&e)) {
      ImGui_ImplSDL3_ProcessEvent(&e);
      switch (e.type) {
        case SDL_EVENT_QUIT:
          quit = true;
          break;
        case SDL_EVENT_GAMEPAD_ADDED:
          if (SDL_Gamepad* pad = SDL_OpenGamepad(e.gdevice.which)) {
            pads.push_back(pad);
          }
          break;
        case SDL_EVENT_GAMEPAD_BUTTON_DOWN:
          switch (e.gbutton.button) {
            case SDL_GAMEPAD_BUTTON_DPAD_LEFT:
              launcher.move(-1);
              break;
            case SDL_GAMEPAD_BUTTON_DPAD_RIGHT:
              launcher.move(1);
              break;
            case SDL_GAMEPAD_BUTTON_SOUTH:
              launcher.confirm();
              break;
            case SDL_GAMEPAD_BUTTON_EAST:
              launcher.back();
              break;
          }
          break;
        case SDL_EVENT_GAMEPAD_AXIS_MOTION:
          if (e.gaxis.axis == SDL_GAMEPAD_AXIS_LEFTX) {
            const int v = e.gaxis.value;
            if (!stick_used && (v > 18000 || v < -18000)) {
              launcher.move(v > 0 ? 1 : -1);
              stick_used = true;
            } else if (v < 9000 && v > -9000) {
              stick_used = false;
            }
          }
          break;
      }
    }

    ImGui_ImplOpenGL3_NewFrame();
    ImGui_ImplSDL3_NewFrame();
    ImGui::NewFrame();
    launcher.draw();
    ImGui::Render();
    glViewport(0, 0, (int)io.DisplaySize.x, (int)io.DisplaySize.y);
    glClearColor(0.03f, 0.04f, 0.06f, 1.0f);
    glClear(GL_COLOR_BUFFER_BIT);
    ImGui_ImplOpenGL3_RenderDrawData(ImGui::GetDrawData());
    SDL_GL_SwapWindow(window);
    if (!launcher.chosen().empty()) {
      frames_left--;
      frames_waited++;
    }
  }

  ImGui_ImplOpenGL3_Shutdown();
  ImGui_ImplSDL3_Shutdown();
  ImGui::DestroyContext();
  for (auto* pad : pads) {
    SDL_CloseGamepad(pad);
  }
  SDL_GL_DestroyContext(gl);
  SDL_DestroyWindow(window);
  if (quit) {
    SDL_Quit();
    return "";
  }
  // No SDL_Quit here. It would tear down the PS4's Vulkan device and forget the controller
  // (SDL_ps4video.c), only for the game to need both again. SDL counts its inits, so the game's
  // own SDL_Init carries on with what is already running, and its SDL_Quit closes everything.
  return launcher.chosen();
}
