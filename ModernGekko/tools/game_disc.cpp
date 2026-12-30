#include "game_disc.hpp"

#include <array>
#include <cstdint>
#include <cstring>
#include <iostream>
#include <memory>
#include <string_view>
#include <vector>

#include "DiscIO/Blob.h"
#include "DiscIO/DiscExtractor.h"
#include "DiscIO/Filesystem.h"
#include "DiscIO/Volume.h"

namespace s2pets
{
namespace
{
constexpr const char* DISC_ID = "G4OE69";
constexpr std::uint32_t DISC_MAGIC = 0xc2339f3d;

std::uint32_t Number(const std::uint8_t* from)
{
  return std::uint32_t(from[0]) << 24 | from[1] << 16 | from[2] << 8 | from[3];
}
}

std::string CheckDisc(const std::string& image)
{
  const std::unique_ptr<DiscIO::BlobReader> disc = DiscIO::CreateBlobReader(image);
  if (!disc)
    return "This file can't be read.";
  std::array<std::uint8_t, 0x440> head{};
  if (!disc->Read(0, head.size(), head.data()) || std::memcmp(head.data(), DISC_ID, 6) != 0 ||
      Number(&head[0x1c]) != DISC_MAGIC)
  {
    return "This is not the right disc.";
  }

  const std::string damaged = "This file is damaged or incomplete.";
  const std::uint64_t size = disc->GetDataSize();
  const std::uint32_t table_at = Number(&head[0x424]), table_size = Number(&head[0x428]);
  if (table_size < 12 || table_size > 16 * 1024 * 1024 || std::uint64_t(table_at) + table_size > size)
    return damaged;
  std::vector<std::uint8_t> table(table_size);
  if (!disc->Read(table_at, table_size, table.data()))
    return damaged;
  const std::uint64_t entries = Number(&table[8]);
  if (entries * 12 > table_size)
    return damaged;
  for (std::size_t i = 1; i < entries; ++i)
  {
    if (table[i * 12] == 0 &&
        std::uint64_t(Number(&table[i * 12 + 4])) + Number(&table[i * 12 + 8]) > size)
    {
      return damaged;
    }
  }
  return {};
}

bool CopyDisc(const std::string& image, const std::string& folder)
{
  const std::unique_ptr<DiscIO::Volume> disc = DiscIO::CreateVolume(image);
  const DiscIO::FileSystem* const files = disc ? disc->GetFileSystem(disc->GetGamePartition()) : nullptr;
  if (!files || !DiscIO::ExportSystemData(*disc, disc->GetGamePartition(), folder))
    return false;
  DiscIO::ExportDirectory(*disc, disc->GetGamePartition(), files->GetRoot(), true, "", folder + "/files",
                          [](const std::string&) { return false; });
  return true;
}

int DiscCommand(int argc, char** argv)
{
  const std::string_view step = argc > 0 ? argv[0] : "";
  if (step == "check" && argc == 2)
  {
    const std::string wrong = CheckDisc(argv[1]);
    if (wrong.empty())
      return 0;
    std::cout << "::wrong " << wrong << '\n';
    return 1;
  }
  if (step == "extract" && argc == 3)
    return CopyDisc(argv[1], argv[2]) ? 0 : 1;
  return -1;
}
}
