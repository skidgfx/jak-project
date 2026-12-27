#include "vita_pad.h"

#include <array>
#include <cstdlib>

#include "common/util/Timer.h"

#include "game/system/hid/input_bindings.h"
#include <psp2/touch.h>

namespace vita_pad {

namespace {
// The fingers that hold the console often touch the pad, mostly at its sides.
constexpr float kIgnoredSide = 0.06;
constexpr double kMinHoldSeconds = 0.1;
constexpr double kMaxTapSeconds = 0.35;
constexpr float kMaxTapMovement = 0.08;  // of the width of the pad

struct Finger {
  bool down = false;
  bool ignored = false;
  bool on_right = false;
  int id = 0;
  float first_x = 0;
  Timer timer;
};

std::array<Finger, SCE_TOUCH_MAX_REPORT> g_fingers;
SceTouchPanelInfo g_panel = {};
bool g_started = false;

constexpr u32 button_bit(PadData::ButtonIndex button) {
  return 1u << button;
}
}  // namespace

void dpad_to_stick(u32 buttons, u8* x, u8* y) {
  // the game ignores the stick up to 30%
  constexpr int kMaxStick = 38;
  if (std::abs(*x - PadData::ANALOG_NEUTRAL) > kMaxStick ||
      std::abs(*y - PadData::ANALOG_NEUTRAL) > kMaxStick) {
    return;
  }
  const auto pressed = [&](PadData::ButtonIndex button) {
    return (buttons & button_bit(button)) ? 1 : 0;
  };
  const int right = pressed(PadData::DPAD_RIGHT) - pressed(PadData::DPAD_LEFT);
  const int down = pressed(PadData::DPAD_DOWN) - pressed(PadData::DPAD_UP);
  if (right || down) {
    *x = right > 0 ? 255 : right < 0 ? 0 : PadData::ANALOG_NEUTRAL;
    *y = down > 0 ? 255 : down < 0 ? 0 : PadData::ANALOG_NEUTRAL;
  }
}

u32 read_rear_touchpad() {
  if (!g_started) {
    g_started = true;
    sceTouchSetSamplingState(SCE_TOUCH_PORT_BACK, SCE_TOUCH_SAMPLING_STATE_START);
    sceTouchGetPanelInfo(SCE_TOUCH_PORT_BACK, &g_panel);
  }
  const float width = g_panel.maxAaX - g_panel.minAaX;
  SceTouchData data = {};
  if (width <= 0 || sceTouchPeek(SCE_TOUCH_PORT_BACK, &data, 1) < 0) {
    return 0;
  }

  u32 buttons = 0;
  std::array<bool, SCE_TOUCH_MAX_REPORT> still_down = {};
  for (u32 i = 0; i < data.reportNum && i < SCE_TOUCH_MAX_REPORT; i++) {
    const auto& report = data.report[i];
    const float x = (report.x - g_panel.minAaX) / width;

    Finger* finger = nullptr;
    for (auto& known : g_fingers) {
      if (known.down && known.id == report.id) {
        finger = &known;
      }
    }
    if (!finger) {
      for (auto& unused : g_fingers) {
        if (!unused.down) {
          finger = &unused;
        }
      }
      if (!finger) {
        continue;
      }
      finger->down = true;
      finger->id = report.id;
      finger->first_x = x;
      finger->on_right = x >= 0.5f;
      finger->ignored = x < kIgnoredSide || x > 1.f - kIgnoredSide;
      finger->timer.start();
    }
    still_down[finger - g_fingers.data()] = true;

    if (std::abs(x - finger->first_x) > kMaxTapMovement && finger->on_right) {
      finger->ignored = true;
    }
    if (!finger->ignored && !finger->on_right && finger->timer.getSeconds() >= kMinHoldSeconds) {
      buttons |= button_bit(PadData::L2);
    }
  }

  for (size_t i = 0; i < g_fingers.size(); i++) {
    auto& finger = g_fingers[i];
    if (finger.down && !still_down[i]) {
      finger.down = false;
      if (!finger.ignored && finger.on_right && finger.timer.getSeconds() <= kMaxTapSeconds) {
        buttons |= button_bit(PadData::TRIANGLE);
      }
    }
  }
  return buttons;
}

}  // namespace vita_pad
