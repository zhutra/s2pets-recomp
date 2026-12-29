// Copyright 2026 ModernGekko contributors
// SPDX-License-Identifier: GPL-2.0-or-later

#pragma once

#if defined(__linux__) && defined(__x86_64__)
#include <cstdint>
#include <cstdio>
#include <cstdlib>
#include <cstring>
#include <link.h>
#include <sys/mman.h>

namespace StaticRecompHugeText
{
struct Search
{
  uintptr_t inside;
  uintptr_t begin = 0;
  uintptr_t end = 0;
};

inline int FindSegment(dl_phdr_info* info, size_t, void* user)
{
  auto* s = static_cast<Search*>(user);
  for (int i = 0; i < info->dlpi_phnum; ++i)
  {
    const auto& ph = info->dlpi_phdr[i];
    const uintptr_t start = info->dlpi_addr + ph.p_vaddr;
    if (ph.p_type == PT_LOAD && ph.p_flags == (PF_R | PF_X) && s->inside >= start &&
        s->inside < start + ph.p_filesz)
    {
      s->begin = start;
      s->end = start + ph.p_filesz;
      return 1;
    }
  }
  return 0;
}

inline void Remap(const void* inside)
{
  if (const char* e = std::getenv("STATICRECOMP_HUGE_TEXT"); e && e[0] == '0')
    return;
  constexpr uintptr_t HUGE = 2u << 20;
  Search s{reinterpret_cast<uintptr_t>(inside)};
  dl_iterate_phdr(FindSegment, &s);
  const uintptr_t begin = (s.begin + HUGE - 1) & ~(HUGE - 1);
  const uintptr_t end = s.end & ~(HUGE - 1);
  if (s.begin == 0 || end <= begin)
    return;
  const size_t size = end - begin;
  void* raw = mmap(nullptr, size + HUGE, PROT_READ | PROT_WRITE, MAP_PRIVATE | MAP_ANONYMOUS, -1, 0);
  if (raw == MAP_FAILED)
    return;
  const uintptr_t base = reinterpret_cast<uintptr_t>(raw);
  const uintptr_t copy = (base + HUGE - 1) & ~(HUGE - 1);
  if (copy != base)
    munmap(raw, copy - base);
  if (base + HUGE != copy)
    munmap(reinterpret_cast<void*>(copy + size), base + HUGE - copy);
  void* const c = reinterpret_cast<void*>(copy);
  madvise(c, size, MADV_HUGEPAGE);
  std::memcpy(c, reinterpret_cast<const void*>(begin), size);
  if (mprotect(c, size, PROT_READ | PROT_EXEC) != 0 ||
      mremap(c, size, size, MREMAP_MAYMOVE | MREMAP_FIXED, reinterpret_cast<void*>(begin)) ==
          MAP_FAILED)
  {
    munmap(c, size);
    return;
  }
  std::fprintf(stderr, "[staticrecomp] module code in 2 MB pages: %zu MB\n", size >> 20);
}
}
#endif
