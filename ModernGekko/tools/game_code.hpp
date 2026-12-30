#pragma once

#include <cstdint>
#include <filesystem>
#include <string>
#include <vector>

namespace moderngekko::port
{
struct DolPatch
{
  std::uint32_t address;
  std::uint32_t value;
};

struct DolPatchSet
{
  std::vector<DolPatch> entries;
  std::string fingerprint = "none";
  std::string error;

  explicit operator bool() const { return error.empty(); }
};

DolPatchSet LoadDefaultDolPatches(const std::filesystem::path& path);

bool PatchDol(const std::filesystem::path& input_path, const std::filesystem::path& output_path,
              const DolPatchSet& patches, std::string* error);

bool WriteModuleTables(const std::filesystem::path& generated, const std::filesystem::path& output,
                       std::string* error);
}  // namespace moderngekko::port
