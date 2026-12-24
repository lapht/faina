// SPDX-License-Identifier: GPL-3.0-or-later
// PC side of the app: same UI, data in $FAINA_DATA_DIR or ~/.local/share/faina.
// FAINA_SCAN_TARGET (CIDR) and FAINA_GATEWAY replace the detected network, so the
// app can scan the loopback test servers (tools/app_shots.py).
#include <algorithm>
#include <cstdio>
#include <cstdlib>
#include <fstream>
#include <sstream>

#include "faina/discovery.hpp"
#include "faina/text.hpp"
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

// Name servers from a resolv.conf (IPv4 only).
std::vector<Endpoint> resolvConf(const char* path) {
  std::vector<Endpoint> out;
  std::FILE* f = std::fopen(path, "r");
  if (!f) return out;
  char line[512];
  while (std::fgets(line, sizeof line, f) && out.size() < 3) {
    std::string l = trim(line);
    if (l.rfind("nameserver", 0) != 0) continue;
    if (auto a = Ipv4::parse(trim(l.substr(10)))) out.push_back(Endpoint{*a, 53});
  }
  std::fclose(f);
  return out;
}

// The system's resolvers. With systemd-resolved, /etc/resolv.conf points at its local
// stub (127.0.0.53): the upstream servers are in /run/systemd/resolve/resolv.conf.
void systemDns(NetStatus& s) {
  if (const char* e = std::getenv("FAINA_DNS")) {  // tests and screenshots: a fake resolver
    std::string v = e;
    auto colon = v.rfind(':');
    unsigned long port = 53;
    auto a = Ipv4::parse(v.substr(0, colon));
    if (a && (colon == std::string::npos || parseUint(v.substr(colon + 1), 65535, port))) {
      s.dns.push_back(Endpoint{*a, static_cast<std::uint16_t>(port)});
      s.dnsSource = "env";
    }
    return;
  }
  auto etc = resolvConf("/etc/resolv.conf");
  bool stub = !etc.empty() && std::all_of(etc.begin(), etc.end(), [](const Endpoint& e) { return e.address.value == 0x7F000035u; });
  if (stub) {
    auto up = resolvConf("/run/systemd/resolve/resolv.conf");
    if (!up.empty()) {
      s.dns = up;
      s.dnsSource = "systemd-resolved";
      return;
    }
  }
  if (!etc.empty()) {
    s.dns = etc;
    s.dnsSource = "resolv.conf";
  }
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
        systemDns(s);
        return s;
      }
    }
    for (const auto& i : posixPlatform().interfaces()) {
      if (!isLocalScope(classify(i.address)) || classify(i.address) == AddressScope::Loopback) continue;
      s.up = true;
      s.address = i.address;
      s.netmask = i.netmask;
      if (auto g = linuxGateway()) s.gateway = *g;
      systemDns(s);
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
  std::unique_ptr<app::KeyboardDevice> usbKeyboard() override {
    return std::make_unique<app::UnavailableDevice>("studio.usb.detail.pc");
  }
  bool inFocus() override { return true; }
};

}  // namespace

Services& services() {
  static PcServices s;
  return s;
}

}  // namespace faina::ui
