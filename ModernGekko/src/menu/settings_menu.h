#pragma once

#include <string>

namespace settings_menu
{
struct Settings
{
  int display = 1;
  int resolution = 3;
  bool wide = true;
  int frame_rate = 60;
  bool intro = true;
  int antialiasing = 1;
  int button_images = 0;
};

const Settings& Start(const std::string& path, const std::string& frontend_config, bool& fullscreen);
void ApplyNow();
void Stop();
}
