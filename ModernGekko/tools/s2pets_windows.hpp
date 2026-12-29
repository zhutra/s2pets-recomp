#pragma once

#include <atomic>
#include <deque>
#include <filesystem>
#include <mutex>
#include <optional>
#include <string>
#include <thread>
#include <vector>

namespace s2pets
{
struct Places
{
  std::filesystem::path program = "program";
  std::filesystem::path game = "data/G4OE69";
  std::filesystem::path module = "data/gG4OE69_recomp.dll";
  std::filesystem::path work = "data/work";
  std::filesystem::path user = "play";
  std::filesystem::path cache;
};

Places FindPlaces();

bool EnterProgramFolder();
bool IsReady(const Places& places);
bool IsCopied(const Places& places);

class Builder
{
public:
  ~Builder() { Stop(); }
  void Start(const Places& places, const std::filesystem::path& disc);
  void Stop();

  template <typename F>
  std::optional<int> Poll(F&& line)
  {
    std::deque<std::string> lines;
    int code;
    {
      std::lock_guard lock(m_mutex);
      lines.swap(m_lines);
      code = m_code;
    }
    for (const auto& text : lines)
      line(text);
    if (code < 0)
      return std::nullopt;
    if (m_thread.joinable())
      m_thread.join();
    m_code = -1;
    return code;
  }

private:
  struct Failure
  {
    std::string text;
  };
  void Say(std::string line);
  void Step(int number, const char* text);
  void Build(const Places& places, const std::filesystem::path& disc);
  int Run(const std::vector<std::wstring>& command, bool show);
  void Compile(const Places& places, const std::filesystem::path& code,
               const std::filesystem::path& objects);

  std::thread m_thread;
  std::mutex m_mutex, m_start;
  std::deque<std::string> m_lines;
  int m_code = -1;
  std::atomic<bool> m_stop = false;
  void* m_job = nullptr;
};

int Play(const Places& places);
}
