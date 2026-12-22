// SPDX-License-Identifier: GPL-3.0-or-later
// PC side of the app: same UI, data in $FAINA_DATA_DIR or ~/.local/share/faina.
// FAINA_SCAN_TARGET (CIDR) and FAINA_GATEWAY replace the detected network, so the
// app can scan the loopback test servers (tools/app_shots.py).
#include <cstdio>
#include <cstdlib>
#include <fstream>
#include <sstream>

#include "faina/discovery.hpp"
#include "services.hpp"

namespace faina::ui {

namespace {

std::optional<Ipv4> linuxGateway() {
  std::ifstream in("/proc/net/route");
  std::string line;
  std::getline(in, line);  // header
  while (std::getline(in, line)) {
    std::istringstream ss(line);
    std::string iface, dest, gw;
    ss >> iface >> dest >> gw;
    if (dest == "00000000" && gw.size() == 8) {
      unsigned long v = std::strtoul(gw.c_str(), nullptr, 16);  // little-endian hex
      std::uint32_t le = static_cast<std::uint32_t>(v);
      return Ipv4{((le & 0xFF) << 24) | ((le & 0xFF00) << 8) | ((le >> 8) & 0xFF00) | (le >> 24)};
    }
  }
  return std::nullopt;
}

app::DiagResult pcOnly() {
  app::DiagResult r;
  r.status = app::DiagStatus::NotImplemented;
  r.lines.push_back({"diag.line.pc_only", {}});
  return r;
}

class PcServices final : public Services {
 public:
  Platform& platform() override { return posixPlatform(); }

  std::string dataDir() override {
    if (const char* d = std::getenv("FAINA_DATA_DIR")) return d;
    if (const char* x = std::getenv("XDG_DATA_HOME")) return std::string(x) + "/faina";
    if (const char* h = std::getenv("HOME")) return std::string(h) + "/.local/share/faina";
    return "faina-data";
  }

  std::string resourcesDir() override { return BRLS_RESOURCES; }

  std::string systemLocale() override {
    if (const char* l = std::getenv("FAINA_LOCALE")) return l;
    for (const char* v : {"LC_ALL", "LC_MESSAGES", "LANG"})
      if (const char* l = std::getenv(v); l && *l) return l;
    return "en-US";
  }

  NetStatus network() override {
    NetStatus s;
    if (const char* t = std::getenv("FAINA_SCAN_TARGET")) {
      if (auto c = Cidr::parse(t)) {
        s.up = true;
        s.address = c->network;
        s.netmask = c->mask();
        if (const char* g = std::getenv("FAINA_GATEWAY"))
          if (auto gw = Ipv4::parse(g)) s.gateway = *gw;
        return s;
      }
    }
    for (const auto& i : posixPlatform().interfaces()) {
      if (!isLocalScope(classify(i.address)) || classify(i.address) == AddressScope::Loopback) continue;
      s.up = true;
      s.address = i.address;
      s.netmask = i.netmask;
      if (auto g = linuxGateway()) s.gateway = *g;
      return s;
    }
    return s;
  }

  LaunchMode launch() override { return {false, 0, "pc"}; }
  MemoryInfo memory() override { return {}; }
  void setResumeHandler(std::function<void()>) override {}

  app::DiagResult diagRawSockets(app::DiagLog&) override { return pcOnly(); }
  app::DiagResult diagNfc(app::DiagLog&, const CancelToken*) override { return pcOnly(); }
  app::DiagResult diagBluetooth(app::DiagLog&) override { return pcOnly(); }
  app::DiagResult diagUsb(app::DiagLog&) override { return pcOnly(); }
  app::DiagResult diagSystem(app::DiagLog&) override { return pcOnly(); }
  std::string firmwareVersion() override { return "-"; }
  std::string atmosphereVersion() override { return "-"; }
};

}  // namespace

Services& services() {
  static PcServices s;
  return s;
}

}  // namespace faina::ui
