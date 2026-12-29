#pragma once

#include <atomic>

struct GCPadStatus;

namespace GameHooks
{
enum class MenuKey
{
  Toggle,
  Up,
  Down,
  Left,
  Right,
  Accept,
  Back,
  SwitchFullscreen,
  Other,
};

inline bool (*menu_key)(MenuKey key) = nullptr;
inline bool (*menu_mouse)(float x, float y, bool pressed) = nullptr;
inline void (*pad_poll)(GCPadStatus* status) = nullptr;
inline void (*draw_overlay)() = nullptr;

inline std::atomic<bool> menu_open{false};
inline std::atomic<bool> game_held{false};
inline std::atomic<bool> quit_requested{false};
inline std::atomic<int> display_mode{-1};
inline std::atomic<float> flat_scale{0.0f};
}
