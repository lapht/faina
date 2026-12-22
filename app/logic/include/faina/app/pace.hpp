// SPDX-License-Identifier: GPL-3.0-or-later
#pragma once
// Scan pace: how many connections at once and how fast new ones start.

#include <optional>
#include <string>

#include "faina/engine.hpp"

namespace faina::app {

enum class Pace { Gentle, Normal, Fast };
const char* paceId(Pace p);  // "gentle", "normal", "fast"
std::optional<Pace> paceFromId(const std::string& id);

struct PaceOptions {
  EngineOptions discovery;  // TCP probes during host discovery
  EngineOptions ports;      // port scan
  EngineOptions identify;   // banners, HTTP, TLS probes
  int connectTimeoutMs = 1200;
};

// `limitedSessions`: the app was started from the album (applet mode): borealis then
// opens 2 BSD sessions with small socket buffers instead of 12 (switch_wrapper.c), so
// fewer sockets are kept open at once. See docs/decisions/0018-app-structure.md.
PaceOptions paceOptions(Pace p, bool limitedSessions);

}  // namespace faina::app
