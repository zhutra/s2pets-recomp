#include "game_code.hpp"

#include <algorithm>
#include <cctype>
#include <charconv>
#include <fstream>
#include <iomanip>
#include <optional>
#include <sstream>
#include <string_view>
#include <unordered_set>

namespace fs = std::filesystem;

namespace moderngekko::port
{
namespace
{
std::string Trim(std::string value)
{
  while (!value.empty() && std::isspace(static_cast<unsigned char>(value.front())))
    value.erase(value.begin());
  while (!value.empty() && std::isspace(static_cast<unsigned char>(value.back())))
    value.pop_back();
  return value;
}

std::uint64_t Fnv1a(std::string_view value)
{
  std::uint64_t hash = 0xcbf29ce484222325ULL;
  for (unsigned char c : value)
    hash = (hash ^ c) * 0x100000001b3ULL;
  return hash;
}

std::uint32_t ReadBE32(const std::uint8_t* data)
{
  return (std::uint32_t{data[0]} << 24) | (std::uint32_t{data[1]} << 16) |
         (std::uint32_t{data[2]} << 8) | data[3];
}

void WriteBE32(std::uint8_t* data, std::uint32_t value)
{
  data[0] = static_cast<std::uint8_t>(value >> 24);
  data[1] = static_cast<std::uint8_t>(value >> 16);
  data[2] = static_cast<std::uint8_t>(value >> 8);
  data[3] = static_cast<std::uint8_t>(value);
}

bool ParseHex32(std::string_view value, std::uint32_t* parsed)
{
  if (value.starts_with("0x") || value.starts_with("0X"))
    value.remove_prefix(2);
  const auto result = std::from_chars(value.data(), value.data() + value.size(), *parsed, 16);
  return result.ec == std::errc{} && result.ptr == value.data() + value.size();
}

std::optional<std::size_t> MatchAt(std::string_view text, std::size_t at, std::string_view pattern,
                                   std::vector<std::uint32_t>* values)
{
  for (const char c : pattern)
  {
    if (c == ' ')
    {
      while (at < text.size() && std::isspace(static_cast<unsigned char>(text[at])))
        ++at;
    }
    else if (c == '#')
    {
      std::uint32_t value = 0;
      const auto [end, error] = std::from_chars(text.data() + at, text.data() + text.size(), value, 16);
      if (error != std::errc{})
        return std::nullopt;
      values->push_back(value);
      at = static_cast<std::size_t>(end - text.data());
    }
    else if (at >= text.size() || text[at++] != c)
      return std::nullopt;
  }
  return at;
}

std::vector<std::vector<std::uint32_t>> MatchAll(std::string_view text, std::string_view start,
                                                 std::string_view rest)
{
  std::vector<std::vector<std::uint32_t>> result;
  for (std::size_t at = 0; (at = text.find(start, at)) != std::string_view::npos;)
  {
    std::vector<std::uint32_t> values;
    at += start.size();
    if (const auto end = MatchAt(text, at, rest, &values))
    {
      result.push_back(std::move(values));
      at = *end;
    }
  }
  return result;
}
}  // namespace

DolPatchSet LoadDefaultDolPatches(const fs::path& path)
{
  std::ifstream input(path);
  if (!input)
    return {};

  std::vector<std::string> lines;
  std::string line;
  while (std::getline(input, line))
    lines.push_back(Trim(std::move(line)));

  std::unordered_set<std::string> enabled;
  std::string section;
  for (const std::string& current : lines)
  {
    if (current.starts_with('[') && current.ends_with(']'))
      section = current.substr(1, current.size() - 2);
    else if (section == "OnFrame_Enabled" && current.starts_with('$'))
      enabled.insert(current.substr(1));
  }
  if (enabled.empty())
    return {};

  DolPatchSet patches;
  std::string patch_name;
  for (const std::string& current : lines)
  {
    if (current.starts_with('[') && current.ends_with(']'))
    {
      section = current.substr(1, current.size() - 2);
      patch_name.clear();
      continue;
    }
    if (section != "OnFrame")
      continue;
    if (current.starts_with('$'))
    {
      patch_name = current.substr(1);
      continue;
    }
    if (current.empty() || current.starts_with('#') || current.starts_with(';') ||
        !enabled.contains(patch_name))
      continue;

    const std::size_t first = current.find(':');
    const std::size_t second = current.find(':', first == std::string::npos ? first : first + 1);
    if (first == std::string::npos || second == std::string::npos ||
        current.find(':', second + 1) != std::string::npos ||
        current.substr(first + 1, second - first - 1) != "dword")
    {
      patches.error = "unsupported enabled DOL patch line in " + path.string();
      return patches;
    }
    DolPatch patch{};
    if (!ParseHex32(std::string_view(current).substr(0, first), &patch.address) ||
        !ParseHex32(std::string_view(current).substr(second + 1), &patch.value))
    {
      patches.error = "malformed enabled DOL patch line in " + path.string();
      return patches;
    }
    patches.entries.push_back(patch);
  }

  std::ostringstream identity;
  identity << std::hex << std::setfill('0');
  for (const DolPatch& patch : patches.entries)
    identity << std::setw(8) << patch.address << std::setw(8) << patch.value;
  std::ostringstream fingerprint;
  fingerprint << std::hex << std::setfill('0') << std::setw(16) << Fnv1a(identity.str());
  patches.fingerprint = fingerprint.str();
  return patches;
}

bool WriteModuleTables(const fs::path& generated, const fs::path& output, std::string* error)
{
  const auto read = [&](const char* name) {
    std::ifstream in(generated / name, std::ios::binary);
    std::ostringstream text;
    text << in.rdbuf();
    return in ? text.str() : std::string{};
  };
  const std::string header = read("generated.h"), smc = read("generated_smc.txt"), dol = read("main.dol");
  if (header.empty() || dol.size() < 0x100)
  {
    *error = "incomplete DolRecomp output in " + generated.string();
    return false;
  }

  using Range = std::pair<std::uint32_t, std::uint32_t>;
  std::vector<Range> code;
  for (const auto& v : MatchAll(header, "address >= 0x", "#u && address < 0x#u"))
    code.emplace_back(v[0], v[1]);
  for (const auto& v : MatchAll(header, "u32", " offset = address - 0x#u ; if ( offset < 0x#u"))
    code.emplace_back(v[0], v[0] + v[1]);
  std::sort(code.begin(), code.end());
  code.erase(std::unique(code.begin(), code.end()), code.end());

  std::vector<std::uint32_t> functions;
  for (const auto& v : MatchAll(header, "void func_", "#(CPUState* ctx);"))
    functions.push_back(v[0]);
  std::sort(functions.begin(), functions.end());
  if (code.empty() || functions.empty())
  {
    *error = "no functions found in generated.h";
    return false;
  }
  std::vector<Range> chunks;
  for (std::size_t i = 0; i < functions.size(); ++i)
  {
    const auto in = std::find_if(code.begin(), code.end(), [&](const Range& r) {
      return r.first <= functions[i] && functions[i] < r.second;
    });
    if (in == code.end())
    {
      *error = "a function is outside all code ranges";
      return false;
    }
    std::uint32_t end = in->second;
    if (i + 1 < functions.size() && in->first <= functions[i + 1] && functions[i + 1] < in->second)
      end = functions[i + 1];
    chunks.emplace_back(functions[i], end);
  }

  std::vector<Range> smc_ranges;
  std::istringstream lines(smc);
  for (std::string line; std::getline(lines, line);)
  {
    std::vector<std::uint32_t> v;
    if (MatchAt(line, 0, " 0x#-0x#", &v))
      smc_ranges.emplace_back(v[0], v[1] + 4);
  }
  std::sort(smc_ranges.begin(), smc_ranges.end());

  std::ostringstream out;
  out << std::uppercase << std::hex << std::setfill('0');
  const auto table = [&](const char* name, const std::vector<Range>& ranges, const char* count) {
    out << "static const StaticRecompRange " << name << "[] = {\n";
    for (const auto& [a, b] : ranges)
      out << "    {0x" << std::setw(8) << a << "u, 0x" << std::setw(8) << b << "u},\n";
    if (ranges.empty())
      out << "    {0u, 0u}, /* C and MSVC do not support zero-sized arrays. */\n";
    out << "};\n#define " << count << ' ' << std::dec << ranges.size() << std::hex << "u\n";
  };
  out << "// Generated by gen_module_tables.py \xE2\x80\x94 do not edit.\n";
  table("s_code_ranges", code, "MODULE_CODE_RANGE_COUNT");
  table("s_smc_ranges", smc_ranges, "MODULE_SMC_RANGE_COUNT");
  table("s_chunk_ranges", chunks, "MODULE_CHUNK_RANGE_COUNT");
  out << "static const u64 s_chunk_hashes[] = {\n";
  const auto* const bytes = reinterpret_cast<const std::uint8_t*>(dol.data());
  for (const auto& [a, b] : chunks)
  {
    std::optional<std::uint64_t> hash;
    for (std::size_t i = 0; i < 18 && !hash; ++i)
    {
      const std::uint64_t offset = ReadBE32(bytes + i * 4), address = ReadBE32(bytes + 0x48 + i * 4),
                          size = ReadBE32(bytes + 0x90 + i * 4);
      if (!offset || !address || !size || a < address || b > address + size ||
          offset + b - address > dol.size())
        continue;
      hash = 0xCBF29CE484222325;
      for (std::uint64_t at = offset + a - address; at < offset + b - address; ++at)
        *hash = (*hash ^ bytes[at]) * 0x100000001B3;
    }
    if (!hash)
    {
      *error = "a chunk is not inside one DOL section";
      return false;
    }
    out << "    0x" << std::setw(16) << *hash << "u,\n";
  }
  out << "};\n";
  std::ofstream file(output, std::ios::binary);
  file << out.str();
  file.close();
  if (!file)
    *error = "can't write " + output.string();
  return bool(file);
}

bool PatchDol(const fs::path& input_path, const fs::path& output_path,
              const DolPatchSet& patches, std::string* error)
{
  std::ifstream input(input_path, std::ios::binary | std::ios::ate);
  if (!input)
  {
    *error = "can't open " + input_path.string();
    return false;
  }
  const std::streamoff input_size = input.tellg();
  if (input_size < 0x100)
  {
    *error = "malformed DOL " + input_path.string();
    return false;
  }
  std::vector<std::uint8_t> bytes(static_cast<std::size_t>(input_size));
  input.seekg(0);
  if (!input.read(reinterpret_cast<char*>(bytes.data()), input_size))
  {
    *error = "can't read " + input_path.string();
    return false;
  }

  for (const DolPatch& patch : patches.entries)
  {
    bool applied = false;
    for (std::size_t section_index = 0; section_index < 18; ++section_index)
    {
      const std::uint32_t offset = ReadBE32(bytes.data() + section_index * 4);
      const std::uint32_t address = ReadBE32(bytes.data() + 0x48 + section_index * 4);
      const std::uint32_t size = ReadBE32(bytes.data() + 0x90 + section_index * 4);
      if (patch.address < address ||
          static_cast<std::uint64_t>(patch.address) + 4 >
              static_cast<std::uint64_t>(address) + size)
        continue;
      const std::uint64_t patch_offset =
          static_cast<std::uint64_t>(offset) + patch.address - address;
      if (patch_offset + 4 > bytes.size())
      {
        *error = "DOL patch points outside the file";
        return false;
      }
      WriteBE32(bytes.data() + patch_offset, patch.value);
      applied = true;
      break;
    }
    if (!applied)
    {
      std::ostringstream message;
      message << "DOL patch address 0x" << std::hex << patch.address
              << " is outside every section";
      *error = message.str();
      return false;
    }
  }

  std::ofstream output(output_path, std::ios::binary | std::ios::trunc);
  if (!output || !output.write(reinterpret_cast<const char*>(bytes.data()), bytes.size()))
  {
    *error = "can't write " + output_path.string();
    return false;
  }
  return true;
}
}  // namespace moderngekko::port
