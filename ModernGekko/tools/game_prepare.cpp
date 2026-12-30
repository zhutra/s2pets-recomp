#include "game_prepare.hpp"

#include "game_code.hpp"
#include "game_disc.hpp"
#include "game_translate.h"

#include <algorithm>
#include <cstdlib>
#include <iostream>
#include <string>
#include <string_view>

namespace s2pets
{
int PrepareGame(int argc, char** argv)
{
  const std::string_view step = argc > 0 ? argv[0] : "";
  if (const int done = DiscCommand(argc, argv); done >= 0)
    return done;
  if (step == "translate" && argc == 4)
    return s2pets_translate_game(argv[1], argv[2], unsigned(std::max(1, std::atoi(argv[3]))));

  std::string error = "unknown step";
  if (step == "module-tables" && argc == 3)
  {
    if (moderngekko::port::WriteModuleTables(argv[1], argv[2], &error))
      return 0;
  }
  else if (step == "patch-dol" && argc == 4)
  {
    const auto patches = moderngekko::port::LoadDefaultDolPatches(argv[3]);
    error = patches.error;
    if (patches && moderngekko::port::PatchDol(argv[1], argv[2], patches, &error))
      return 0;
  }
  std::cerr << error << '\n';
  return 1;
}
}
