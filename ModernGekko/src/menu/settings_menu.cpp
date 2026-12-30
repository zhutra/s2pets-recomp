#include "settings_menu.h"

#include "button_images.h"
#include "pets_look.h"

#include <algorithm>
#include <array>
#include <atomic>
#include <chrono>
#include <cmath>
#include <cstdio>
#include <cstdlib>
#include <cstring>
#include <filesystem>
#include <fstream>
#include <mutex>
#include <string_view>
#include <utility>
#include <vector>

#include "Common/CommonTypes.h"
#include "Common/Config/Config.h"
#include "Common/FileUtil.h"
#include "Common/GameHooks.h"
#include "Common/Swap.h"
#include "Core/Config/GraphicsSettings.h"
#include "Core/Config/MainSettings.h"
#include "Core/HW/GCPad.h"
#include "Core/HW/GCPadEmu.h"
#include "Core/HW/Memmap.h"
#include "Core/System.h"
#include "InputCommon/ControlReference/ControlReference.h"
#include "InputCommon/ControllerEmu/Control/Control.h"
#include "InputCommon/ControllerEmu/ControlGroup/ControlGroup.h"
#include "InputCommon/ControllerEmu/ControllerEmu.h"
#include "InputCommon/ControllerInterface/ControllerInterface.h"
#include "InputCommon/GCPadStatus.h"
#include "VideoCommon/VideoConfig.h"

namespace ciface::SDL
{
bool IsXboxPad(const Core::Device& device);
}

namespace settings_menu
{
namespace
{
using GameHooks::MenuKey;
using Clock = std::chrono::steady_clock;
using pets_look::Key;

std::mutex s_mutex;
Settings s_now;
std::string s_path;
std::string s_frontend_config;
int s_row = 0;
bool s_apply = true;
bool s_intro_at_start = true;
bool s_save_failed = false;
bool s_display_saved = false;
bool s_controls_page = false;
bool s_pad_used = false;

struct Control
{
  std::string original;
  std::vector<Key> keyboard, pad;
};
std::vector<Control> s_controls;

std::atomic<bool> s_waiting_for_release{false};

constexpr const char* BUTTONS_LABEL = "Controller style";
int ControlsRow();
int QuitRow();
bool s_mouse_used = false;
float s_mouse_x = -1, s_mouse_y = -1;
struct Rect
{
  float x0, y0, x1, y1;
  bool Has(float x, float y) const { return x >= x0 && x < x1 && y >= y0 && y < y1; }
};
struct Hit
{
  Rect row, left;
};
std::vector<Hit> s_hits;
Rect s_close_hit{};

struct Row
{
  const char* name;
  const char* help;
  std::vector<std::pair<int, const char*>> choices;
  int (*get)(const Settings&);
  void (*set)(Settings&, int);
  bool next_start = false;
};

const std::vector<Row>& Rows()
{
  static const std::vector<Row> rows = {
      {"Display mode",
#ifdef _WIN32
       "Alt+Enter switches between the window and the full screen.",
#else
       std::getenv("GAMESCOPE_WAYLAND_DISPLAY") ?
           "In Gaming Mode the game always fills the screen. This choice is for the desktop." :
           "Alt+Enter switches between the window and the full screen. On Linux, Borderless and "
           "Fullscreen are the same.",
#endif
       {{0, "Windowed"}, {1, "Borderless"}, {2, "Fullscreen"}},
       [](const Settings& s) { return s.display; },
       [](Settings& s, int v) { s.display = v; }},
      {"Resolution",
       "How sharp the game is drawn. Lower it if the game slows down.",
       {{1, "Original"}, {2, "720p"}, {3, "1080p"}, {4, "1440p"}, {6, "4K"}},
       [](const Settings& s) { return s.resolution; },
       [](Settings& s, int v) { s.resolution = v; }},
      {"Aspect ratio",
       "16:9 shows more of the world on both sides. 4:3 is the original picture.",
       {{1, "16:9"}, {0, "4:3"}},
       [](const Settings& s) { return int(s.wide); },
       [](Settings& s, int v) { s.wide = v != 0; }},
      {"Antialiasing",
       "Smooths jagged edges. Higher values need a faster graphics chip. Applied when you close "
       "this menu, after a short wait.",
       {{1, "Off"}, {2, "2x"}, {4, "4x"}, {8, "8x"}},
       [](const Settings& s) { return s.antialiasing; },
       [](Settings& s, int v) { s.antialiasing = v; }},
      {"Frame rate",
       "60 FPS is the smoothest. 30 FPS is easier on slower computers. The game's speed stays the "
       "same.",
       {{60, "60 FPS"}, {30, "30 FPS"}},
       [](const Settings& s) { return s.frame_rate; },
       [](Settings& s, int v) { s.frame_rate = v; }},
      {"Intro movies",
       "Play the movies when the game starts.",
       {{1, "On"}, {0, "Off"}},
       [](const Settings& s) { return int(s.intro); },
       [](Settings& s, int v) { s.intro = v != 0; },
       true},
      {BUTTONS_LABEL,
       "The buttons shown in the game's instructions. Auto shows Xbox buttons with an Xbox "
       "controller, and GameCube buttons otherwise.",
       {{0, "Auto"}, {2, "Xbox"}, {1, "GameCube"}},
       [](const Settings& s) { return s.button_images; },
       [](Settings& s, int v) { s.button_images = v; }},
  };
  return rows;
}

constexpr std::array KEYS = {"display_mode", "resolution",   "aspect_16_9",  "antialiasing",
                             "frame_rate",   "intro_movies", "button_images"};

int ControlsRow()
{
  return int(Rows().size());
}

int QuitRow()
{
  return ControlsRow() + 1;
}

void Load()
{
  std::ifstream in(s_path);
  std::string line;
  while (std::getline(in, line))
  {
    const size_t eq = line.find('=');
    if (eq == std::string::npos || line[0] == '#')
      continue;
    int value;
    if (std::sscanf(line.c_str() + eq + 1, "%d", &value) != 1)
      continue;
    for (size_t i = 0; i < KEYS.size(); ++i)
    {
      const Row& row = Rows()[i];
      if (line.compare(0, eq, KEYS[i]) == 0 &&
          std::ranges::any_of(row.choices, [&](const auto& c) { return c.first == value; }))
      {
        row.set(s_now, value);
        s_display_saved |= i == 0;
      }
    }
  }
}

bool SaveFullscreen(bool fullscreen)
{
  std::string text, line;
  bool found = false, same = false;
  {
    std::ifstream in(s_frontend_config);
    if (!in)
      return true;
    const std::string wanted = std::string("fullscreen=") + (fullscreen ? "true" : "false");
    while (std::getline(in, line))
    {
      if (line.starts_with("fullscreen="))
      {
        found = true;
        same = line == wanted;
        line = wanted;
      }
      text += line + '\n';
    }
  }
  if (!found || same)
    return true;
  const std::string temporary = s_frontend_config + ".new";
  {
    std::ofstream out(temporary, std::ios::trunc);
    out << text;
    out.flush();
    if (!out)
      return false;
  }
  std::error_code error;
  std::filesystem::rename(temporary, s_frontend_config, error);
  return !error;
}

void Save()
{
  const std::string temporary = s_path + ".new";
  bool good;
  {
    std::ofstream out(temporary, std::ios::trunc);
    out << "# Written by the settings menu (F1, or View+Menu on a controller).\n";
    for (size_t i = 0; i < KEYS.size(); ++i)
      out << KEYS[i] << '=' << Rows()[i].get(s_now) << '\n';
    out.flush();
    good = out.good();
  }
  std::error_code error;
  if (good)
    std::filesystem::rename(temporary, s_path, error);
  s_save_failed = !SaveFullscreen(s_now.display != 0) || !good || error;
}

void Change(int row_index, int step)
{
  const Row& row = Rows()[row_index];
  const int count = int(row.choices.size());
  int at = 0;
  for (int i = 0; i < count; ++i)
    if (row.choices[i].first == row.get(s_now))
      at = i;
  row.set(s_now, row.choices[(at + step + count) % count].first);
  s_apply = true;
  GameHooks::display_mode = s_now.display;
  Save();
}

void SetOpen(bool open)
{
  GameHooks::menu_open = open;
  s_controls_page = false;
  s_mouse_used = false;
  s_mouse_x = s_mouse_y = -1;
}

void Use(int row, int step)
{
  if (row == QuitRow())
    GameHooks::quit_requested = true;
  else if (row == ControlsRow())
    s_controls_page = true;
  else
    Change(row, step);
}

bool OnKey(MenuKey key)
{
  std::lock_guard lock(s_mutex);
  if (key == MenuKey::Toggle)
  {
    SetOpen(!GameHooks::menu_open);
    return true;
  }
  if (key == MenuKey::SwitchFullscreen)
  {
    s_waiting_for_release = true;
    static int full = 1;
    if (s_now.display != 0)
      full = s_now.display;
    s_now.display = s_now.display != 0 ? 0 : full;
    GameHooks::display_mode = s_now.display;
    Save();
    return true;
  }
  if (!GameHooks::menu_open || key == MenuKey::Other)
    return false;
  s_mouse_used = false;
  if (s_controls_page)
  {
    if (key == MenuKey::Back || key == MenuKey::Accept)
      s_controls_page = false;
    return true;
  }
  const int count = QuitRow() + 1;
  switch (key)
  {
  case MenuKey::Up:
    s_row = (s_row + count - 1) % count;
    break;
  case MenuKey::Down:
    s_row = (s_row + 1) % count;
    break;
  case MenuKey::Left:
    if (s_row < ControlsRow())
      Change(s_row, -1);
    break;
  case MenuKey::Right:
    if (s_row != QuitRow())
      Use(s_row, 1);
    break;
  case MenuKey::Accept:
    Use(s_row, 1);
    break;
  default:
    SetOpen(false);
  }
  return true;
}

bool OnKeyboard(MenuKey key)
{
  {
    std::lock_guard lock(s_mutex);
    s_pad_used = false;
  }
  return OnKey(key);
}

bool OnMouse(float x, float y, bool pressed)
{
  std::lock_guard lock(s_mutex);
  if (!GameHooks::menu_open)
    return false;
  const bool moved = s_mouse_x >= 0 && std::abs(x - s_mouse_x) + std::abs(y - s_mouse_y) > 0.002f;
  if (s_mouse_x < 0 || moved)
  {
    s_mouse_x = x;
    s_mouse_y = y;
  }
  if (!moved && !pressed)
    return true;
  s_mouse_used = true;
  s_pad_used = false;
  if (s_controls_page)
  {
    if (pressed && s_close_hit.Has(x, y))
      s_controls_page = false;
    return true;
  }
  for (size_t i = 0; i < s_hits.size(); ++i)
  {
    if (!s_hits[i].row.Has(x, y))
      continue;
    s_row = int(i);
    if (pressed)
      Use(s_row, s_hits[i].left.Has(x, y) ? -1 : 1);
    return true;
  }
  if (pressed && s_close_hit.Has(x, y))
    SetOpen(false);
  return true;
}

constexpr float WIDE_FLAT_SCALE = 0.7325f;

void Apply(const Settings& s)
{
  Config::SetCurrent(Config::GFX_EFB_SCALE, s.resolution);
  Config::SetCurrent(Config::GFX_ASPECT_RATIO,
                     s.wide ? AspectMode::CustomStretch : AspectMode::ForceStandard);
  Config::SetCurrent(Config::GFX_CUSTOM_ASPECT_RATIO_WIDTH, 16);
  Config::SetCurrent(Config::GFX_CUSTOM_ASPECT_RATIO_HEIGHT, 9);
  Config::SetCurrent(Config::GFX_CROP_CUSTOM, s.wide);
  Config::SetCurrent(Config::GFX_CROP_CUSTOM_RIGHT, 1);
  static const bool unlimited = std::getenv("MODERNGEKKO_UNLIMITED") != nullptr;
  Config::SetCurrent(Config::MAIN_EMULATION_SPEED, unlimited ? 0.0f : 1.0f);
  GameHooks::flat_scale = s.wide ? WIDE_FLAT_SCALE : 1.0f;
}

void ApplyCamera(bool wide)
{
  constexpr u32 ADDRESS = 0x00441C78, NARROW = 0x3FAAAAAB, WIDE = 0x3FE38E39;
  u8* const ram = Core::System::GetInstance().GetMemory().GetPointerForRange(ADDRESS, 4);
  if (!ram)
    return;
  u32 value;
  std::memcpy(&value, ram, 4);
  value = Common::swap32(value);
  const u32 wanted = wide ? WIDE : NARROW;
  if (value == wanted || (value != NARROW && value != WIDE))
    return;
  value = Common::swap32(wanted);
  std::memcpy(ram, &value, 4);
}

void ApplyFrameRate(int frame_rate)
{
  constexpr u32 SHOWN_AT = 0x0052AA54, WAIT_UNTIL = 0x00563FF0;
  const auto& memory = Core::System::GetInstance().GetMemory();
  const u8* const shown_at = memory.GetPointerForRange(SHOWN_AT, 4);
  u8* const wait_until = memory.GetPointerForRange(WAIT_UNTIL, 4);
  if (frame_rate != 30 || !shown_at || !wait_until ||
      std::memcmp(shown_at, wait_until, 4) != 0)
  {
    return;
  }
  u32 refresh;
  std::memcpy(&refresh, shown_at, 4);
  if (refresh == 0)
    return;
  refresh = Common::swap32(Common::swap32(refresh) + 1);
  std::memcpy(wait_until, &refresh, 4);
}

struct Buttons
{
  bool up, down, left, right, accept, back, view, menu;
  bool xbox;
  bool any;
};

Buttons ReadControllers()
{
  Buttons b{};
  bool found = false;
  for (const auto& device : g_controller_interface.GetAllDevices())
  {
    if (device->GetSource() != "SDL" && device->GetSource() != "XInput")
      continue;
    if (!found && device->GetSource() == "SDL" && device->FindInput("Left X+"))
    {
      found = true;
      b.xbox = ciface::SDL::IsXboxPad(*device);
    }
    const auto held = [&](const char* name) {
      const auto* input = device->FindInput(name);
      return input && input->GetState() > 0.5;
    };
    b.up |= held("Pad N") || held("Left Y+");
    b.down |= held("Pad S") || held("Left Y-");
    b.left |= held("Pad W") || held("Left X-");
    b.right |= held("Pad E") || held("Left X+");
    b.accept |= held("Button S") || held("Button A");
    b.back |= held("Button E") || held("Button B");
    b.view |= held("Back");
    b.menu |= held("Start");
    for (const char* const name :
         {"Button W", "Button X", "Button N", "Button Y", "Shoulder L", "Shoulder R", "Trigger L",
          "Trigger R", "Thumb L", "Thumb R", "Right X+", "Right X-", "Right Y+", "Right Y-"})
      b.any |= held(name);
  }
  b.any |= b.up || b.down || b.left || b.right || b.accept || b.back || b.view || b.menu;
  return b;
}

struct Binding
{
  std::vector<std::string> keyboard, pad;
};

void AddBinding(const std::string& expression, Binding* to)
{
  std::string name;
  bool inside = false, pad = false;
  const auto finish = [&] {
    if (!name.empty())
      (pad ? to->pad : to->keyboard).push_back(name);
    name.clear();
    pad = false;
  };
  for (const char c : expression)
  {
    if (c == '`')
    {
      inside = !inside;
      if (inside && !name.empty())
        name += '+';
    }
    else if (inside && c == ':')
    {
      name.clear();
      pad = true;
    }
    else if (inside)
      name += c;
    else if (c == '|')
      finish();
  }
  finish();
}

Binding Read(PadGroup group, std::initializer_list<int> controls)
{
  Binding result;
  const auto& all = Pad::GetGroup(0, group)->controls;
  for (const int i : controls)
    if (i < int(all.size()))
      AddBinding(all[i]->control_ref->GetExpression(), &result);
  return result;
}

std::string KeyName(const std::string& name)
{
  if (name.find("Axis") != std::string::npos)
    return "Middle mouse drag";
  static constexpr std::pair<std::string_view, const char*> NAMES[] = {
#ifdef _WIN32
      {"Click 0", "Left click"},  {"Click 1", "Right click"}, {"Click 2", "Middle click"},
      {"Click 6", "Wheel up"},    {"Click 7", "Wheel down"},  {"BACK", "Backspace"},
#else
      {"Click 1", "Left click"},  {"Click 3", "Right click"}, {"Click 2", "Middle click"},
      {"Click 4", "Wheel up"},    {"Click 5", "Wheel down"},
#endif
      {"BackSpace", "Backspace"},  {"space", "Space"},         {"SPACE", "Space"},         {"Return", "Enter"},
      {"RETURN", "Enter"},        {"Escape", "Esc"},          {"ESCAPE", "Esc"},
      {"UP", "Up"},               {"DOWN", "Down"},           {"LEFT", "Left"},
      {"RIGHT", "Right"},
  };
  for (const auto& [engine, ours] : NAMES)
    if (name == engine)
      return ours;
  return name;
}

Key XboxKey(const std::string& name)
{
  static const std::pair<std::string_view, Key> NAMES[] = {
      {"Button S", {Key::Round, "A"}},       {"Button E", {Key::Round, "B"}},
      {"Button W", {Key::Round, "X"}},       {"Button N", {Key::Round, "Y"}},
      {"Shoulder L", {Key::Shoulder, "LB"}}, {"Shoulder R", {Key::Shoulder, "RB"}},
      {"Trigger L", {Key::Shoulder, "LT"}},  {"Trigger R", {Key::Shoulder, "RT"}},
      {"Thumb L", {Key::Stick, "L"}},        {"Thumb R", {Key::Stick, "R"}},
      {"Start", {Key::Shoulder, "Menu"}},    {"Back", {Key::Shoulder, "View"}},
      {"Pad N", {Key::Cross, "Up"}},         {"Pad S", {Key::Cross, "Down"}},
      {"Pad W", {Key::Cross, "Left"}},       {"Pad E", {Key::Cross, "Right"}},
  };
  for (const auto& [engine, ours] : NAMES)
    if (name == engine)
      return ours;
  if (name.starts_with("Left "))
    return {Key::Stick, "L"};
  if (name.starts_with("Right "))
    return {Key::Stick, "R"};
  return {Key::Shoulder, name};
}

void AddWay(std::vector<Key>* to, std::initializer_list<Key> keys)
{
  if (!to->empty())
    to->push_back({Key::Sign, "/"});
  to->insert(to->end(), keys);
}

Control Single(const char* original, const Binding& from)
{
  Control result{original};
  for (const std::string& name : from.keyboard)
    AddWay(&result.keyboard, {{Key::Cap, KeyName(name)}});
  for (const std::string& name : from.pad)
    if (Key key = XboxKey(name); std::ranges::none_of(result.pad, [&](const Key& k) {
          return k.kind == key.kind && k.name == key.name;
        }))
      result.pad.push_back(std::move(key));
  return result;
}

Control Directions(const char* original, PadGroup group)
{
  std::array<Binding, 4> ways;
  size_t alternatives = 99;
  for (int i = 0; i < 4; ++i)
  {
    ways[i] = Read(group, {i});
    alternatives = std::min(alternatives, ways[i].keyboard.size());
  }
  Control result = Single(original, ways[0]);
  if (!result.pad.empty() && result.pad[0].kind == Key::Cross)
    result.pad = {{Key::Cross, ""}};
  result.keyboard.clear();
  for (size_t a = 0; a < alternatives; ++a)
  {
    const auto name = [&](int way) { return KeyName(ways[way].keyboard[a]); };
    if (name(0) == "Up" && name(1) == "Down" && name(2) == "Left" && name(3) == "Right")
      AddWay(&result.keyboard, {{Key::Cap, "Arrow keys"}});
    else if (name(0) == name(1))
      AddWay(&result.keyboard, {{Key::Cap, name(0)}});
    else
      AddWay(&result.keyboard, {{Key::Cap, name(0)}, {Key::Cap, name(2)}, {Key::Cap, name(1)}, {Key::Cap, name(3)}});
  }
  for (const Binding& way : ways)
    for (size_t a = alternatives; a < way.keyboard.size(); ++a)
      AddWay(&result.keyboard, {{Key::Cap, KeyName(way.keyboard[a])}});
  return result;
}

std::vector<Control> ReadControls()
{
  const auto lock = ControllerEmu::EmulatedController::GetStateLock();
  const auto button = [](const char* original, int index) {
    return Single(original, Read(PadGroup::Buttons, {index}));
  };
  std::vector<Control> result = {
      button("A", 0),
      button("B", 1),
      button("X", 2),
      button("Y", 3),
      button("Z", 4),
      Single("L", Read(PadGroup::Triggers, {0, 2})),
      Single("R", Read(PadGroup::Triggers, {1, 3})),
      button("Start", 5),
      Directions("Control Stick", PadGroup::MainStick),
      Directions("C-Stick", PadGroup::CStick),
      Directions("D-pad", PadGroup::DPad),
      {"Opens Settings",
       {{Key::Cap, "F1"}},
       {{Key::Shoulder, "View"}, {Key::Sign, "+"}, {Key::Shoulder, "Menu"}}},
  };
  if (std::all_of(result.begin(), result.end() - 1, [](const Control& c) { return c.pad.empty(); }))
  {
    const char* const usual[] = {"Button S",  "Button E",  "Button W", "Button N", "Shoulder R", "Trigger L",
                                 "Trigger R", "Start",     "Left Y+",  "Right Y+"};
    for (size_t i = 0; i < std::size(usual); ++i)
      result[i].pad = {XboxKey(usual[i])};
    result[10].pad = {{Key::Cross, ""}};
  }
  return result;
}

void OnPad(GCPadStatus* status)
{
  static Clock::time_point repeat_at, polled_at;
  static bool chord = false;
  static MenuKey repeating = MenuKey::Toggle;
  static Buttons last{};
  const auto now = Clock::now();

  Settings settings;
  bool apply;
  {
    std::lock_guard lock(s_mutex);
    settings = s_now;
    apply = std::exchange(s_apply, false);
  }
  if (apply)
    Apply(settings);
  if (!GameHooks::menu_open && Config::Get(Config::GFX_MSAA) != u32(settings.antialiasing))
    Config::SetCurrent(Config::GFX_MSAA, u32(settings.antialiasing));
  ApplyCamera(settings.wide);
  ApplyFrameRate(settings.frame_rate);

  if (now - polled_at >= std::chrono::milliseconds(8))
  {
    polled_at = now;
    const Buttons b = ReadControllers();
    {
      std::lock_guard lock(s_mutex);
      s_pad_used |= b.any;
    }
    static Clock::time_point listed_at;
    if (GameHooks::menu_open && now - listed_at >= std::chrono::milliseconds(250))
    {
      listed_at = now;
      std::vector<Control> controls = ReadControls();
      std::lock_guard lock(s_mutex);
      s_controls = std::move(controls);
    }
    const bool both = b.view && b.menu;
    if (both && !chord)
      OnKey(MenuKey::Toggle);
    chord = both;

    if (GameHooks::menu_open)
    {
      const std::array<std::pair<bool, MenuKey>, 4> directions = {{{b.up, MenuKey::Up},
                                                                   {b.down, MenuKey::Down},
                                                                   {b.left, MenuKey::Left},
                                                                   {b.right, MenuKey::Right}}};
      bool any = false;
      for (const auto& [held, key] : directions)
      {
        if (!held)
          continue;
        any = true;
        if (repeating != key)
        {
          repeating = key;
          repeat_at = now + std::chrono::milliseconds(400);
          OnKey(key);
        }
        else if (now >= repeat_at)
        {
          repeat_at = now + std::chrono::milliseconds(120);
          OnKey(key);
        }
        break;
      }
      if (!any)
        repeating = MenuKey::Toggle;
      if (b.accept && !last.accept)
        OnKey(MenuKey::Accept);
      if (b.back && !last.back)
        OnKey(MenuKey::Back);
    }
    last = b;
  }

  button_images::Update(settings.button_images == 2 ||
                        (settings.button_images == 0 && last.xbox));

  const bool pressed = status->button != 0 || chord;
  if (GameHooks::menu_open)
    s_waiting_for_release = true;
  else if (!pressed)
    s_waiting_for_release = false;
  if (s_waiting_for_release || chord)
  {
    const bool connected = status->isConnected;
    *status = GCPadStatus{};
    status->isConnected = connected;
  }
}

ImFont* Font()
{
  static ImFont* const menu_font = [] {
    const std::string file = File::GetSysDirectory() + "Resources/Menu_Font.ttf";
    return File::Exists(file) ? ImGui::GetIO().Fonts->AddFontFromFileTTF(file.c_str()) : nullptr;
  }();
  return menu_font ? menu_font : ImGui::GetFont();
}

void DrawSettings(ImDrawList* list, ImFont* font, ImVec2 a, ImVec2 b, float u,
                  const auto& fraction)
{
  using namespace pets_look;
  const auto& rows = Rows();
  const int count = QuitRow() + 1;
  const float pitch = 78 * u, high = 64 * u, text = 33 * u;
  const ImVec2 well{a.x + 46 * u, a.y + 154 * u},
      end{b.x - 46 * u, well.y + 22 * u + pitch * count};
  Well(list, well, end, u);
  s_hits.resize(count);
  for (int i = 0; i < count; ++i)
  {
    const ImVec2 p{well.x + 24 * u, well.y + 18 * u + pitch * i}, q{end.x - 24 * u, p.y + high};
    const float middle = (p.y + q.y) / 2;
    Line(list, p, q, u, i == s_row);
    s_hits[i] = {fraction(p, q), {}};
    Text(list, font, text, {p.x + 28 * u, middle - text / 2}, INK,
         i == QuitRow() ? "Quit game" : i == ControlsRow() ? "Controls" : rows[i].name);
    const float left = q.x - 400 * u, right = q.x - 40 * u;
    if (i == ControlsRow())
      Arrow(list, {right, middle}, 13 * u, u, 1);
    if (i >= ControlsRow())
      continue;
    const char* value = "";
    for (const auto& [number, name] : rows[i].choices)
      if (number == rows[i].get(s_now))
        value = name;
    list->AddRectFilled({left + 34 * u, middle - 22 * u}, {right - 34 * u, middle + 22 * u}, WHITE,
                        10 * u);
    Text(list, font, text, {(left + right) / 2, middle - text / 2}, INK, value, 0.5f);
    Arrow(list, {left, middle}, 13 * u, u, -1);
    Arrow(list, {right, middle}, 13 * u, u, 1);
    s_hits[i].left = fraction({left - 40 * u, p.y}, {left + 34 * u, q.y});
  }

  std::string help = s_row == ControlsRow() ? "Which key or button stands for which one on the GameCube controller." :
                     s_row == QuitRow()     ? "Closes the game. Anything you haven't saved is lost." :
                                              rows[s_row].help;
  if (s_save_failed)
    help = "These settings could not be saved.";
  else if (s_row < ControlsRow() && rows[s_row].next_start)
    help += s_now.intro == s_intro_at_start ? " Changes apply the next time you start the game." :
                                              " Saved. Applies the next time you start the game.";
  const ImVec2 strip{well.x - 7 * u, end.y + 18 * u}, strip_end{end.x + 7 * u, b.y - 86 * u};
  Strip(list, strip, strip_end, u);
  const float size = 27 * u, wrap = strip_end.x - strip.x - 48 * u;
  const float tall = font->CalcTextSizeA(size, FLT_MAX, wrap, help.c_str()).y;
  Text(list, font, size, {strip.x + 24 * u, (strip.y + strip_end.y - tall) / 2}, SOFT_INK, help, 0,
       wrap);

  const char* const does = s_row == ControlsRow() ? "Open" : s_row == QuitRow() ? "Quit" : "Change";
  DrawHints(list, font,
            s_pad_used ? std::vector<Hint>{{{{Key::Cross, ""}}, "Choose"},
                                           {{{Key::Round, "A"}}, does},
                                           {{{Key::Round, "B"}}, "Close"}} :
                         std::vector<Hint>{{{{Key::Cap, "Arrow keys"}}, "Choose"},
                                           {{{Key::Cap, "Enter"}}, does},
                                           {{{Key::Cap, "Esc"}}, "Close"}},
            (a.x + b.x) / 2, b.y - 54 * u, u);
}

void DrawControls(ImDrawList* list, ImFont* font, ImVec2 a, ImVec2 b, float u)
{
  using namespace pets_look;
  const ImVec2 well{a.x + 46 * u, a.y + 154 * u}, end{b.x - 46 * u, b.y - 100 * u};
  Well(list, well, end, u);
  const float head = 58 * u, text = 30 * u, gap = 14 * u;
  const float at[] = {well.x + 48 * u, well.x + 340 * u, well.x + 604 * u};
  const char* const heads[] = {"GameCube", "Xbox", "Keyboard and mouse"};
  for (int i = 0; i < 3; ++i)
    Text(list, font, text, {at[i], well.y + 21 * u}, SOFT_INK, heads[i]);
  const int count = int(s_controls.size());
  const float pitch = (end.y - well.y - 24 * u - head - gap) / std::max(count, 12);
  const auto keys = [&](const std::vector<Key>& what, float x, float y, float room) {
    const float wide = DrawKeys(nullptr, font, what, 0, y, u);
    DrawKeys(list, font, what, x, y, wide > room ? u * room / wide : u);
  };
  for (int i = 0; i < count; ++i)
  {
    const ImVec2 p{well.x + 22 * u, well.y + 14 * u + head + i * pitch + (i == count - 1 ? gap : 0)},
        q{end.x - 22 * u, p.y + pitch - 7 * u};
    Line(list, p, q, u, false);
    const float middle = (p.y + q.y) / 2;
    Text(list, font, text, {at[0], middle - text / 2}, INK, s_controls[i].original);
    keys(s_controls[i].pad, at[1], middle, at[2] - at[1] - 20 * u);
    keys(s_controls[i].keyboard, at[2], middle, q.x - at[2] - 22 * u);
  }
  DrawHints(list, font, {{{s_pad_used ? Key{Key::Round, "B"} : Key{Key::Cap, "Esc"}}, "Back"}},
            (a.x + b.x) / 2, b.y - 54 * u, u);
}

void OnDraw()
{
  if (!GameHooks::menu_open)
    return;
  std::lock_guard lock(s_mutex);
  const ImVec2 screen = ImGui::GetIO().DisplaySize;
  if (screen.x < 1 || screen.y < 1)
    return;
  ImDrawList* const list = ImGui::GetForegroundDrawList();
  ImFont* const font = Font();
  const float u = std::min(screen.y / 1080.0f, screen.x / 1340.0f);
  const float width = 1320 * u, height = 1050 * u;
  const ImVec2 a{(screen.x - width) / 2, (screen.y - height) / 2}, b{a.x + width, a.y + height};
  const auto fraction = [&](ImVec2 p, ImVec2 q) {
    return Rect{p.x / screen.x, p.y / screen.y, q.x / screen.x, q.y / screen.y};
  };

  list->AddRectFilled({0, 0}, screen, IM_COL32(0, 0, 0, 90));
  pets_look::Panel(list, a, b, u);
  const ImVec2 bar{a.x + 40 * u, a.y + 48 * u}, bar_end{b.x - 40 * u, a.y + 124 * u};
  pets_look::TitleBar(list, bar, bar_end, u);
  pets_look::Text(list, font, 43 * u, {a.x + (s_controls_page ? 92 : 98) * u, a.y + 65 * u}, pets_look::INK,
                  s_controls_page ? "Controls" : "Settings");
  const ImVec2 close{bar_end.x - 42 * u, (bar.y + bar_end.y) / 2};
  s_close_hit = fraction({close.x - 34 * u, close.y - 34 * u}, {close.x + 34 * u, close.y + 34 * u});
  pets_look::Close(list, close, u, s_mouse_used && s_close_hit.Has(s_mouse_x, s_mouse_y));

  if (s_controls_page)
    DrawControls(list, font, a, b, u);
  else
    DrawSettings(list, font, a, b, u, fraction);
}
}

const Settings& Start(const std::string& path, const std::string& frontend_config, bool& fullscreen)
{
  std::lock_guard lock(s_mutex);
  s_path = path;
  s_frontend_config = frontend_config;
  s_now = Settings{};
  Load();
  if (!s_display_saved)
    Save();
  else if (const char* const launcher = std::getenv("RECOMPLAUNCHER"); launcher && *launcher == '1')
    fullscreen = s_now.display != 0;
  else if (!fullscreen)
    s_now.display = 0;
  else if (s_now.display == 0)
    s_now.display = 1;
  GameHooks::display_mode = s_now.display;
  s_intro_at_start = s_now.intro;
  s_apply = true;
  s_row = 0;
  GameHooks::flat_scale = s_now.wide ? WIDE_FLAT_SCALE : 1.0f;
  GameHooks::menu_open = false;
  GameHooks::quit_requested = false;
  GameHooks::menu_key = &OnKeyboard;
  GameHooks::menu_mouse = &OnMouse;
  GameHooks::pad_poll = &OnPad;
  GameHooks::draw_overlay = &OnDraw;
  return s_now;
}

void ApplyNow()
{
  if (!GameHooks::pad_poll)
    return;
  Apply(s_now);
  Config::SetCurrent(Config::GFX_MSAA, u32(s_now.antialiasing));
}

void Stop()
{
  GameHooks::menu_key = nullptr;
  GameHooks::menu_mouse = nullptr;
  GameHooks::pad_poll = nullptr;
  GameHooks::draw_overlay = nullptr;
  GameHooks::display_mode = -1;
  GameHooks::menu_open = false;
  GameHooks::flat_scale = 0.0f;
}
}
