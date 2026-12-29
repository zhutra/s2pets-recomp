#include <SDL3/SDL.h>
#include <SDL3/SDL_main.h>
#include <imgui.h>
#include <imgui_impl_sdl3.h>
#include <imgui_impl_sdlrenderer3.h>

#include <algorithm>
#include <cmath>
#include <cstdint>
#include <cstdio>
#include <cstdlib>
#include <cstring>
#include <filesystem>
#include <fstream>
#include <optional>
#include <string>
#include <utility>
#include <vector>

#include "s2pets_browser.hpp"
#ifdef _WIN32
#include "s2pets_windows.hpp"
#endif

namespace fs = std::filesystem;

namespace
{
using namespace s2pets;

constexpr const char* TITLE = "The Sims 2: Pets";
constexpr const char* DISC_ID = "G4OE69";

fs::path FromEnvironment(const char* name, const fs::path& otherwise)
{
  const char* const value = std::getenv(name);
  return value && *value ? fs::path(value) : otherwise;
}

std::string CheckDisc(const fs::path& image)
{
  std::error_code ec;
  const std::uint64_t size = fs::file_size(image, ec);
  std::ifstream in(image, std::ios::binary);
  std::vector<unsigned char> head(0x440);
  const auto read = [&](std::uint64_t at, std::vector<unsigned char>& to) {
    in.clear();
    in.seekg(std::streamoff(at));
    return bool(in.read(reinterpret_cast<char*>(to.data()), std::streamsize(to.size())));
  };
  const auto u32 = [](const std::vector<unsigned char>& from, size_t at) {
    return std::uint32_t(from[at]) << 24 | from[at + 1] << 16 | from[at + 2] << 8 | from[at + 3];
  };
  if (ec || !in)
    return "This file can't be read.";
  if (!read(0, head) || std::memcmp(head.data(), DISC_ID, 6) != 0 || u32(head, 0x1c) != 0xc2339f3d)
    return "This is not the right disc.";

  const std::string damaged = "This file is damaged or incomplete.";
  const std::uint32_t table_at = u32(head, 0x424), table_size = u32(head, 0x428);
  if (table_size < 12 || table_size > 16 * 1024 * 1024 || std::uint64_t(table_at) + table_size > size)
    return damaged;
  std::vector<unsigned char> table(table_size);
  if (!read(table_at, table))
    return damaged;
  const std::uint64_t entries = u32(table, 8);
  if (entries * 12 > table_size)
    return damaged;
  for (size_t i = 1; i < entries; ++i)
  {
    if (table[i * 12] == 0 && std::uint64_t(u32(table, i * 12 + 4)) + u32(table, i * 12 + 8) > size)
      return damaged;
  }
  return {};
}

#ifndef _WIN32
class Child
{
public:
  ~Child() { Stop(); }

  bool Start(const std::vector<std::string>& command)
  {
    std::vector<const char*> args;
    for (const auto& a : command)
      args.push_back(a.c_str());
    args.push_back(nullptr);
    const SDL_PropertiesID props = SDL_CreateProperties();
    SDL_SetPointerProperty(props, SDL_PROP_PROCESS_CREATE_ARGS_POINTER, args.data());
    SDL_SetNumberProperty(props, SDL_PROP_PROCESS_CREATE_STDIN_NUMBER, SDL_PROCESS_STDIO_NULL);
    SDL_SetNumberProperty(props, SDL_PROP_PROCESS_CREATE_STDOUT_NUMBER, SDL_PROCESS_STDIO_APP);
    SDL_SetBooleanProperty(props, SDL_PROP_PROCESS_CREATE_STDERR_TO_STDOUT_BOOLEAN, true);
    m_process = SDL_CreateProcessWithProperties(props);
    SDL_DestroyProperties(props);
    return m_process != nullptr;
  }

  template <typename F>
  std::optional<int> Poll(F&& line)
  {
    if (!m_process)
      return std::nullopt;
    Read(line);
    int code = 0;
    if (!SDL_WaitProcess(m_process, false, &code))
      return std::nullopt;
    Read(line);
    if (!m_partial.empty())
      line(std::exchange(m_partial, {}));
    SDL_DestroyProcess(m_process);
    m_process = nullptr;
    return code;
  }

  void Stop()
  {
    if (!m_process)
      return;
    SDL_KillProcess(m_process, false);
    int code;
    SDL_WaitProcess(m_process, true, &code);
    SDL_DestroyProcess(m_process);
    m_process = nullptr;
  }

private:
  template <typename F>
  void Read(F& line)
  {
    SDL_IOStream* const out = SDL_GetProcessOutput(m_process);
    char buffer[4096];
    while (const size_t n = out ? SDL_ReadIO(out, buffer, sizeof buffer) : 0)
    {
      m_partial.append(buffer, n);
      for (size_t end; (end = m_partial.find('\n')) != std::string::npos;)
      {
        line(m_partial.substr(0, end));
        m_partial.erase(0, end + 1);
      }
    }
  }
  SDL_Process* m_process = nullptr;
  std::string m_partial;
};
#endif

struct View
{
  std::string heading, text, note;
  int percent = -1;
  std::string button;
};

struct Areas
{
  ImVec4 close, button;
};

Areas Draw(const View& view, ImVec2 mouse)
{
  const ImVec2 screen = ImGui::GetIO().DisplaySize;
  ImDrawList* const list = ImGui::GetForegroundDrawList();
  ImFont* const font = ImGui::GetFont();
  const float u = std::min(screen.y / 1080.0f, screen.x / 1340.0f);
  const float width = 1200 * u, wrap = width - 188 * u;
  const auto height_of = [&](const std::string& text, float size) {
    return text.empty() ? 0.0f : font->CalcTextSizeA(size, FLT_MAX, wrap, text.c_str()).y + 26 * u;
  };
  const float bar = view.percent < 0 ? 0 : 84 * u;
  const float heading = height_of(view.heading, 38 * u), text = height_of(view.text, 30 * u);
  const float note = height_of(view.note, 30 * u), button = view.button.empty() ? 0 : 112 * u;
  const float inside = 40 * u + heading + bar + text + note + 14 * u;
  const float height = 154 * u + inside + button + 56 * u;
  const ImVec2 a{(screen.x - width) / 2, (screen.y - height) / 2}, b{a.x + width, a.y + height};
  const ImVec4 hit = DrawFrame(list, font, a, b, u, mouse, TITLE, 94);
  const ImVec2 well{a.x + 46 * u, a.y + 154 * u}, well_end{b.x - 46 * u, well.y + inside};
  Well(list, well, well_end, u);

  const float left = a.x + 94 * u, right = b.x - 94 * u;
  float y = well.y + 40 * u;
  Text(list, font, 38 * u, {left, y}, INK, view.heading, 0, wrap);
  y += heading;
  if (view.percent >= 0)
  {
    const std::string number = std::to_string(view.percent) + "%";
    const float bar_right = right - 116 * u, bar_height = 44 * u, round = 20 * u;
    list->AddRectFilled({left, y}, {bar_right, y + bar_height}, SOFT_INK, round);
    list->AddRectFilled({left + 4 * u, y + 4 * u}, {bar_right - 4 * u, y + bar_height - 4 * u}, LABEL, round);
    if (const float full = (bar_right - left) * view.percent / 100; full >= 1)
    {
      list->PushClipRect({left, y}, {left + full, y + bar_height}, true);
      Shaded(list, {left + 4 * u, y + 4 * u}, {bar_right - 4 * u, y + bar_height - 4 * u}, round,
             GREEN_LIGHT, GREEN);
      list->PopClipRect();
    }
    Text(list, font, 38 * u, {right, y + 3 * u}, INK, number, 1);
    y += bar;
  }
  Text(list, font, 30 * u, {left, y}, SOFT_INK, view.text, 0, wrap);
  y += text;
  if (!view.note.empty())
    Text(list, font, 30 * u, {left, y}, SOFT_INK, view.note, 0, wrap);
  ImVec4 press{};
  if (!view.button.empty())
  {
    const float half = std::max(190 * u, Width(font, 36 * u, view.button) / 2 + 50 * u);
    press = {screen.x / 2 - half, well_end.y + 32 * u, screen.x / 2 + half, well_end.y + 104 * u};
    Push(list, font, {press.x, press.y}, {press.z, press.w}, u, view.button);
  }
  return {hit, press};
}

int ControllerStyle(const fs::path& settings)
{
  std::ifstream in(settings);
  int style = 0;
  for (std::string line; std::getline(in, line);)
    if (line.starts_with("button_images="))
      style = std::atoi(line.c_str() + 14);
  return style;
}

std::vector<Hint> Hints(SDL_JoystickID pad, int style)
{
  if (pad == 0)
    return {{{{Key::Cap, "Arrow keys"}}, "Choose"},
            {{{Key::Cap, "Enter"}}, "Open"},
            {{{Key::Cap, "Backspace"}}, "Back"}};
  const auto button = [&](SDL_GamepadButton which, const char* otherwise) -> Key {
    if (style == 0)
      switch (SDL_GetGamepadButtonLabel(SDL_GetGamepadFromID(pad), which))
      {
      case SDL_GAMEPAD_BUTTON_LABEL_A: return {Key::Round, "A"};
      case SDL_GAMEPAD_BUTTON_LABEL_B: return {Key::Round, "B"};
      case SDL_GAMEPAD_BUTTON_LABEL_X: return {Key::Round, "X"};
      case SDL_GAMEPAD_BUTTON_LABEL_Y: return {Key::Round, "Y"};
      case SDL_GAMEPAD_BUTTON_LABEL_CROSS: return {Key::Shoulder, "Cross"};
      case SDL_GAMEPAD_BUTTON_LABEL_CIRCLE: return {Key::Shoulder, "Circle"};
      default: break;
      }
    return {Key::Round, otherwise};
  };
  return {{{{Key::Cross, ""}}, "Choose"},
          {{button(SDL_GAMEPAD_BUTTON_SOUTH, "A")}, "Open"},
          {{button(SDL_GAMEPAD_BUTTON_EAST, "B")}, "Back"}};
}

struct Step
{
  int from, to;
  const char* heading;
};
constexpr Step STEPS[] = {{0, 0, "Checking your disc image"},
                          {0, 1, "Copying the game's files from your disc image"},
                          {1, 2, "Translating the game for this computer"},
                          {2, 100, "Building the game"}};
}

int main(int, char**)
{
#ifdef _WIN32
  if (!s2pets::EnterProgramFolder())
    return 1;
  const s2pets::Places places = s2pets::FindPlaces();
  const fs::path user = places.user;
  if (s2pets::IsReady(places))
    return s2pets::Play(places);
#else
  const char* const base = SDL_GetBasePath();
  const fs::path root = FromEnvironment("S2PETS_ROOT", base ? fs::path(base) / "../../.." : fs::path("."));
  const fs::path user = FromEnvironment("S2PETS_USER_DIR", root / "play");
  const fs::path game = FromEnvironment("S2PETS_GAME_DIR", root / "extracted/G4OE69");
#endif
  std::error_code ec;
  fs::create_directories(user, ec);

  SDL_SetAppMetadata(TITLE, nullptr, "s2pets-recomp");
#ifndef _WIN32
  if (std::getenv("DISPLAY"))
    SDL_SetHintWithPriority(SDL_HINT_VIDEO_DRIVER, "x11", SDL_HINT_DEFAULT);
#endif
  SDL_setenv_unsafe("SDL_GAMECONTROLLER_ALLOW_STEAM_VIRTUAL_GAMEPAD", "1", 0);
  if (!SDL_Init(SDL_INIT_VIDEO | SDL_INIT_GAMEPAD))
  {
    std::fprintf(stderr, "%s\n", SDL_GetError());
    return 1;
  }
  SDL_Window* const window = SDL_CreateWindow(
      TITLE, 1280, 720,
      SDL_WINDOW_RESIZABLE | (std::getenv("GAMESCOPE_WAYLAND_DISPLAY") ? SDL_WINDOW_FULLSCREEN : 0));
  if (window)
    SDL_SetWindowPosition(window, SDL_WINDOWPOS_CENTERED, SDL_WINDOWPOS_CENTERED);
  SDL_Renderer* const renderer = window ? SDL_CreateRenderer(window, nullptr) : nullptr;
  if (!renderer)
  {
    std::fprintf(stderr, "%s\n", SDL_GetError());
    return 1;
  }
  ImGui::CreateContext();
  ImGuiIO& io = ImGui::GetIO();
  io.IniFilename = nullptr;
#ifdef _WIN32
  const fs::path root = places.program;
  for (const char* const at : {"system/Resources/Menu_Font.ttf"})
#else
  for (const char* const at : {"lib/ModernGekko/build/system/Resources/Menu_Font.ttf"})
#endif
  {
    if (fs::exists(root / at, ec))
    {
      io.Fonts->AddFontFromFileTTF((root / at).string().c_str());
      break;
    }
  }
  ImGui_ImplSDL3_InitForSDLRenderer(window, renderer);
  ImGui_ImplSDLRenderer3_Init(renderer);

  const fs::path log_path = user / "setup.log";
  std::ofstream log(log_path, std::ios::trunc);
#ifdef _WIN32
  s2pets::Builder child;
#else
  Child child;
#endif
  View view;
  std::string error;
  bool building = false, ready = false;
  size_t step = 0;
  Browser browser;
  const auto is_copied = [&] {
#ifdef _WIN32
    return s2pets::IsCopied(places);
#else
    return fs::is_regular_file(game / "sys/main.dol", ec);
#endif
  };
  const auto ask = [&](const std::string& heading) {
    view = {heading,
            "Your own disc image (.iso or .gcm) of The Sims 2: Pets for GameCube, USA version.",
            "It is only read and stays where it is. Once the game has started, you don't need it any more.",
            -1, "Select disc"};
  };
  const auto build = [&](const fs::path& image) {
    view = {STEPS[0].heading,
            "This happens only the first time. You can keep using the computer.",
            "The game starts by itself when this is done.", 0};
#ifdef _WIN32
    child.Start(places, image);
    building = true;
#else
    std::vector<std::string> command = {"bash", (root / "scripts/setup_game.sh").string()};
    if (!image.empty())
      command.push_back(image.string());
    building = child.Start(command);
    if (!building)
      error = SDL_GetError();
#endif
  };
  const auto press = [&] {
    if (building || browser.IsOpen() || view.button.empty())
      return;
    if (is_copied())
      build({});
    else
      browser.Open();
  };
  if (is_copied())
    build({});
  else
    ask("Select your disc image");

  bool quit = false;
  int frames = 0;
  SDL_JoystickID pad_used = 0;
  const int style = ControllerStyle(user / "settings.ini");
  int held = 0, stick = 0;
  Uint64 repeat_at = 0;
  const auto picked = [&](const fs::path& image) {
    if (image.empty())
      return;
    if (const std::string wrong = CheckDisc(image); wrong.empty())
      build(image);
    else
      ask(ToUtf8(image.filename()) + ": " + wrong);
  };
  const auto go = [&](int by) {
    if (browser.IsOpen())
      browser.Move(by);
  };
  const auto hold = [&](int to) {
    held = to;
    repeat_at = SDL_GetTicks() + 400;
    if (to != 0)
      go(to);
  };
  const auto accept = [&] {
    if (browser.IsOpen())
      picked(browser.Accept());
    else
      press();
  };
  const auto back = [&] {
    if (browser.IsOpen())
      browser.Back();
    else if (!building)
      quit = true;
  };
  while (!quit && !ready)
  {
    const auto ended = child.Poll([&](const std::string& line) {
      if (line.starts_with("::step "))
      {
        step = size_t(std::clamp(std::atoi(line.c_str() + 7), 1, int(std::size(STEPS))) - 1);
        view.heading = STEPS[step].heading;
        view.percent = std::max(view.percent, STEPS[step].from);
      }
      else if (line.starts_with("::progress "))
      {
        const int part = std::clamp(std::atoi(line.c_str() + 11), 0, 100);
        const Step& s = STEPS[step];
        view.percent = std::max(view.percent, s.from + (s.to - s.from) * part / 100);
      }
      else if (line.starts_with("::error "))
        error = line.substr(8);
      if (!line.starts_with("::progress"))
        log << line << std::endl;
    });
    if (ended)
    {
      building = false;
      ready = *ended == 0;
      if (!ready && error.empty())
        error = "The game could not be built.";
    }
    if (!building && !ready && !error.empty())
    {
      view = {std::exchange(error, {}), "Details: " + ToUtf8(fs::absolute(log_path, ec)), "", -1,
              is_copied() ? "Try again" : "Select disc"};
    }
    ImGui_ImplSDLRenderer3_NewFrame();
    ImGui_ImplSDL3_NewFrame();
    ImGui::NewFrame();
    float mouse_x = -1, mouse_y = -1;
    if (SDL_GetMouseFocus() == window)
      SDL_GetMouseState(&mouse_x, &mouse_y);
    Areas areas{};
    const ImVec2 screen = io.DisplaySize;
    ImGui::GetForegroundDrawList()->AddRectFilledMultiColor(
        {0, 0}, screen, IM_COL32(74, 96, 152, 255), IM_COL32(40, 56, 108, 255), IM_COL32(18, 26, 60, 255),
        IM_COL32(50, 68, 120, 255));
    if (browser.IsOpen())
      browser.Draw({mouse_x, mouse_y}, Hints(pad_used, style));
    else
      areas = Draw(view, {mouse_x, mouse_y});
    ImGui::Render();
    SDL_SetRenderDrawColor(renderer, 0, 0, 0, 255);
    SDL_RenderClear(renderer);
    ImGui_ImplSDLRenderer3_RenderDrawData(ImGui::GetDrawData(), renderer);
    SDL_RenderPresent(renderer);

    if (held != 0 && browser.IsOpen() && SDL_GetTicks() >= repeat_at)
    {
      browser.Move(held);
      repeat_at = SDL_GetTicks() + 70;
    }
    SDL_Event event;
    if (!SDL_WaitEventTimeout(&event, ++frames < 5 ? 15 : held != 0 ? 20 : 200))
      continue;
    do
    {
      ImGui_ImplSDL3_ProcessEvent(&event);
      if ((event.type == SDL_EVENT_MOUSE_MOTION && std::abs(event.motion.xrel) + std::abs(event.motion.yrel) > 1) ||
          event.type == SDL_EVENT_MOUSE_BUTTON_DOWN || event.type == SDL_EVENT_MOUSE_WHEEL)
        pad_used = 0;
      else if (event.type == SDL_EVENT_GAMEPAD_AXIS_MOTION && std::abs(event.gaxis.value) > 18000)
        pad_used = event.gaxis.which;
      else if (event.type == SDL_EVENT_GAMEPAD_REMOVED && event.gdevice.which == pad_used)
        pad_used = 0;
      if (event.type == SDL_EVENT_QUIT || event.type == SDL_EVENT_WINDOW_CLOSE_REQUESTED)
        quit = true;
      else if (event.type == SDL_EVENT_GAMEPAD_ADDED)
        SDL_OpenGamepad(event.gdevice.which);
      else if (event.type == SDL_EVENT_MOUSE_BUTTON_DOWN && event.button.button == SDL_BUTTON_LEFT)
      {
        if (browser.IsOpen())
        {
          fs::path image;
          browser.Click(event.button.x, event.button.y, &image);
          picked(image);
        }
        else if (Inside(areas.close, event.button.x, event.button.y))
          quit = true;
        else if (Inside(areas.button, event.button.x, event.button.y))
          press();
      }
      else if (event.type == SDL_EVENT_MOUSE_WHEEL && browser.IsOpen())
        browser.Scroll(event.wheel.y > 0 ? -3 : 3);
      else if (event.type == SDL_EVENT_KEY_DOWN)
      {
        pad_used = 0;
        switch (event.key.key)
        {
        case SDLK_UP: go(-1); break;
        case SDLK_DOWN: go(1); break;
        case SDLK_PAGEUP: go(-9); break;
        case SDLK_PAGEDOWN: go(9); break;
        case SDLK_RETURN: case SDLK_KP_ENTER: case SDLK_SPACE:
          if (!event.key.repeat)
            accept();
          break;
        case SDLK_ESCAPE: case SDLK_BACKSPACE:
          if (!event.key.repeat && (browser.IsOpen() || event.key.key == SDLK_ESCAPE))
            back();
          break;
        default: break;
        }
      }
      else if (event.type == SDL_EVENT_GAMEPAD_BUTTON_DOWN)
      {
        static SDL_GamepadButtonEvent last{};
        const bool twice = last.button == event.gbutton.button && last.which != event.gbutton.which &&
                           event.gbutton.timestamp - last.timestamp < SDL_MS_TO_NS(50);
        last = event.gbutton;
        if (twice)
          continue;
        pad_used = event.gbutton.which;
        switch (event.gbutton.button)
        {
        case SDL_GAMEPAD_BUTTON_DPAD_UP: hold(-1); break;
        case SDL_GAMEPAD_BUTTON_DPAD_DOWN: hold(1); break;
        case SDL_GAMEPAD_BUTTON_SOUTH: accept(); break;
        case SDL_GAMEPAD_BUTTON_EAST: back(); break;
        default: break;
        }
      }
      else if (event.type == SDL_EVENT_GAMEPAD_BUTTON_UP && (event.gbutton.button == SDL_GAMEPAD_BUTTON_DPAD_UP ||
                                                            event.gbutton.button == SDL_GAMEPAD_BUTTON_DPAD_DOWN))
        held = 0;
      else if (event.type == SDL_EVENT_GAMEPAD_REMOVED)
        held = 0;
      else if (event.type == SDL_EVENT_GAMEPAD_AXIS_MOTION && event.gaxis.axis == SDL_GAMEPAD_AXIS_LEFTY)
      {
        const int to = event.gaxis.value < -18000 ? -1 : event.gaxis.value > 18000 ? 1 : 0;
        if (to != stick)
        {
          stick = to;
          hold(to);
        }
      }
    } while (SDL_PollEvent(&event));
  }

  child.Stop();
  ImGui_ImplSDLRenderer3_Shutdown();
  ImGui_ImplSDL3_Shutdown();
  ImGui::DestroyContext();
  SDL_Quit();
#ifdef _WIN32
  return ready ? s2pets::Play(places) : 0;
#else
  return ready ? 0 : 2;
#endif
}
