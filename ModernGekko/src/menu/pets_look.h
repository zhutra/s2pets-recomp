#pragma once

#include <imgui.h>
#include <imgui_internal.h>

#include <algorithm>
#include <cfloat>
#include <cmath>
#include <string>
#include <vector>

namespace pets_look
{
constexpr ImU32 INK = IM_COL32(12, 12, 100, 255), SOFT_INK = IM_COL32(58, 65, 151, 255),
                RIM = IM_COL32(102, 128, 172, 255), RIM_EDGE = IM_COL32(58, 78, 158, 255),
                GROOVE = IM_COL32(25, 38, 76, 255), BODY = IM_COL32(134, 151, 221, 255),
                BODY_LIGHT = IM_COL32(172, 184, 229, 255), LABEL = IM_COL32(176, 187, 233, 255),
                LABEL_EDGE = IM_COL32(68, 85, 119, 255), CREAM = IM_COL32(243, 240, 231, 255),
                CREAM_SHADE = IM_COL32(143, 136, 116, 255), LINE = IM_COL32(231, 225, 208, 255),
                LINE_EDGE = IM_COL32(190, 187, 173, 255), PICKED = IM_COL32(196, 245, 175, 255),
                PICKED_EDGE = IM_COL32(76, 90, 154, 255), WHITE = IM_COL32(255, 255, 255, 255),
                BAR = IM_COL32(106, 122, 200, 255), GREEN = IM_COL32(58, 190, 28, 255),
                GREEN_LIGHT = IM_COL32(170, 255, 148, 255);

inline float Width(ImFont* font, float size, const std::string& text)
{
  return font->CalcTextSizeA(size, FLT_MAX, 0, text.c_str()).x;
}

inline void Text(ImDrawList* list, ImFont* font, float size, ImVec2 at, ImU32 colour,
                 const std::string& text, float align = 0, float wrap = 0)
{
  const float x = std::round(at.x - (align != 0 ? Width(font, size, text) * align : 0));
  const float y = std::round(at.y);
  list->AddText(font, size, {x, y}, colour, text.c_str(), nullptr, wrap);
  list->AddText(font, size, {x + size * 0.022f, y}, colour, text.c_str(), nullptr, wrap);
}

inline void Shaded(ImDrawList* list, ImVec2 a, ImVec2 b, float round, ImU32 top, ImU32 bottom)
{
  const int start = list->VtxBuffer.Size;
  list->AddRectFilled(a, b, WHITE, round);
  ImGui::ShadeVertsLinearColorGradientKeepAlpha(list, start, list->VtxBuffer.Size, a, {a.x, b.y},
                                                top, bottom);
}

inline ImVec2 In(ImVec2 p, float by)
{
  return {p.x + by, p.y + by};
}

inline void Panel(ImDrawList* list, ImVec2 a, ImVec2 b, float u)
{
  list->AddRectFilled(a, b, RIM, 42 * u);
  list->AddRect(a, b, RIM_EDGE, 42 * u, 0, 4 * u);
  a = In(a, 16 * u), b = In(b, -16 * u);
  list->AddRectFilled(a, b, GROOVE, 30 * u);
  a = In(a, 4 * u), b = In(b, -4 * u);
  constexpr int STEPS = 9;
  for (int i = 0; i < STEPS; ++i)
  {
    const float t = float(i) / (STEPS - 1);
    const auto mix = [&](int from, int to) { return int(from + (to - from) * t); };
    Shaded(list, In(a, i * 2 * u), In(b, -i * 2 * u), (28 - i) * u,
           IM_COL32(mix(120, 172), mix(134, 184), mix(200, 229), 255),
           IM_COL32(mix(57, 129), mix(67, 146), mix(119, 216), 255));
  }
  list->AddRectFilled({a.x + 18 * u, a.y + 28 * u}, {b.x - 18 * u, b.y - 18 * u}, BODY, 16 * u);
}

inline void TitleBar(ImDrawList* list, ImVec2 a, ImVec2 b, float u)
{
  list->AddRectFilled({a.x, a.y + 3 * u}, {b.x, b.y + 5 * u}, IM_COL32(57, 58, 90, 200), 22 * u);
  Shaded(list, a, b, 22 * u, IM_COL32(222, 223, 232, 255), IM_COL32(120, 120, 122, 255));
  a = In(a, 5 * u), b = In(b, -5 * u);
  Shaded(list, a, b, 17 * u, IM_COL32(105, 105, 105, 255), IM_COL32(150, 148, 142, 255));
  a = {a.x + 2 * u, a.y + 3 * u};
  constexpr int STEPS = 22;
  for (int i = 0; i < STEPS; ++i)
  {
    const float left = 1 - float(i) / (STEPS - 1), t = 1 - left * left;
    const auto mix = [&](int from, int to) { return int(from + (to - from) * t); };
    Shaded(list, In(a, i * u), In(b, -i * u), (16 - i * 0.5f) * u,
           IM_COL32(mix(150, 243), mix(145, 240), mix(126, 231), 255),
           IM_COL32(mix(186, 243), mix(181, 240), mix(165, 231), 255));
  }
}

inline void Well(ImDrawList* list, ImVec2 a, ImVec2 b, float u)
{
  list->AddRectFilled(In(a, -7 * u), In(b, 7 * u), IM_COL32(150, 166, 224, 255), 22 * u);
  constexpr int STEPS = 7;
  for (int i = 0; i < STEPS; ++i)
  {
    const float t = std::sqrt(float(i) / (STEPS - 1));
    const auto mix = [&](int from, int to) { return int(from + (to - from) * t); };
    list->AddRectFilled(In(a, i * 2 * u), In(b, -i * 2 * u),
                        IM_COL32(mix(143, 243), mix(136, 240), mix(116, 231), 255), (18 - i) * u);
  }
}

inline void Line(ImDrawList* list, ImVec2 a, ImVec2 b, float u, bool picked, bool hover = false)
{
  const float round = std::min(28 * u, (b.y - a.y) / 2);
  list->AddRectFilled(a, b, picked ? PICKED : hover ? IM_COL32(221, 232, 205, 255) : LINE, round);
  list->AddRect(a, b, picked ? PICKED_EDGE : LINE_EDGE, round, 0, 2.5f * u);
}

inline void Strip(ImDrawList* list, ImVec2 a, ImVec2 b, float u)
{
  list->AddRectFilled(a, b, LABEL, 15 * u);
  list->AddRect(a, b, LABEL_EDGE, 15 * u, 0, 3 * u);
}

inline void Push(ImDrawList* list, ImFont* font, ImVec2 a, ImVec2 b, float u, const std::string& text)
{
  list->AddRectFilled(In(a, -4 * u), In(b, 4 * u), GREEN_LIGHT, 12 * u);
  list->AddRectFilled(a, b, GROOVE, 9 * u);
  Shaded(list, In(a, 4 * u), In(b, -4 * u), 6 * u, IM_COL32(190, 255, 160, 255),
         IM_COL32(104, 226, 84, 255));
  const float size = 36 * u;
  Text(list, font, size, {(a.x + b.x) / 2, (a.y + b.y - size) / 2}, INK, text, 0.5f);
}

inline void Arrow(ImDrawList* list, ImVec2 c, float size, float u, int to)
{
  const ImVec2 tip{c.x + to * size, c.y}, up{c.x - to * size * 0.7f, c.y - size * 1.1f},
      down{up.x, c.y + size * 1.1f};
  if (to < 0)
    list->AddTriangleFilled(tip, up, down, LABEL);
  else
    list->AddTriangleFilled(tip, down, up, LABEL);
  list->AddTriangle(tip, up, down, SOFT_INK, 3.5f * u);
}

inline void Close(ImDrawList* list, ImVec2 c, float u, bool hover)
{
  list->AddCircleFilled(c, 24 * u, hover ? GREEN : SOFT_INK);
  list->AddCircleFilled(c, 20 * u, hover ? PICKED : LABEL);
  const float r = 8 * u;
  list->AddLine({c.x - r, c.y - r}, {c.x + r, c.y + r}, INK, 5 * u);
  list->AddLine({c.x - r, c.y + r}, {c.x + r, c.y - r}, INK, 5 * u);
}

struct Key
{
  enum Kind
  {
    Cap,
    Round,
    Shoulder,
    Stick,
    Cross,
    Sign,
  };
  Kind kind = Cap;
  std::string name;
};

struct Hint
{
  std::vector<Key> keys;
  std::string does;
};

inline float DrawKey(ImDrawList* list, ImFont* font, const Key& key, float x, float y, float u)
{
  const float r = 21 * u;
  const ImVec2 c{x + r, y};
  switch (key.kind)
  {
  case Key::Round:
  {
    if (!list)
      return 2 * r;
    const char n = key.name.empty() ? ' ' : key.name[0];
    const ImU32 colour = n == 'A' ? IM_COL32(104, 178, 30, 255) :
                         n == 'B' ? IM_COL32(204, 34, 30, 255) :
                         n == 'X' ? IM_COL32(44, 116, 206, 255) :
                                    IM_COL32(236, 176, 16, 255);
    list->AddCircleFilled(c, r, IM_COL32(24, 28, 44, 255));
    list->AddCircleFilled(c, r - 2.5f * u, colour);
    Text(list, font, 31 * u, {c.x, c.y - 15.5f * u}, IM_COL32(16, 18, 30, 255), key.name, 0.5f);
    return 2 * r;
  }
  case Key::Stick:
    if (!list)
      return 2 * r;
    list->AddCircleFilled(c, r, IM_COL32(40, 44, 54, 255));
    list->AddCircleFilled(c, r - 2.5f * u, IM_COL32(88, 94, 108, 255));
    Text(list, font, 25 * u, {c.x, c.y - 12.5f * u}, WHITE, key.name, 0.5f);
    return 2 * r;
  case Key::Cross:
  {
    if (!list)
      return 2 * r;
    list->AddCircleFilled(c, r, IM_COL32(28, 32, 40, 255));
    list->AddCircleFilled(c, r - 2.5f * u, IM_COL32(104, 114, 122, 255));
    const float w = 6 * u, l = 16 * u;
    const ImU32 dark = IM_COL32(18, 20, 30, 255);
    list->AddRectFilled({c.x - w, c.y - l}, {c.x + w, c.y + l}, dark, 2 * u);
    list->AddRectFilled({c.x - l, c.y - w}, {c.x + l, c.y + w}, dark, 2 * u);
    const float dx = key.name == "Left" ? -1 : key.name == "Right" ? 1 : 0;
    const float dy = key.name == "Up" ? -1 : key.name == "Down" ? 1 : 0;
    if (dx != 0 || dy != 0)
    {
      const ImVec2 m{c.x + dx * 11 * u, c.y + dy * 11 * u};
      list->AddRectFilled({m.x - 5 * u, m.y - 5 * u}, {m.x + 5 * u, m.y + 5 * u}, GREEN_LIGHT, 2 * u);
    }
    return 2 * r;
  }
  case Key::Sign:
  {
    const float size = 28 * u, w = Width(font, size, key.name) + 8 * u;
    if (list)
      Text(list, font, size, {x + w / 2, y - size / 2}, INK, key.name, 0.5f);
    return w;
  }
  case Key::Shoulder:
  {
    const float size = 25 * u, w = std::max(2 * r, Width(font, size, key.name) + 20 * u);
    if (!list)
      return w;
    list->AddRectFilled({x, y - 19 * u}, {x + w, y + 19 * u}, IM_COL32(62, 65, 75, 255), 10 * u);
    list->AddRect({x, y - 19 * u}, {x + w, y + 19 * u}, IM_COL32(14, 16, 24, 255), 10 * u, 0, 2.5f * u);
    Text(list, font, size, {x + w / 2, y - size / 2}, WHITE, key.name, 0.5f);
    return w;
  }
  default:
  {
    const float size = 25 * u, w = std::max(38 * u, Width(font, size, key.name) + 20 * u);
    if (!list)
      return w;
    list->AddRectFilled({x, y - 19 * u}, {x + w, y + 19 * u}, SOFT_INK, 8 * u);
    list->AddRectFilled({x + 2.5f * u, y - 16.5f * u}, {x + w - 2.5f * u, y + 16.5f * u}, WHITE, 6 * u);
    Text(list, font, size, {x + w / 2, y - size / 2 - 1 * u}, INK, key.name, 0.5f);
    return w;
  }
  }
}

inline float DrawKeys(ImDrawList* list, ImFont* font, const std::vector<Key>& keys, float x, float y,
                      float u)
{
  const float start = x;
  for (const Key& key : keys)
    x += DrawKey(list, font, key, x, y, u) + 7 * u;
  return keys.empty() ? 0 : x - start - 7 * u;
}

inline void DrawHints(ImDrawList* list, ImFont* font, const std::vector<Hint>& hints, float middle,
                      float y, float u)
{
  const float size = 28 * u, gap = 44 * u;
  float all = -gap;
  for (const Hint& hint : hints)
    all += DrawKeys(nullptr, font, hint.keys, 0, y, u) + 11 * u + Width(font, size, hint.does) + gap;
  float x = middle - all / 2;
  for (const Hint& hint : hints)
  {
    x += DrawKeys(list, font, hint.keys, x, y, u) + 11 * u;
    Text(list, font, size, {x, y - size / 2}, INK, hint.does);
    x += Width(font, size, hint.does) + gap;
  }
}
}
