#include "button_images.h"

#include <algorithm>
#include <array>
#include <chrono>
#include <cmath>
#include <cstdio>
#include <cstring>
#include <filesystem>
#include <fstream>
#include <iterator>
#include <map>
#include <utility>
#include <vector>

#include "Common/CommonTypes.h"
#include "Common/Image.h"
#include "Common/Swap.h"
#include "Core/HW/Memmap.h"
#include "Core/System.h"

namespace button_images
{
namespace
{
using Clock = std::chrono::steady_clock;
constexpr size_t PALETTE = 1024;
constexpr u32 GAP = 0x20;

struct Picture
{
  std::vector<u8> pixels;
  std::vector<u8> palette;
};
struct Slot
{
  Picture gamecube, xbox;
  u32 address = 0;
};
std::vector<Slot> s_slots;

size_t TileOffset(int size, int x, int y)
{
  return size_t(y / 4 * 4 * size + x / 8 * 32 + y % 4 * 8 + x % 8);
}

Picture Double(const Picture& from)
{
  Picture to{std::vector<u8>(64 * 64), from.palette};
  for (int y = 0; y < 64; ++y)
    for (int x = 0; x < 64; ++x)
      to.pixels[TileOffset(64, x, y)] = from.pixels[TileOffset(32, x / 2, y / 2)];
  return to;
}

using Colour = std::array<u8, 4>;

Picture Convert(const std::vector<Colour>& image, int size)
{
  std::map<Colour, int> counts;
  for (const Colour& c : image)
    ++counts[c];
  using Entry = std::pair<Colour, int>;
  std::vector<std::vector<Entry>> boxes{{counts.begin(), counts.end()}};
  while (boxes.size() < 256)
  {
    int best = -1, channel = 0, widest = 0;
    for (size_t b = 0; b < boxes.size(); ++b)
    {
      for (int c = 0; c < 4; ++c)
      {
        const auto [low, high] = std::ranges::minmax_element(
            boxes[b], {}, [c](const Entry& e) { return e.first[c]; });
        const int range = high->first[c] - low->first[c];
        if (range > widest)
        {
          widest = range;
          best = int(b);
          channel = c;
        }
      }
    }
    if (best < 0)
      break;
    auto& box = boxes[best];
    std::ranges::sort(box, {}, [channel](const Entry& e) { return e.first[channel]; });
    int total = 0, seen = 0;
    for (const Entry& e : box)
      total += e.second;
    size_t cut = 0;
    while (cut + 1 < box.size() - 1 && seen + box[cut].second < total / 2)
      seen += box[cut++].second;
    std::vector<Entry> upper(box.begin() + cut + 1, box.end());
    box.resize(cut + 1);
    boxes.push_back(std::move(upper));
  }

  Picture p{std::vector<u8>(size_t(size) * size), std::vector<u8>(PALETTE, 0)};
  std::map<Colour, u8> index;
  for (size_t b = 0; b < boxes.size(); ++b)
  {
    std::array<u64, 4> sum{};
    u64 total = 0;
    for (const auto& [colour, count] : boxes[b])
    {
      index[colour] = u8(b);
      total += count;
      for (int c = 0; c < 4; ++c)
        sum[c] += u64(colour[c]) * count;
    }
    const auto mean = [&](int c) { return u8((sum[c] + total / 2) / total); };
    p.palette[b * 2] = mean(1);
    p.palette[b * 2 + 1] = mean(0);
    p.palette[512 + b * 2] = mean(3);
    p.palette[512 + b * 2 + 1] = mean(2);
  }
  for (int y = 0; y < size; ++y)
    for (int x = 0; x < size; ++x)
      p.pixels[TileOffset(size, x, size - 1 - y)] = index[image[size_t(y) * size + x]];
  return p;
}

Picture LoadDrawing(const std::filesystem::path& file, int size)
{
  std::ifstream in(file, std::ios::binary);
  if (!in)
    return {};
  const std::vector<char> data{std::istreambuf_iterator<char>(in), {}};
  Common::UniqueBuffer<u8> rgba;
  u32 width = 0, height = 0;
  if (!Common::LoadPNG({reinterpret_cast<const u8*>(data.data()), data.size()}, &rgba, &width,
                       &height) ||
      width == 0 || width != height || width > 4096)
  {
    std::fprintf(stderr, "[button images] not a square PNG picture, ignored: %s\n",
                 file.string().c_str());
    return {};
  }
  std::vector<Colour> image(size_t(size) * size);
  const double step = double(width) / size;
  for (int y = 0; y < size; ++y)
  {
    for (int x = 0; x < size; ++x)
    {
      std::array<double, 3> sum{};
      double alpha = 0, area = 0;
      for (int sy = int(y * step); sy < std::ceil((y + 1) * step - 1e-9); ++sy)
      {
        const double h = std::min<double>(sy + 1, (y + 1) * step) - std::max<double>(sy, y * step);
        for (int sx = int(x * step); sx < std::ceil((x + 1) * step - 1e-9); ++sx)
        {
          const double w =
              h * (std::min<double>(sx + 1, (x + 1) * step) - std::max<double>(sx, x * step));
          const u8* const at = &rgba[(size_t(sy) * width + sx) * 4];
          for (int c = 0; c < 3; ++c)
            sum[c] += w * at[3] * at[c];
          alpha += w * at[3];
          area += w;
        }
      }
      Colour& out = image[size_t(y) * size + x];
      for (int c = 0; c < 3; ++c)
        out[c] = alpha > 0 ? u8(std::lround(sum[c] / alpha)) : 0;
      out[3] = u8(std::lround(alpha / area));
    }
  }
  return Convert(image, size);
}

class Archive
{
public:
  explicit Archive(const std::string& path) : m_file(path, std::ios::binary)
  {
    if (!m_file.seekg(0, std::ios::end))
      return;
    m_size = u64(m_file.tellg());
    const u64 tail = std::min<u64>(m_size, 2 * 1024 * 1024);
    m_names = Read(m_size - tail, tail);
  }

  Picture Get(const std::string& name, int size)
  {
    const size_t pixels = size_t(size) * size;
    const std::string key(name.c_str(), name.size() + 1);
    for (size_t at = m_names.find(key, 8); at != std::string::npos; at = m_names.find(key, at + 1))
    {
      const u64 offset = Common::swap32(reinterpret_cast<const u8*>(&m_names[at - 8]));
      const u64 length = Common::swap32(reinterpret_cast<const u8*>(&m_names[at - 4]));
      if (length < pixels + PALETTE || length > pixels + PALETTE + 256 || offset + length > m_size)
        continue;
      const std::string data = Read(offset, length);
      if (data.size() != length || data.compare(4, 4, "TXFL") != 0 ||
          data.compare(16, key.size(), key) != 0)
      {
        continue;
      }
      const auto palette = data.end() - PALETTE;
      return {{palette - pixels, palette}, {palette, data.end()}};
    }
    return {};
  }

private:
  std::string Read(u64 offset, u64 length)
  {
    std::string data(length, '\0');
    m_file.clear();
    if (!m_file.seekg(std::streamoff(offset)) || !m_file.read(data.data(), std::streamsize(length)))
      data.clear();
    return data;
  }
  std::ifstream m_file;
  u64 m_size = 0;
  std::string m_names;
};

bool Matches(const Picture& p, const u8* at)
{
  return std::memcmp(at, p.pixels.data(), p.pixels.size()) == 0 &&
         std::memcmp(at + p.pixels.size() + GAP, p.palette.data(), PALETTE) == 0;
}

size_t Extent(const Slot& slot)
{
  return slot.gamecube.pixels.size() + GAP + PALETTE;
}
}

void Load(const std::string& path, const std::string& art_directory)
{
  s_slots.clear();
  Archive archive(path);
  const auto add = [&](const char* gamecube, int size, Picture xbox) {
    Slot slot{archive.Get(gamecube, size), std::move(xbox)};
    if (!slot.gamecube.pixels.empty() && slot.xbox.pixels.size() == slot.gamecube.pixels.size())
      s_slots.push_back(std::move(slot));
  };
  int drawn = 0;
  const auto art = [&](const char* name, Picture otherwise) {
    Picture own = LoadDrawing(std::filesystem::path(art_directory) / (std::string(name) + ".png"), 32);
    if (art_directory.empty() || own.pixels.empty())
      return otherwise;
    ++drawn;
    return own;
  };
  add("button_ngc_a", 32, archive.Get("button_xbx_a", 32));
  add("button_ngc_b", 32, archive.Get("button_xbx_b", 32));
  add("button_ngc_x", 32, archive.Get("button_xbx_x", 32));
  add("button_ngc_y", 32, archive.Get("button_xbx_y", 32));
  add("button_ngc_z", 32, art("button_xbx_RB", {}));
  add("button_ngc_l", 32, art("button_xbx_LT", archive.Get("button_xbx_l", 32)));
  add("button_ngc_r", 32, art("button_xbx_RT", archive.Get("button_xbx_r", 32)));
  add("cntr_NGC_Dpad", 32, archive.Get("cntr_XBX_Dpad", 32));
  add("cntr_NGC_Lanl", 32, archive.Get("cntr_XBX_Lanl", 32));
  add("cntr_NGC_Ranl", 32, archive.Get("cntr_XBX_Ranl", 32));
  if (const Picture start = archive.Get("cntr_XBX_strt", 32); !start.pixels.empty())
    add("cntr_NGC_strt", 64, Double(start));
  std::printf("[button images] %zu of 11 pictures ready, %d from PNG files\n", s_slots.size(), drawn);
}

void Update(bool xbox)
{
  static Clock::time_point next_check;
  static u32 scan_at = 0;
  static bool last = false, found = false;
  const auto now = Clock::now();
  if (s_slots.empty() || (now < next_check && xbox == last && scan_at == 0))
    return;
  last = xbox;
  next_check = now + std::chrono::milliseconds(250);

  auto& memory = Core::System::GetInstance().GetMemory();
  u8* const ram = memory.GetRAM();
  const u32 ram_size = memory.GetRamSizeReal();
  if (!ram)
    return;

  bool missing = false;
  for (Slot& slot : s_slots)
  {
    if (slot.address != 0)
    {
      u8* const at = ram + slot.address;
      const Picture& wanted = xbox ? slot.xbox : slot.gamecube;
      const Picture& other = xbox ? slot.gamecube : slot.xbox;
      if (Matches(other, at))
      {
        std::memcpy(at, wanted.pixels.data(), wanted.pixels.size());
        std::memcpy(at + wanted.pixels.size() + GAP, wanted.palette.data(), PALETTE);
      }
      else if (!Matches(wanted, at))
      {
        slot.address = 0;
      }
    }
    missing |= slot.address == 0;
  }
  if (!missing)
  {
    scan_at = 0;
    return;
  }

  constexpr u32 STEP = 512 * 1024;
  constexpr size_t PROBE = 512;
  const u32 end = std::min(scan_at + STEP, ram_size);
  std::vector<std::pair<u64, Slot*>> probes;
  for (Slot& slot : s_slots)
  {
    if (slot.address != 0)
      continue;
    for (const Picture* p : {&slot.gamecube, &slot.xbox})
    {
      u64 value;
      std::memcpy(&value, p->pixels.data() + PROBE, 8);
      probes.emplace_back(value, &slot);
    }
  }
  for (u32 at = scan_at; at < end; at += 32)
  {
    if (at + PROBE + 8 > ram_size)
      break;
    u64 value;
    std::memcpy(&value, ram + at + PROBE, 8);
    for (const auto& [probe, slot] : probes)
    {
      if (value == probe && at != 0 && at + Extent(*slot) <= ram_size &&
          (Matches(slot->gamecube, ram + at) || Matches(slot->xbox, ram + at)))
      {
        slot->address = at;
        found = true;
      }
    }
  }
  scan_at = end >= ram_size ? 0 : end;
  if (scan_at == 0)
    next_check = now + std::chrono::milliseconds(std::exchange(found, false) ? 250 : 3000);
}
}
