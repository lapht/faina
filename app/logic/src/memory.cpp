// SPDX-License-Identifier: GPL-3.0-or-later
#include "faina/app/memory.hpp"

namespace faina::app {

MemoryVerdict scanMemoryVerdict(const MemoryInfo& m, std::uint64_t minFree) {
  if (!m.heap.known || m.heap.size == 0) return MemoryVerdict::Unknown;
  return m.heap.free() >= minFree ? MemoryVerdict::Enough : MemoryVerdict::Low;
}

}  // namespace faina::app
