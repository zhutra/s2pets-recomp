#pragma once

#include <SDL3/SDL.h>
#include <imgui.h>

#include <algorithm>
#include <cfloat>
#include <cstdlib>
#include <filesystem>
#include <string>
#include <vector>

#include "../src/menu/pets_look.h"

#ifdef _WIN32
#include <windows.h>
#endif

namespace s2pets
{
using namespace pets_look;

inline bool Inside(const ImVec4& area, float x, float y)
{
  return x >= area.x && x < area.z && y >= area.y && y < area.w;
}

inline std::string ToUtf8(const std::filesystem::path& path)
{
  try
  {
    const auto text = path.u8string();
    return {text.begin(), text.end()};
  }
  catch (const std::exception&)
  {
    return "?";
  }
}

inline ImVec4 DrawFrame(ImDrawList* list, ImFont* font, ImVec2 a, ImVec2 b, float u, ImVec2 mouse,
                        const std::string& title, float indent)
{
  Panel(list, a, b, u);
  const ImVec2 bar{a.x + 40 * u, a.y + 48 * u}, bar_end{b.x - 40 * u, a.y + 124 * u};
  TitleBar(list, bar, bar_end, u);
  Text(list, font, 43 * u, {a.x + indent * u, a.y + 65 * u}, INK, title);
  const ImVec2 c{bar_end.x - 42 * u, (bar.y + bar_end.y) / 2};
  const ImVec4 hit{c.x - 34 * u, c.y - 34 * u, c.x + 34 * u, c.y + 34 * u};
  pets_look::Close(list, c, u, Inside(hit, mouse.x, mouse.y));
  return hit;
}

class Browser
{
public:
  using path = std::filesystem::path;

  bool IsOpen() const { return m_open; }
  void Open()
  {
    m_open = true;
    const path was = m_current;
    if (m_folder.empty())
      ShowPlaces();
    else
      Show(m_folder, was);
  }
  void Close() { m_open = false; }

  void Move(int by)
  {
    if (m_entries.empty())
      return;
    m_selected = std::clamp(m_selected + by, 0, int(m_entries.size()) - 1);
    m_current = m_entries[m_selected].where;
    m_first = std::clamp(m_first, m_selected - ROWS + 1, m_selected);
  }
  void Scroll(int by) { m_first = std::clamp(m_first + by, 0, std::max(0, int(m_entries.size()) - ROWS)); }

  path Accept()
  {
    if (m_entries.empty())
      return {};
    const Entry entry = m_entries[m_selected];
    if (entry.up)
      Back();
    else if (entry.folder)
      Show(entry.where, {});
    else
    {
      m_open = false;
      return entry.where;
    }
    return {};
  }

  void Back()
  {
    if (m_folder.empty())
    {
      m_open = false;
      return;
    }
    const path left = m_folder;
    const bool top = std::ranges::any_of(m_places, [&](const Entry& p) { return p.where == left; });
    if (top || left.parent_path() == left)
      ShowPlaces(left);
    else
      Show(left.parent_path(), left);
  }

  bool Click(float x, float y, path* image)
  {
    if (Inside(m_close, x, y))
      m_open = false;
    else if (Inside(m_rows, x, y))
    {
      const int line = m_first + int((y - m_rows.y) / m_row_height);
      if (line >= int(m_entries.size()))
        return true;
      m_selected = line;
      m_current = m_entries[line].where;
      *image = Accept();
    }
    return true;
  }

  void Draw(ImVec2 mouse, const std::vector<Hint>& hints)
  {
    const ImVec2 screen = ImGui::GetIO().DisplaySize;
    ImDrawList* const list = ImGui::GetForegroundDrawList();
    ImFont* const font = ImGui::GetFont();
    const float u = std::min(screen.y / 1080.0f, screen.x / 1340.0f);
    const float width = 1320 * u, height = 1050 * u, row = 70 * u;
    const ImVec2 a{(screen.x - width) / 2, (screen.y - height) / 2}, b{a.x + width, a.y + height};
    m_close = DrawFrame(list, font, a, b, u, mouse, "Select your disc image", 98);

    const ImVec2 strip{a.x + 39 * u, a.y + 146 * u}, strip_end{b.x - 39 * u, a.y + 198 * u};
    Strip(list, strip, strip_end, u);
    std::string where = m_folder.empty() ? "Choose where to look." : ToUtf8(m_folder);
    for (bool cut = false; Width(font, 28 * u, where) > strip_end.x - strip.x - 48 * u; cut = true)
    {
      size_t next = cut ? 4 : 1;
      while (next < where.size() && (where[next] & 0xC0) == 0x80)
        ++next;
      where = "..." + where.substr(next);
    }
    Text(list, font, 28 * u, {strip.x + 24 * u, strip.y + 12 * u}, SOFT_INK, where);

    const ImVec2 well{a.x + 46 * u, a.y + 222 * u}, well_end{b.x - 46 * u, well.y + 32 * u + ROWS * row};
    Well(list, well, well_end, u);
    m_row_height = row;
    m_rows = {well.x + 22 * u, well.y + 18 * u, well_end.x - 22 * u, well.y + 18 * u + ROWS * row};
    if (m_entries.empty() || (m_entries.size() == 1 && m_entries[0].up))
    {
      Text(list, font, 31 * u, {m_rows.x + 28 * u, m_rows.y + (m_entries.empty() ? 0 : row) + 15 * u},
           SOFT_INK, m_unreadable ? "This folder can't be opened." : "There are no folders or disc images here.");
    }
    const bool scrolls = int(m_entries.size()) > ROWS;
    for (int i = m_first; i < std::min(int(m_entries.size()), m_first + ROWS); ++i)
    {
      const Entry& entry = m_entries[i];
      const ImVec2 at{m_rows.x, m_rows.y + (i - m_first) * row};
      const ImVec2 end{m_rows.z - (scrolls ? 34 * u : 0), at.y + row - 10 * u};
      const float middle = (at.y + end.y) / 2;
      Line(list, at, end, u, i == m_selected, Inside({at.x, at.y, end.x, end.y}, mouse.x, mouse.y));
      DrawIcon(list, entry, {at.x + 48 * u, middle}, u, SOFT_INK);
      std::string name = entry.name;
      while (Width(font, 31 * u, name) > end.x - at.x - 120 * u)
      {
        size_t last = name.ends_with("...") ? name.size() - 3 : name.size();
        do
          --last;
        while (last > 0 && (name[last] & 0xC0) == 0x80);
        name = name.substr(0, last) + "...";
      }
      Text(list, font, 31 * u, {at.x + 90 * u, middle - 15.5f * u}, INK, name);
    }
    if (scrolls)
    {
      const int all = int(m_entries.size());
      const float x = m_rows.z - 20 * u, full = ROWS * row - 10 * u, bar = std::max(48 * u, full * ROWS / all);
      const float y = m_rows.y + (full - bar) * m_first / (all - ROWS);
      list->AddRectFilled({x, m_rows.y}, {x + 20 * u, m_rows.y + full}, LINE_EDGE, 8 * u);
      list->AddRectFilled({x, y}, {x + 20 * u, y + bar}, SOFT_INK, 8 * u);
      list->AddRectFilled({x + 3 * u, y + 3 * u}, {x + 17 * u, y + bar - 3 * u}, BODY, 6 * u);
    }
    DrawHints(list, font, hints, (a.x + b.x) / 2, b.y - 54 * u, u);
  }

private:
  static constexpr int ROWS = 10;
  struct Entry
  {
    std::string name;
    path where;
    bool folder = true, up = false;
  };

  static void DrawIcon(ImDrawList* list, const Entry& entry, ImVec2 c, float u, ImU32 colour)
  {
    if (entry.up)
    {
      list->AddLine({c.x, c.y + 13 * u}, {c.x, c.y - 11 * u}, colour, 4 * u);
      list->AddLine({c.x - 11 * u, c.y - 1 * u}, {c.x + 1 * u, c.y - 13 * u}, colour, 4 * u);
      list->AddLine({c.x + 11 * u, c.y - 1 * u}, {c.x - 1 * u, c.y - 13 * u}, colour, 4 * u);
    }
    else if (entry.folder)
    {
      list->AddRectFilled({c.x - 18 * u, c.y - 15 * u}, {c.x - 1 * u, c.y}, colour, 4 * u);
      list->AddRectFilled({c.x - 18 * u, c.y - 10 * u}, {c.x + 18 * u, c.y + 15 * u}, colour, 4 * u);
    }
    else
    {
      list->AddCircle(c, 12 * u, colour, 0, 10 * u);
    }
  }

  static bool IsImage(const path& file)
  {
    std::string end = ToUtf8(file.extension());
    for (char& c : end)
      c = char(c >= 'A' && c <= 'Z' ? c + 32 : c);
    return end == ".iso" || end == ".gcm" || end == ".rvz" || end == ".gcz" || end == ".wia" ||
           end == ".ciso";
  }

  static bool IsHidden(const path& file)
  {
#ifdef _WIN32
    const DWORD is = GetFileAttributesW(file.c_str());
    if (is != INVALID_FILE_ATTRIBUTES && (is & FILE_ATTRIBUTE_HIDDEN))
      return true;
#endif
    return ToUtf8(file.filename()).starts_with(".");
  }

  static std::vector<Entry> List(const path& folder, bool* unreadable)
  {
    std::vector<Entry> result;
    std::error_code ec;
    std::filesystem::directory_iterator it(folder, ec);
    *unreadable = bool(ec);
    for (; !ec && it != std::filesystem::directory_iterator(); it.increment(ec))
    {
      std::error_code type;
      const bool is_folder = it->is_directory(type);
      if ((is_folder || (it->is_regular_file(type) && IsImage(it->path()))) && !IsHidden(it->path()))
        result.push_back({ToUtf8(it->path().filename()), it->path(), is_folder});
    }
    std::ranges::sort(result, [](const Entry& x, const Entry& y) {
      if (x.folder != y.folder)
        return x.folder;
      const int order = SDL_strcasecmp(x.name.c_str(), y.name.c_str());
      return order != 0 ? order < 0 : x.name < y.name;
    });
    return result;
  }

  void Select(const path& wanted)
  {
    m_selected = m_first = 0;
    int at = m_entries.size() > 1 && m_entries[0].up ? 1 : 0;
    for (size_t i = 0; i < m_entries.size(); ++i)
      if (!wanted.empty() && !m_entries[i].up && m_entries[i].where == wanted)
        at = int(i);
    Move(at);
  }

  void Show(const path& folder, const path& wanted)
  {
    m_folder = folder;
    m_entries = List(folder, &m_unreadable);
    m_entries.insert(m_entries.begin(), {"Back", folder, true, true});
    Select(wanted);
  }

  void ShowPlaces(const path& wanted = {})
  {
    m_folder.clear();
    m_unreadable = false;
    m_places = Places();
    m_entries = m_places;
    Select(wanted);
  }

  static std::vector<Entry> Places()
  {
    std::vector<Entry> result;
    const auto add = [&](const std::string& name, const path& where) {
      std::error_code ec;
      if (!where.empty() && std::filesystem::is_directory(where, ec) &&
          std::ranges::none_of(result, [&](const Entry& e) { return e.where == where; }))
        result.push_back({name, where});
    };
    const auto add_linux = [&](const path& root, const path& home) {
      bool unreadable;
      add("Home", home);
      add("Downloads", home / "Downloads");
      add("Desktop", home / "Desktop");
      for (const char* const media : {"run/media", "media", "mnt"})
      {
        for (const Entry& e : List(root / media, &unreadable))
        {
          if (!e.folder)
            continue;
          if (e.where.filename() != home.filename())
            add("Drive or card: " + e.name, e.where);
          else
            for (const Entry& drive : List(e.where, &unreadable))
              if (drive.folder)
                add("Drive or card: " + drive.name, drive.where);
        }
      }
    };
#ifdef _WIN32
    const bool wine = GetProcAddress(GetModuleHandleW(L"ntdll.dll"), "wine_get_version") != nullptr;
    if (wine)
    {
      const wchar_t* const value = _wgetenv(L"WINEHOMEDIR");
      std::wstring home = value ? value : L"";
      if (home.starts_with(L"\\??\\"))
        home.erase(0, 4);
      if (home.starts_with(L"unix\\"))
        home.replace(0, 4, L"Z:");
      add_linux("Z:/", path(home).make_preferred());
    }
    else
    {
      const auto known = [&](const char* name, SDL_Folder folder) {
        if (const char* const at = SDL_GetUserFolder(folder))
        {
          std::string text = at;
          while (text.size() > 3 && (text.back() == '\\' || text.back() == '/'))
            text.pop_back();
          add(name, path(std::u8string(text.begin(), text.end())));
        }
      };
      known("Home", SDL_FOLDER_HOME);
      known("Downloads", SDL_FOLDER_DOWNLOADS);
      known("Desktop", SDL_FOLDER_DESKTOP);
    }
    const DWORD drives = GetLogicalDrives();
    for (int i = 0; i < 26; ++i)
    {
      const wchar_t root[] = {wchar_t(L'A' + i), L':', L'\\', 0};
      if (!(drives >> i & 1) || (i < 2 && GetDriveTypeW(root) == DRIVE_REMOVABLE))
        continue;
      wchar_t label[MAX_PATH] = {};
      if (!wine)
        GetVolumeInformationW(root, label, MAX_PATH, nullptr, nullptr, nullptr, nullptr, 0);
      const std::string letter = std::string(1, char('A' + i)) + ":";
      add(wine && i == 25 ? "Whole computer (Z:)" :
                            "Drive " + letter + (label[0] ? " " + ToUtf8(path(label)) : ""), root);
    }
#else
    const char* const home = std::getenv("HOME");
    add_linux("/", home ? home : "");
    add("Whole computer", "/");
#endif
    return result;
  }

  bool m_open = false, m_unreadable = false;
  path m_folder, m_current;
  std::vector<Entry> m_places, m_entries;
  int m_selected = 0, m_first = 0;
  ImVec4 m_close{}, m_rows{};
  float m_row_height = 1;
};
}
