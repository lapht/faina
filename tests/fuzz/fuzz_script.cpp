// SPDX-License-Identifier: GPL-3.0-or-later
// USB Script Studio (#17, #18, #19): scripts and layout files are untrusted input (they
// come from the SD card). Parse, compile for both layouts, play in the simulator, and
// check the invariants: no key is left down, every run ends.
#include <cstdlib>
#include <fstream>
#include <sstream>

#include "faina/keyboard_layout.hpp"
#include "faina/script.hpp"
#include "faina/script_engine.hpp"

namespace {
const std::vector<faina::script::Layout>& layouts() {
  static const auto all = faina::script::loadLayouts(std::string(FAINA_SOURCE_DIR) + "/data/layouts");
  return all;
}
}  // namespace

extern "C" int LLVMFuzzerTestOneInput(const unsigned char* data, size_t size) {
  namespace sc = faina::script;
  std::string_view in(reinterpret_cast<const char*>(data), size);
  (void)sc::Layout::parse(in);  // the same bytes as a layout file
  sc::Limits lim;
  lim.maxTotalMs = 20000;  // keep each run short
  auto s = sc::parse(in, lim);
  if (!s.ok() && !s.events.empty()) std::abort();
  for (const auto& l : layouts()) {
    auto p = sc::compile(s, l);
    if (!p.ok() && !p.steps.empty()) std::abort();
    sc::SimulatorOutput sim(l);
    sc::Player pl(p, sim);
    std::uint64_t t = 0;
    pl.start(t);
    while (!pl.ended()) {
      pl.tick(t += 7);
      if (t > 1000000) std::abort();  // every run ends
      if (pl.position() == p.steps.size() / 2 && (size & 1)) pl.stop();
    }
    if (sim.keysDown()) std::abort();
  }
  return 0;
}
