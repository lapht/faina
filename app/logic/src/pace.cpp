// SPDX-License-Identifier: GPL-3.0-or-later
#include "faina/app/pace.hpp"

#include <algorithm>

namespace faina::app {

const char* paceId(Pace p) {
  switch (p) {
    case Pace::Gentle:
      return "gentle";
    case Pace::Fast:
      return "fast";
    case Pace::Normal:
      break;
  }
  return "normal";
}

std::optional<Pace> paceFromId(const std::string& id) {
  if (id == "gentle") return Pace::Gentle;
  if (id == "normal") return Pace::Normal;
  if (id == "fast") return Pace::Fast;
  return std::nullopt;
}

PaceOptions paceOptions(Pace p, bool limitedSessions) {
  PaceOptions o;
  switch (p) {
    case Pace::Gentle:
      o.discovery = {8, 15};
      o.ports = {4, 25};
      o.identify = {2, 50};
      o.connectTimeoutMs = 1500;
      break;
    case Pace::Normal:
      o.discovery = {32, 5};
      o.ports = {8, 10};
      o.identify = {4, 20};
      o.connectTimeoutMs = 1200;
      break;
    case Pace::Fast:
      o.discovery = {48, 2};
      o.ports = {16, 5};
      o.identify = {6, 10};
      o.connectTimeoutMs = 1000;
      break;
  }
  if (limitedSessions) {
    o.discovery.maxInFlight = std::min(o.discovery.maxInFlight, 8);
    o.ports.maxInFlight = std::min(o.ports.maxInFlight, 4);
    o.identify.maxInFlight = std::min(o.identify.maxInFlight, 2);
  }
  return o;
}

}  // namespace faina::app
