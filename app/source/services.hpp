// SPDX-License-Identifier: GPL-3.0-or-later
#pragma once
// What differs between the console and PC beyond faina::Platform: where data lives,
// the network as the system sees it, launch mode, memory, sleep events and the
// console-only diagnostics. services_switch.cpp / services_pc.cpp.

#include <cstdint>
#include <functional>
#include <memory>
#include <optional>
#include <string>
#include <vector>

#include "faina/app/diagnostics.hpp"
#include "faina/app/memory.hpp"
#include "faina/app/script_runner.hpp"
#include "faina/discovery.hpp"
#include "faina/platform.hpp"

namespace faina::ui {

struct NetStatus {
  bool up = false;
  Ipv4 address, netmask, gateway;
  std::string code;  // system error when !up and the query itself failed
  // Resolvers the network gives (Switch: nifm; PC: the system configuration). Empty
  // when none is known: never replaced by a public resolver (#27).
  std::vector<Endpoint> dns;
  std::string dnsSource;  // "nifm", "resolv.conf", "systemd-resolved", "env", ""
};

struct LaunchMode {
  bool applet = false;  // started from the album: less memory, 2 BSD sessions
  int bsdSessions = 0;  // as configured at start-up (borealis switch_wrapper.c)
  std::string id;       // "application", "applet", "pc"
};

using app::MemoryInfo;  // faina/app/memory.hpp: process numbers and the heap

class Services {
 public:
  virtual ~Services() = default;
  virtual Platform& platform() = 0;
  virtual std::string dataDir() = 0;       // sdmc:/switch/faina on Switch
  virtual std::string resourcesDir() = 0;  // romfs:/ on Switch
  virtual std::string systemLocale() = 0;  // e.g. "it", "en-US"
  virtual NetStatus network() = 0;
  virtual LaunchMode launch() = 0;
  virtual MemoryInfo memory() = 0;
  // Called on the UI thread when the console resumes from sleep.
  virtual void setResumeHandler(std::function<void()> fn) = 0;

  // Console-only diagnostics (PC: NotImplemented with diag.line.pc_only).
  virtual app::DiagResult diagRawSockets(app::DiagLog& log) = 0;
  virtual app::DiagResult diagNfc(app::DiagLog& log, const CancelToken* cancel) = 0;
  virtual app::DiagResult diagBluetooth(app::DiagLog& log) = 0;
  virtual app::DiagResult diagUsb(app::DiagLog& log) = 0;
  virtual app::DiagResult diagSystem(app::DiagLog& log) = 0;
  virtual std::string firmwareVersion() = 0;
  virtual std::string atmosphereVersion() = 0;
  // USB Studio (#20): the console as a USB keyboard; on PC a device that says it is not
  // available. Opened only when the user asks to connect.
  virtual std::unique_ptr<app::KeyboardDevice> usbKeyboard() = 0;
  // False while HOME or a system screen covers the app: a USB run stops then, because
  // the stop button cannot be pressed (#23).
  virtual bool inFocus() = 0;
};

Services& services();

}  // namespace faina::ui
