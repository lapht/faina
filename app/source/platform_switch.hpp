// SPDX-License-Identifier: GPL-3.0-or-later
#pragma once
#include "faina/platform.hpp"

namespace faina {

class SwitchPlatform final : public Platform {
 public:
  const char* name() const override;
  IcmpSocket openIcmpSocket() override;
  std::vector<NetInterface> interfaces() override;
  std::int64_t wallClockUnix() override;
  std::uint64_t monotonicMs() override;
  bool randomBytes(std::uint8_t* out, std::size_t len) override;
};

}  // namespace faina
