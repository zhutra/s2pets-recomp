// Copyright 2018 Dolphin Emulator Project
// SPDX-License-Identifier: GPL-2.0-or-later

#include <unistd.h>

// X.h defines None to be 0L, but other parts of Dolphin undef that so that
// None can be used in enums.  Work around that here by copying the definition
// before it is undefined.
#include <X11/X.h>
static constexpr auto X_None = None;

#include "DolphinNoGUI/Platform.h"

#include "Common/GameHooks.h"
#include "Common/MsgHandler.h"
#include "Core/Config/MainSettings.h"
#include "Core/Core.h"
#include "Core/State.h"
#include "Core/System.h"

#include <chrono>
#include <cstdlib>
#include <cstring>
#include <thread>

#include <X11/Xatom.h>
#include <X11/Xlib.h>
#include <X11/Xutil.h>
#include <X11/keysym.h>
#include "UICommon/UICommon.h"
#include "UICommon/X11Utils.h"
#include "VideoCommon/Present.h"

#ifndef HOST_NAME_MAX
#define HOST_NAME_MAX _POSIX_HOST_NAME_MAX
#endif

void (*g_window_pointer_moved)(float x, float y) = nullptr;

namespace
{
class PlatformX11 : public Platform
{
public:
  ~PlatformX11() override;

  bool Init() override;
  void SetTitle(const std::string& string) override;
  void MainLoop() override;

  WindowSystemInfo GetWindowSystemInfo() const override;

private:
  void CloseDisplay();
  void UpdateWindowPosition();
  void ProcessEvents();
  void ReportPointer();
  void MenuMouse(int x, int y, bool pressed);
  void UpdateMenuCursor();
  void SetFullscreen(bool fullscreen);
  void UpdateDisplayMode();

  int m_display_mode = -1;

  bool m_menu_cursor = false;
  bool m_pointer_moved = false;
  int m_pointer_x = 0;
  int m_pointer_y = 0;
  std::chrono::steady_clock::time_point m_pointer_reported{};
  Display* m_display = nullptr;
  Window m_window = {};
  Cursor m_blank_cursor = X_None;
#ifdef HAVE_XRANDR
  X11Utils::XRRConfiguration* m_xrr_config = nullptr;
#endif
  int m_window_x = Config::Get(Config::MAIN_RENDER_WINDOW_XPOS);
  int m_window_y = Config::Get(Config::MAIN_RENDER_WINDOW_YPOS);
  unsigned int m_window_width = Config::Get(Config::MAIN_RENDER_WINDOW_WIDTH);
  unsigned int m_window_height = Config::Get(Config::MAIN_RENDER_WINDOW_HEIGHT);
};

PlatformX11::~PlatformX11()
{
#ifdef HAVE_XRANDR
  delete m_xrr_config;
#endif

  if (m_display)
  {
    if (Config::Get(Config::MAIN_SHOW_CURSOR) == Config::ShowCursor::Never)
      XFreeCursor(m_display, m_blank_cursor);

    XCloseDisplay(m_display);
  }
}

bool PlatformX11::Init()
{
  XInitThreads();
  m_display = XOpenDisplay(nullptr);
  if (!m_display)
  {
    PanicAlertFmt("No X11 display found");
    return false;
  }

  m_window = XCreateSimpleWindow(m_display, DefaultRootWindow(m_display), m_window_x, m_window_y,
                                 m_window_width, m_window_height, 0, 0, BlackPixel(m_display, 0));
  XSelectInput(m_display, m_window, StructureNotifyMask | KeyPressMask | FocusChangeMask |
                                         PointerMotionMask | ButtonPressMask);
  Atom wmProtocols[1];
  wmProtocols[0] = XInternAtom(m_display, "WM_DELETE_WINDOW", True);
  XSetWMProtocols(m_display, m_window, wmProtocols, 1);
  pid_t pid = getpid();
  XChangeProperty(m_display, m_window, XInternAtom(m_display, "_NET_WM_PID", False), XA_CARDINAL,
                  32, PropModeReplace, reinterpret_cast<unsigned char*>(&pid), 1);
  char host_name[HOST_NAME_MAX] = "";
  if (!gethostname(host_name, sizeof(host_name)))
  {
    XTextProperty wmClientMachine = {reinterpret_cast<unsigned char*>(host_name), XA_STRING, 8,
                                     strlen(host_name)};
    XSetWMClientMachine(m_display, m_window, &wmClientMachine);
  }
  XMapRaised(m_display, m_window);
  XFlush(m_display);
  XSync(m_display, True);
  ProcessEvents();

  if (Config::Get(Config::MAIN_DISABLE_SCREENSAVER))
    UICommon::InhibitScreenSaver(true);

#ifdef HAVE_XRANDR
  m_xrr_config = new X11Utils::XRRConfiguration(m_display, m_window);
#endif

  if (Config::Get(Config::MAIN_SHOW_CURSOR) == Config::ShowCursor::Never)
  {
    // make a blank cursor
    Pixmap Blank;
    XColor DummyColor;
    char ZeroData[1] = {0};
    Blank = XCreateBitmapFromData(m_display, m_window, ZeroData, 1, 1);
    m_blank_cursor = XCreatePixmapCursor(m_display, Blank, Blank, &DummyColor, &DummyColor, 0, 0);
    XFreePixmap(m_display, Blank);
    XDefineCursor(m_display, m_window, m_blank_cursor);
  }

  // Enter fullscreen if enabled.
  UpdateDisplayMode();
  if (m_display_mode < 0 && Config::Get(Config::MAIN_FULLSCREEN))
    SetFullscreen(true);
  ProcessEvents();

  UpdateWindowPosition();
  return true;
}

void PlatformX11::SetTitle(const std::string& string)
{
  XStoreName(m_display, m_window, string.c_str());
}

void PlatformX11::MainLoop()
{
  while (IsRunning())
  {
    UpdateRunningFlag();
    Core::HostDispatchJobs(Core::System::GetInstance());
    ProcessEvents();
    ReportPointer();
    UpdateDisplayMode();
    UpdateWindowPosition();

    // TODO: Is this sleep appropriate?
    std::this_thread::sleep_for(std::chrono::milliseconds(1));
  }
}

WindowSystemInfo PlatformX11::GetWindowSystemInfo() const
{
  WindowSystemInfo wsi;
  wsi.type = WindowSystemType::X11;
  wsi.display_connection = static_cast<void*>(m_display);
  wsi.render_window = reinterpret_cast<void*>(m_window);
  wsi.render_surface = reinterpret_cast<void*>(m_window);
  return wsi;
}

void PlatformX11::UpdateWindowPosition()
{
  if (m_window_fullscreen)
    return;

  Window winDummy;
  unsigned int borderDummy, depthDummy;
  XGetGeometry(m_display, m_window, &winDummy, &m_window_x, &m_window_y, &m_window_width,
               &m_window_height, &borderDummy, &depthDummy);
}

static bool AltHeld(Display* display, unsigned int state)
{
  if (state & Mod1Mask)
    return true;
  char keys[32];
  XQueryKeymap(display, keys);
  for (const KeySym symbol : {XK_Alt_L, XK_Alt_R})
  {
    const KeyCode code = XKeysymToKeycode(display, symbol);
    if (code != 0 && (keys[code / 8] >> (code % 8) & 1))
      return true;
  }
  return false;
}

static bool MenuKeyPressed(KeySym key)
{
  using GameHooks::MenuKey;
  switch (key)
  {
  case XK_Up:
  case XK_w:
    return GameHooks::menu_key(MenuKey::Up);
  case XK_Down:
  case XK_s:
    return GameHooks::menu_key(MenuKey::Down);
  case XK_Left:
  case XK_a:
    return GameHooks::menu_key(MenuKey::Left);
  case XK_Right:
  case XK_d:
    return GameHooks::menu_key(MenuKey::Right);
  case XK_Return:
  case XK_KP_Enter:
  case XK_space:
    return GameHooks::menu_key(MenuKey::Accept);
  case XK_Escape:
    return GameHooks::menu_key(MenuKey::Back);
  default:
    return GameHooks::menu_key(MenuKey::Other);
  }
}

void PlatformX11::MenuMouse(int x, int y, bool pressed)
{
  if (!GameHooks::menu_open || !GameHooks::menu_mouse)
    return;
  Window root;
  int left, top;
  unsigned int width = 0, height = 0, border, depth;
  XGetGeometry(m_display, m_window, &root, &left, &top, &width, &height, &border, &depth);
  if (width != 0 && height != 0)
    GameHooks::menu_mouse(static_cast<float>(x) / width, static_cast<float>(y) / height, pressed);
}

void PlatformX11::SetFullscreen(bool fullscreen)
{
  XEvent event{};
  event.xclient.type = ClientMessage;
  event.xclient.message_type = XInternAtom(m_display, "_NET_WM_STATE", False);
  event.xclient.window = m_window;
  event.xclient.format = 32;
  event.xclient.data.l[0] = fullscreen ? 1 : 0;
  event.xclient.data.l[1] = XInternAtom(m_display, "_NET_WM_STATE_FULLSCREEN", False);
  event.xclient.data.l[3] = 1;
  XSendEvent(m_display, DefaultRootWindow(m_display), False,
             SubstructureRedirectMask | SubstructureNotifyMask, &event);
  XFlush(m_display);
#ifdef HAVE_XRANDR
  if (m_window_fullscreen != fullscreen)
    m_xrr_config->ToggleDisplayMode(fullscreen);
#endif
  m_window_fullscreen = fullscreen;
}

void PlatformX11::UpdateDisplayMode()
{
  const int wanted = GameHooks::display_mode;
  if (wanted == m_display_mode)
    return;
  m_display_mode = wanted;
  static const bool gaming_mode = std::getenv("GAMESCOPE_WAYLAND_DISPLAY") != nullptr;
  SetFullscreen(wanted > 0 || gaming_mode);
}

void PlatformX11::UpdateMenuCursor()
{
  const bool open = GameHooks::menu_open;
  if (open == m_menu_cursor)
    return;
  m_menu_cursor = open;
  if (Config::Get(Config::MAIN_SHOW_CURSOR) != Config::ShowCursor::Never)
    return;
  if (open)
    XUndefineCursor(m_display, m_window);
  else
    XDefineCursor(m_display, m_window, m_blank_cursor);
}

void PlatformX11::ReportPointer()
{
  const auto now = std::chrono::steady_clock::now();
  UpdateMenuCursor();
  if (!m_pointer_moved || !g_window_pointer_moved ||
      now - m_pointer_reported < std::chrono::milliseconds(16))
    return;
  m_pointer_moved = false;
  m_pointer_reported = now;
  Window root;
  int x, y;
  unsigned int width = 0, height = 0, border, depth;
  XGetGeometry(m_display, m_window, &root, &x, &y, &width, &height, &border, &depth);
  if (GameHooks::menu_open)
    MenuMouse(m_pointer_x, m_pointer_y, false);
  else if (width != 0 && height != 0)
    g_window_pointer_moved(static_cast<float>(m_pointer_x) / width,
                        static_cast<float>(m_pointer_y) / height);
}

void PlatformX11::ProcessEvents()
{
  XEvent event;
  KeySym key;
  for (int num_events = XPending(m_display); num_events > 0; num_events--)
  {
    XNextEvent(m_display, &event);
    switch (event.type)
    {
    case KeyPress:
      key = XLookupKeysym((XKeyEvent*)&event, 0);
      if (key == XK_Return && GameHooks::menu_key && AltHeld(m_display, event.xkey.state))
      {
        GameHooks::menu_key(GameHooks::MenuKey::SwitchFullscreen);
      }
      else if (key == XK_F1 && !(event.xkey.state & (ShiftMask | ControlMask)) && GameHooks::menu_key)
      {
        GameHooks::menu_key(GameHooks::MenuKey::Toggle);
      }
      else if (GameHooks::menu_open && GameHooks::menu_key && MenuKeyPressed(key))
      {
      }
      else if (key == XK_Escape && (event.xkey.state & ControlMask))
      {
        RequestShutdown();
      }
      else if (key == XK_F10)
      {
        if (Core::GetState(Core::System::GetInstance()) == Core::State::Running)
        {
          if (Config::Get(Config::MAIN_SHOW_CURSOR) == Config::ShowCursor::Never)
            XUndefineCursor(m_display, m_window);
          Core::SetState(Core::System::GetInstance(), Core::State::Paused);
        }
        else
        {
          if (Config::Get(Config::MAIN_SHOW_CURSOR) == Config::ShowCursor::Never)
            XDefineCursor(m_display, m_window, m_blank_cursor);
          Core::SetState(Core::System::GetInstance(), Core::State::Running);
        }
      }
      else if (key == XK_Return && AltHeld(m_display, event.xkey.state))
      {
        SetFullscreen(!m_window_fullscreen);
        UpdateWindowPosition();
      }
      else if (key >= XK_F1 && key <= XK_F8)
      {
        int slot_number = key - XK_F1 + 1;
        if (event.xkey.state & ShiftMask)
          State::Save(Core::System::GetInstance(), slot_number);
        else
          State::Load(Core::System::GetInstance(), slot_number);
      }
      else if (key == XK_F9)
        Core::SaveScreenShot();
      else if (key == XK_F11)
        State::LoadLastSaved(Core::System::GetInstance());
      else if (key == XK_F12)
      {
        if (event.xkey.state & ShiftMask)
          State::UndoLoadState(Core::System::GetInstance());
        else
          State::UndoSaveState(Core::System::GetInstance());
      }
      break;
    case ButtonPress:
      if (event.xbutton.button == Button1)
        MenuMouse(event.xbutton.x, event.xbutton.y, true);
      break;
    case MotionNotify:
      m_pointer_moved = true;
      m_pointer_x = event.xmotion.x;
      m_pointer_y = event.xmotion.y;
      break;
    case FocusIn:
    {
      m_window_focus = true;
      if (Config::Get(Config::MAIN_SHOW_CURSOR) == Config::ShowCursor::Never &&
          Core::GetState(Core::System::GetInstance()) != Core::State::Paused)
      {
        XDefineCursor(m_display, m_window, m_blank_cursor);
      }
    }
    break;
    case FocusOut:
    {
      m_window_focus = false;
      if (Config::Get(Config::MAIN_SHOW_CURSOR) == Config::ShowCursor::Never)
        XUndefineCursor(m_display, m_window);
    }
    break;
    case ClientMessage:
    {
      if ((unsigned long)event.xclient.data.l[0] ==
          XInternAtom(m_display, "WM_DELETE_WINDOW", False))
        Stop();
    }
    break;
    case ConfigureNotify:
    {
      if (g_presenter)
        g_presenter->ResizeSurface();
    }
    break;
    }
  }
}
}  // namespace

std::unique_ptr<Platform> Platform::CreateX11Platform()
{
  return std::make_unique<PlatformX11>();
}
