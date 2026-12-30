#pragma once

#include <string>

namespace s2pets
{
std::string CheckDisc(const std::string& image);
bool CopyDisc(const std::string& image, const std::string& folder);
int DiscCommand(int argc, char** argv);
}
