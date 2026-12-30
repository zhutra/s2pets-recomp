#include "s2pets_windows.hpp"

#include <windows.h>

#include <bcrypt.h>

#include <algorithm>
#include <array>
#include <fstream>
#include <functional>

namespace fs = std::filesystem;

namespace s2pets
{
namespace
{
constexpr const char* DOL_SHA256 = "52f29ee05b2441da3fcae2e0044347c71a343950052ed49cf3628666c466de60";
constexpr const char* FILES_SHA256 = "662e296996f68415280bf9df7b8e96e26f5b13f0d102d446d2b664453c61da91";

class Sha256
{
public:
  Sha256()
  {
    BCryptOpenAlgorithmProvider(&m_algorithm, BCRYPT_SHA256_ALGORITHM, nullptr, 0);
    BCryptCreateHash(m_algorithm, &m_hash, nullptr, 0, nullptr, 0, 0);
  }
  ~Sha256()
  {
    BCryptDestroyHash(m_hash);
    BCryptCloseAlgorithmProvider(m_algorithm, 0);
  }
  void Add(const void* data, size_t size)
  {
    BCryptHashData(m_hash, static_cast<PUCHAR>(const_cast<void*>(data)), ULONG(size), 0);
  }
  std::string Hex()
  {
    std::array<unsigned char, 32> digest{};
    BCryptFinishHash(m_hash, digest.data(), ULONG(digest.size()), 0);
    std::string result;
    for (const unsigned char byte : digest)
    {
      result += "0123456789abcdef"[byte >> 4];
      result += "0123456789abcdef"[byte & 15];
    }
    return result;
  }

private:
  BCRYPT_ALG_HANDLE m_algorithm = nullptr;
  BCRYPT_HASH_HANDLE m_hash = nullptr;
};

std::string HashFile(const fs::path& path)
{
  std::ifstream in(path, std::ios::binary);
  if (!in)
    return {};
  Sha256 hash;
  std::vector<char> buffer(1 << 20);
  while (in.read(buffer.data(), std::streamsize(buffer.size())) || in.gcount() > 0)
    hash.Add(buffer.data(), size_t(in.gcount()));
  return hash.Hex();
}

std::string Utf8(const fs::path& path)
{
  const auto text = path.generic_u8string();
  return {text.begin(), text.end()};
}

std::string HashFolder(const fs::path& folder, const std::atomic<bool>& stop)
{
  std::vector<std::string> names;
  std::error_code ec;
  for (const auto& entry : fs::recursive_directory_iterator(folder, ec))
  {
    if (entry.is_regular_file(ec))
      names.push_back("./" + Utf8(entry.path().lexically_relative(folder)));
  }
  std::ranges::sort(names);
  Sha256 list;
  for (const std::string& name : names)
  {
    if (stop)
      return {};
    const std::string line =
        HashFile(folder / fs::path(std::u8string(name.begin(), name.end()))) + "  " + name + "\n";
    list.Add(line.data(), line.size());
  }
  return list.Hex();
}

std::wstring CommandLine(const std::vector<std::wstring>& command)
{
  std::wstring line;
  for (const std::wstring& argument : command)
  {
    if (!line.empty())
      line += L' ';
    if (!argument.empty() && argument.find_first_of(L" \t\"") == std::wstring::npos)
    {
      line += argument;
      continue;
    }
    line += L'"';
    size_t slashes = 0;
    for (const wchar_t c : argument)
    {
      if (c == L'"')
        line.append(slashes + 1, L'\\');
      slashes = c == L'\\' ? slashes + 1 : 0;
      line += c;
    }
    line.append(slashes, L'\\');
    line += L'"';
  }
  return line;
}

std::vector<std::wstring> Words(const std::wstring& text)
{
  std::vector<std::wstring> result;
  for (size_t at = 0; (at = text.find_first_not_of(L" \n", at)) != std::wstring::npos;)
  {
    const size_t end = std::min(text.find_first_of(L" \n", at), text.size());
    result.push_back(text.substr(at, end - at));
    at = end;
  }
  return result;
}

int Processors()
{
  return std::max(1, int(std::thread::hardware_concurrency()) - 2);
}

class Meter
{
public:
  explicit Meter(std::function<void()> tick)
      : m_thread([tick = std::move(tick)](std::stop_token stop) {
          for (int i = 1; !stop.stop_requested(); ++i)
          {
            std::this_thread::sleep_for(std::chrono::milliseconds(100));
            if (i % 15 == 0)
              tick();
          }
        })
  {
  }

private:
  std::jthread m_thread;
};
}

bool EnterProgramFolder()
{
  std::wstring path(32768, L'\0');
  path.resize(GetModuleFileNameW(nullptr, path.data(), DWORD(path.size())));
  return !path.empty() && SetCurrentDirectoryW(fs::path(path).parent_path().c_str());
}

Places FindPlaces()
{
  Places places;
  const wchar_t* const given = _wgetenv(L"RECOMPLAUNCHER_DATA");
  const wchar_t* const launcher = _wgetenv(L"RECOMPLAUNCHER");
  fs::path data;
  if (given && *given)
  {
    std::error_code ec;
    data = fs::proximate(given, ec);
    if (ec || data.empty())
      data = given;
  }
  else if (launcher && std::wstring(launcher) == L"1")
    data = "recompdata";
  if (data.empty())
    return places;
  places.game = data / places.game;
  places.module = data / places.module;
  places.work = data / places.work;
  places.user = data / places.user;
  places.cache = data / "cache";
  return places;
}

bool IsCopied(const Places& places)
{
  std::error_code ec;
  return fs::is_regular_file(places.game / "sys/main.dol", ec);
}

bool IsReady(const Places& places)
{
  std::error_code ec;
  return fs::is_regular_file(places.module, ec) && fs::is_regular_file(places.game / "sys/main.dol", ec);
}

void Builder::Say(std::string line)
{
  std::lock_guard lock(m_mutex);
  m_lines.push_back(std::move(line));
}

void Builder::Step(int number, const char* text)
{
  Say("::step " + std::to_string(number) + "/4 " + text);
  Say("::progress 0");
}

void Builder::Start(const Places& places, const fs::path& disc)
{
  m_stop = false;
  m_code = -1;
  m_job = CreateJobObjectW(nullptr, nullptr);
  JOBOBJECT_EXTENDED_LIMIT_INFORMATION limits{};
  limits.BasicLimitInformation.LimitFlags = JOB_OBJECT_LIMIT_KILL_ON_JOB_CLOSE;
  SetInformationJobObject(m_job, JobObjectExtendedLimitInformation, &limits, sizeof(limits));
  m_thread = std::thread([this, places, disc] {
    int code = 1;
    try
    {
      Build(places, disc);
      code = 0;
    }
    catch (const Failure& failure)
    {
      Say("::error " + failure.text);
    }
    catch (const std::exception& error)
    {
      Say(error.what());
      Say("::error Building the game failed. The details are in the log.");
    }
    std::lock_guard lock(m_mutex);
    m_code = code;
  });
}

void Builder::Stop()
{
  m_stop = true;
  if (m_job)
    TerminateJobObject(m_job, 1);
  if (m_thread.joinable())
    m_thread.join();
  if (m_job)
    CloseHandle(m_job);
  m_job = nullptr;
}

int Builder::Run(const std::vector<std::wstring>& command, bool show)
{
  std::wstring line = CommandLine(command);
  HANDLE read = nullptr;
  PROCESS_INFORMATION process{};
  {
    std::lock_guard lock(m_start);
    if (m_stop)
      return -1;
    SECURITY_ATTRIBUTES inherit{sizeof(inherit), nullptr, TRUE};
    HANDLE write = nullptr;
    if (!CreatePipe(&read, &write, &inherit, 0))
      return -1;
    SetHandleInformation(read, HANDLE_FLAG_INHERIT, 0);
    HANDLE none = CreateFileW(L"NUL", GENERIC_READ, FILE_SHARE_READ | FILE_SHARE_WRITE, &inherit,
                              OPEN_EXISTING, 0, nullptr);
    STARTUPINFOW startup{};
    startup.cb = sizeof(startup);
    startup.dwFlags = STARTF_USESTDHANDLES;
    startup.hStdInput = none;
    startup.hStdOutput = startup.hStdError = write;
    const BOOL started =
        CreateProcessW(nullptr, line.data(), nullptr, nullptr, TRUE,
                       CREATE_NO_WINDOW | CREATE_SUSPENDED | BELOW_NORMAL_PRIORITY_CLASS, nullptr,
                       nullptr, &startup, &process);
    CloseHandle(write);
    CloseHandle(none);
    if (!started)
    {
      Say("Could not start " + Utf8(command[0]) + ", error " + std::to_string(GetLastError()));
      CloseHandle(read);
      return -1;
    }
    AssignProcessToJobObject(m_job, process.hProcess);
    ResumeThread(process.hThread);
  }
  std::string partial;
  char buffer[4096];
  for (DWORD size = 0; ReadFile(read, buffer, sizeof(buffer), &size, nullptr) && size > 0;)
  {
    partial.append(buffer, size);
    for (size_t end; (end = partial.find('\n')) != std::string::npos; partial.erase(0, end + 1))
    {
      if (show)
        Say(partial.substr(0, std::min<size_t>(end, 300)));
    }
  }
  if (show && !partial.empty())
    Say(partial.substr(0, 300));
  WaitForSingleObject(process.hProcess, INFINITE);
  DWORD code = 1;
  GetExitCodeProcess(process.hProcess, &code);
  CloseHandle(read);
  CloseHandle(process.hThread);
  CloseHandle(process.hProcess);
  return int(code);
}

void Builder::Compile(const Places& places, const fs::path& code, const fs::path& objects)
{
  const fs::path engine = places.program / "engine";
  const std::wstring clang = (places.program / "tools/bin/clang.exe").wstring();
  if (Run({(places.program / "moderngekko-run.exe").wstring(), L"--prepare", L"module-tables", code.wstring(),
           (objects / "module_tables.inc").wstring()}, true) != 0)
  {
    throw Failure{"Building the game failed. The details are in the log."};
  }
  const std::wstring common = L"--target=x86_64-w64-mingw32 -march=native -O2 -flto=thin";
  std::vector<std::wstring> flags = Words(
      common + L" -std=gnu11 -fvisibility=hidden -ffp-contract=off -fno-fast-math -DNDEBUG"
               L" -fno-stack-protector -fcf-protection=none"
               L" -DGXRUNTIME_FP_INLINE_HOT -DGXRUNTIME_NO_RESERVATION -DGXRUNTIME_NO_FPRF"
               L" -DGXRUNTIME_GC_FAST_MEM=1 -DDOLRECOMP_CPU_HEADER=\"core/cpu.h\""
               L" -DMODULE_GAME_ID=\"G4OE69\" -Wno-profile-instr-unprofiled"
               L" -Wno-profile-instr-out-of-date -Wno-backend-plugin");
  flags.push_back(L"-fprofile-instr-use=" + (places.program / "game.profdata").generic_wstring());
  for (const fs::path& include : {code, engine / "GXRuntime/include", engine / "StaticRecomp", objects})
    flags.push_back(L"-I" + include.generic_wstring());

  std::vector<fs::path> sources = {engine / "module-template/module_export.c"};
  for (const char* const name : {"cpu", "cpu_exception", "cpu_interpreter", "cpu_interpreter_table",
                                 "cpu_interpreter_float", "cpu_interpreter_integer"})
  {
    sources.push_back(engine / "GXRuntime/src/core" / (std::string(name) + ".c"));
  }
  std::vector<fs::path> chunks;
  for (const auto& entry : fs::directory_iterator(code / "chunks"))
  {
    if (entry.path().extension() == ".c")
      chunks.push_back(entry.path());
  }
  std::ranges::sort(chunks);
  sources.insert(sources.end(), chunks.begin(), chunks.end());

  MEMORYSTATUSEX memory{};
  memory.dwLength = sizeof(memory);
  GlobalMemoryStatusEx(&memory);
  const int jobs = std::clamp(int(memory.ullAvailPhys >> 30), 1, Processors());
  const int total = int(sources.size());
  std::atomic<int> next = 0, done = 0;
  std::atomic<bool> failed = false;
  {
    std::vector<std::jthread> workers;
    for (int job = 0; job < jobs; ++job)
    {
      workers.emplace_back([&] {
        for (int i; !failed && !m_stop && (i = next++) < total;)
        {
          const fs::path object = objects / (std::to_string(i + 1) + ".o");
          std::error_code ec;
          if (!fs::exists(object, ec))
          {
            fs::path part = object;
            part += ".part";
            std::vector<std::wstring> command = {clang};
            command.insert(command.end(), flags.begin(), flags.end());
            command.insert(command.end(), {L"-c", sources[i].generic_wstring(), L"-o",
                                           part.generic_wstring()});
            if (Run(command, true) != 0 || (fs::rename(part, object, ec), ec))
            {
              failed = true;
              return;
            }
          }
          const int ready = ++done;
          Say("[" + std::to_string(ready) + "/" + std::to_string(total) + "] " +
              Utf8(sources[i].filename()));
          Say("::progress " + std::to_string(ready * 70 / total));
        }
      });
    }
  }
  if (failed || m_stop)
    throw Failure{"Building the game failed. The details are in the log."};

  std::vector<std::wstring> link = {clang};
  const auto more = Words(common + L" -O3 -shared -static -fuse-ld=lld -rtlib=compiler-rt -unwindlib=none");
  link.insert(link.end(), more.begin(), more.end());
  const fs::path parts = objects / "parts";
  link.push_back(L"-Xlinker");
  link.push_back(L"--thinlto-cache-dir=" + parts.generic_wstring());
  link.push_back(L"-Wl,--thinlto-jobs=" + std::to_wstring(jobs));
  link.insert(link.end(), {L"-o", (objects / "game.dll").generic_wstring()});
  {
    std::ofstream list(objects / "objects.txt");
    for (int i = 1; i <= total; ++i)
      list << '"' << Utf8(objects / (std::to_string(i) + ".o")) << "\"\n";
  }
  link.push_back(L"@" + (objects / "objects.txt").generic_wstring());
  const Meter meter([&] {
    std::error_code ec;
    int count = 0;
    for (const auto& entry : fs::directory_iterator(parts, ec))
      count += entry.path().filename().wstring().starts_with(L"llvmcache-");
    Say("::progress " + std::to_string(70 + std::min(29, count * 29 / total)));
  });
  if (Run(link, true) != 0)
    throw Failure{"Building the game failed. The details are in the log."};
}

void Builder::Build(const Places& places, const fs::path& disc)
{
  const Failure stopped{"Stopped."};
  Step(1, "Checking the disc");
  const fs::path runner = places.program / "moderngekko-run.exe",
                 patches = places.program / "system/GameSettings/G4OE69.ini";
  for (const fs::path& part :
       {runner, patches, places.program / "game.profdata", places.program / "tools/bin/clang.exe"})
  {
    if (!fs::is_regular_file(part))
      throw Failure{"A part of this program is missing: " + Utf8(part)};
  }
  std::error_code ec;
  if (!disc.empty() && Run({runner.wstring(), L"--prepare", L"check", disc.wstring()}, true) != 0)
    throw Failure{"This file can't be read: " + Utf8(disc.filename())};
  fs::create_directories(places.work, ec);
  if (ec)
    throw Failure{"Can't write to this folder: " +
                  Utf8(places.cache.empty() ? fs::current_path() : fs::absolute(places.cache.parent_path()))};
  const HANDLE lock = CreateFileW((places.work / "lock").c_str(), GENERIC_WRITE, 0, nullptr,
                                  CREATE_ALWAYS, FILE_FLAG_DELETE_ON_CLOSE, nullptr);
  if (lock == INVALID_HANDLE_VALUE)
    throw Failure{"The game is already being prepared in another window."};
  struct Unlock
  {
    HANDLE handle;
    ~Unlock() { CloseHandle(handle); }
  } const unlock{lock};

  const fs::path dol = places.game / "sys/main.dol";
  const auto free = fs::space(places.work, ec).available >> 30;
  if (!ec && !fs::exists(dol) && free < 3)
    throw Failure{"Not enough free disk space: 3 GB are needed, " + std::to_string(free) + " GB are free."};

  Step(2, "Copying the game's files from your disc image");
  if (HashFile(dol) != DOL_SHA256)
  {
    if (disc.empty())
      throw Failure{"The copied files of the game are damaged. Delete this folder: " + Utf8(places.game)};
    if (fs::exists(places.game))
      throw Failure{"There is already something else in " + Utf8(places.game) + ". Move it away first."};
    fs::path part = places.game;
    part += ".part";
    fs::remove_all(part);
    int code;
    {
      const Meter meter([&] {
        std::error_code error;
        std::uintmax_t size = 0;
        for (const auto& entry : fs::recursive_directory_iterator(part, error))
        {
          if (entry.is_regular_file(error))
            size += entry.file_size(error);
        }
        Say("::progress " + std::to_string(std::min<std::uintmax_t>(100, (size >> 20) * 100 / 1010)));
      });
      code = Run({runner.wstring(), L"--prepare", L"extract", disc.wstring(), part.wstring()}, true);
    }
    const bool good = code == 0 && !m_stop && HashFolder(part, m_stop) == FILES_SHA256;
    if (m_stop)
      throw stopped;
    if (!good)
    {
      fs::remove_all(part, ec);
      throw Failure{"This disc image is damaged. Copy it from your disc again: " + Utf8(disc.filename())};
    }
    fs::rename(part, places.game);
  }

  Step(3, "Translating the game into C code");
  const fs::path code = places.work / "code", objects = places.work / "objects",
                 patched = places.work / "patched-main.dol";
  const std::string made_by = HashFile(runner) + HashFile(patches);
  std::string before;
  std::ifstream(code / "finished") >> before;
  if (before != made_by)
  {
    fs::remove_all(code);
    fs::remove_all(objects);
    fs::create_directories(code);
    if (Run({runner.wstring(), L"--prepare", L"patch-dol", dol.wstring(), patched.wstring(),
             patches.wstring()}, true) != 0)
    {
      throw Failure{"Preparing the game's program failed."};
    }
    if (Run({runner.wstring(), L"--prepare", L"translate", patched.wstring(), code.wstring(),
             std::to_wstring(Processors())}, false) != 0 ||
        !fs::exists(code / "generated/generated.h"))
    {
      throw Failure{"Translating the game failed."};
    }
    fs::copy_file(patched, code / "generated/main.dol", fs::copy_options::overwrite_existing);
    std::ofstream(code / "finished") << made_by;
  }
  if (m_stop)
    throw stopped;

  Step(4, "Building the game for this computer. This is the long part.");
  fs::create_directories(objects);
  Compile(places, code / "generated", objects);
  if (m_stop)
    throw stopped;
  fs::rename(objects / "game.dll", places.module);
  fs::remove_all(code, ec);
  fs::remove_all(objects, ec);
  fs::remove(patched, ec);
  Say("::progress 100");
  Say("::done");
}

int Play(const Places& places)
{
  const fs::path& user = places.user;
  std::error_code ec;
  fs::create_directories(user / "GameSettings", ec);
  if (!fs::exists(user / "config.ini", ec))
  {
    std::ofstream(user / "config.ini") << "# ModernGekko frontend settings\n"
                                          "[Video]\n"
                                          "resolution=1920x1080\n"
                                          "backend=Vulkan\n"
                                          "fullscreen=true\n"
                                          "show_fps_in_title=true\n"
                                          "[Input]\n"
                                          "[Netplay]\n"
                                          "nickname=Player\n"
                                          "address=127.0.0.1\n"
                                          "port=2626\n"
                                          "buffer=auto\n";
  }
  SetEnvironmentVariableW(L"MODERNGEKKO_SETTINGS", (user / "settings.ini").c_str());
  SetEnvironmentVariableW(L"MODERNGEKKO_BUTTON_ART", (places.program / "buttons").c_str());
  if (!places.cache.empty())
    SetEnvironmentVariableW(L"MODERNGEKKO_CACHE", places.cache.c_str());
  std::wstring line = CommandLine({(places.program / "moderngekko-run.exe").wstring(), L"--game",
                                   places.game.wstring(), L"--module", places.module.wstring(),
                                   L"--graphics", L"Vulkan", L"--user-dir", user.wstring()});
  if (const wchar_t* const more = _wgetenv(L"S2PETS_ARGS"))
    line += std::wstring(L" ") + more;
  STARTUPINFOW startup{};
  startup.cb = sizeof(startup);
  PROCESS_INFORMATION process{};
  if (!CreateProcessW(nullptr, line.data(), nullptr, nullptr, TRUE, CREATE_NO_WINDOW, nullptr, nullptr,
                      &startup, &process))
  {
    return 1;
  }
  AllowSetForegroundWindow(process.dwProcessId);
  WaitForSingleObject(process.hProcess, INFINITE);
  DWORD code = 1;
  GetExitCodeProcess(process.hProcess, &code);
  CloseHandle(process.hThread);
  CloseHandle(process.hProcess);
  return int(code);
}
}
