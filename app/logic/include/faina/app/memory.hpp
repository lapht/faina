// SPDX-License-Identifier: GPL-3.0-or-later
#pragma once
// Is there enough memory to start a scan? On Switch the process-level numbers of
// svcGetInfo (TotalMemorySize / UsedMemorySize) are useless for this: at start-up libnx
// (__libnx_initheap) or hbloader's heap override gives nearly all of the process memory
// to the homebrew heap, so "total - used" is always a few MiB. What matters is the free
// space inside the heap: its size minus the bytes malloc has handed out (#63).

#include <cstdint>

namespace faina::app {

struct HeapInfo {
  bool known = false;
  std::uint64_t size = 0;       // fake_heap_end - fake_heap_start (includes an hbloader override)
  std::uint64_t allocated = 0;  // mallinfo().uordblks
  std::uint64_t free() const { return size > allocated ? size - allocated : 0; }
};

struct MemoryInfo {
  bool known = false;  // process level, svcGetInfo; shown in diagnostics only
  std::uint64_t total = 0, used = 0;
  HeapInfo heap;
};

// A scan (worker thread, engine buffers, signatures, TLS) needs about this much heap.
constexpr std::uint64_t kScanMinFreeHeap = 24ull << 20;

enum class MemoryVerdict { Enough, Low, Unknown };

// Decides on the heap only. Unknown (PC, or the heap could not be measured) does not
// block the scan: the process-level numbers are never used to refuse it.
MemoryVerdict scanMemoryVerdict(const MemoryInfo& m, std::uint64_t minFree = kScanMinFreeHeap);

}  // namespace faina::app
