// SPDX-License-Identifier: GPL-3.0-or-later
// Console side of the app. Builds for Switch; v0.1.0 (alpha.3) was tested on a Switch Lite
// (docs/CONSOLE_TEST.md, #12). Every libnx call here was checked against the headers of
// libnx 4.12.0 (devkitPro image 20260219); see docs/decisions/0019-diagnostics.md.
#include <arpa/inet.h>
#include <netinet/in.h>
#include <sys/socket.h>
#include <switch.h>
#include <unistd.h>

#include <malloc.h>

#include <cerrno>
#include <cstdio>
#include <memory>

#include "faina/app/diagnostics.hpp"
#include "platform_switch.hpp"
#include "services.hpp"

// newlib (libsysbase malloc_vars.c), set by libnx at start-up.
extern "C" char* fake_heap_start;
extern "C" char* fake_heap_end;

namespace faina::ui {

std::unique_ptr<app::KeyboardDevice> makeSwitchUsbKeyboard(bool applet);  // usb_keyboard_switch.cpp

using app::DiagLog;
using app::DiagResult;
using app::DiagStatus;
using app::resultCodeHex;

namespace {

Message line(const std::string& id, Params p = {}) { return {"diag.line." + id, std::move(p)}; }
std::string okOr(::Result rc) { return R_SUCCEEDED(rc) ? "ok" : resultCodeHex(rc); }

// Same numbers as borealis' switch_wrapper.c, which initialises the sockets at start-up.
SocketInitConfig appSocketConfig(bool applet) {
  SocketInitConfig cfg = *socketGetDefaultInitConfig();
  cfg.num_bsd_sessions = applet ? 2 : 12;
  cfg.sb_efficiency = applet ? 1 : 8;
  return cfg;
}

bool isApplet() {
  AppletType at = appletGetAppletType();
  return !(at == AppletType_Application || at == AppletType_SystemApplication);
}

AppletHookCookie g_hookCookie;
std::function<void()> g_onResume;

void appletHookFn(AppletHookType hook, void*) {
  if (hook == AppletHookType_OnResume && g_onResume) g_onResume();
}

class SwitchServices final : public Services {
 public:
  // AppletMessage_Resume (AppletHookType_OnResume) is only sent after
  // appletSetRestartMessageEnabled(true) (ISelfController 14, which applications and library applets both have); neither
  // libnx nor borealis enables it (#75). The scan also watches the clocks, so a failure
  // here is not fatal.
  SwitchServices() {
    appletHook(&g_hookCookie, appletHookFn, nullptr);
    appletSetRestartMessageEnabled(true);
  }
  ~SwitchServices() override { appletUnhook(&g_hookCookie); }

  Platform& platform() override { return platform_; }
  std::string dataDir() override { return "sdmc:/switch/faina"; }
  std::string resourcesDir() override { return "romfs:/"; }

  std::string systemLocale() override {
    // set: is initialised by switch_wrapper.c (setInitialize).
    u64 code = 0;
    if (R_FAILED(setGetSystemLanguage(&code))) return "en-US";
    char buf[9] = {};
    static_assert(sizeof code == 8, "LanguageCode is a packed 8-byte string");
    __builtin_memcpy(buf, &code, sizeof code);
    return buf;
  }

  NetStatus network() override {
    NetStatus s;
    u32 addr = 0, mask = 0, gw = 0, dns1 = 0, dns2 = 0;
    ::Result rc = nifmGetCurrentIpConfigInfo(&addr, &mask, &gw, &dns1, &dns2);
    if (R_FAILED(rc)) {
      s.code = resultCodeHex(rc);
      return s;
    }
    if (addr == 0) return s;
    s.up = true;
    s.address = Ipv4{ntohl(addr)};  // nifm returns in_addr.s_addr values
    s.netmask = Ipv4{ntohl(mask)};
    s.gateway = Ipv4{ntohl(gw)};
    // The resolvers the network assigned (libnx nifm.h: struct in_addr values, #27).
    for (u32 d : {dns1, dns2})
      if (d != 0) s.dns.push_back(Endpoint{Ipv4{ntohl(d)}, 53});
    if (!s.dns.empty()) s.dnsSource = "nifm";
    return s;
  }

  LaunchMode launch() override {
    bool applet = isApplet();
    return {applet, applet ? 2 : 12, applet ? "applet" : "application"};
  }

  // Process numbers for the record; the heap for decisions (faina/app/memory.hpp, #63).
  // libnx's __libnx_initheap sets newlib's fake_heap_start/end to the heap it got from
  // svcSetHeapSize, or to hbloader's override (envGetHeapOverrideAddr/Size) in both
  // application and applet mode; sbrk hands out memory between the two. mallinfo() is
  // newlib's (malloc.h): uordblks = bytes in use.
  MemoryInfo memory() override {
    MemoryInfo m;
    u64 total = 0, used = 0;
    if (R_SUCCEEDED(svcGetInfo(&total, InfoType_TotalMemorySize, CUR_PROCESS_HANDLE, 0)) &&
        R_SUCCEEDED(svcGetInfo(&used, InfoType_UsedMemorySize, CUR_PROCESS_HANDLE, 0))) {
      m.known = true;
      m.total = total;
      m.used = used;
    }
    if (fake_heap_end > fake_heap_start) {
      struct mallinfo mi = mallinfo();
      m.heap.known = true;
      m.heap.size = static_cast<u64>(fake_heap_end - fake_heap_start);
      m.heap.allocated = static_cast<u64>(mi.uordblks);
    }
    return m;
  }

  void setResumeHandler(std::function<void()> fn) override { g_onResume = std::move(fn); }

  // bsd:s: tear down the app's sockets (no scan may be running), reopen them on the
  // system service, try raw sockets, then always go back to bsd:u with the start-up
  // configuration.
  DiagResult diagRawSockets(DiagLog& log) override {
    DiagResult r;
    bool applet = isApplet();
    log.step("raw", "socketExit (bsd:u)");
    socketExit();
    SocketInitConfig sys = appSocketConfig(applet);
    sys.bsd_service_type = BsdServiceType_System;
    log.step("raw", "socketInitialize with bsd:s");
    ::Result rc = socketInitialize(&sys);
    r.lines.push_back(line("raw_service", {{"result", okOr(rc)}}));
    int opened = 0;
    if (R_SUCCEEDED(rc)) {
      for (int proto : {IPPROTO_ICMP, IPPROTO_TCP, IPPROTO_UDP, 255 /* IPPROTO_RAW, not defined by newlib */}) {
        log.step("raw", "socket(AF_INET, SOCK_RAW, " + std::to_string(proto) + ")");
        int fd = ::socket(AF_INET, SOCK_RAW, proto);
        int err = errno;
        r.lines.push_back(line("raw_socket", {{"proto", std::to_string(proto)},
                                              {"result", fd >= 0 ? "ok" : "errno " + std::to_string(err)}}));
        if (fd >= 0) {
          ++opened;
          ::close(fd);
        }
      }
      log.step("raw", "socketExit (bsd:s)");
      socketExit();
    } else {
      r.code = resultCodeHex(rc);
    }
    SocketInitConfig user = appSocketConfig(applet);
    log.step("raw", "socketInitialize with bsd:u (restore)");
    ::Result back = socketInitialize(&user);
    r.lines.push_back(line("raw_restored", {{"result", okOr(back)}}));
    if (R_FAILED(back)) {
      r.status = DiagStatus::Failed;
      r.code = resultCodeHex(back);
    } else if (R_FAILED(rc)) {
      r.status = DiagStatus::Failed;
    } else {
      r.status = opened > 0 ? DiagStatus::Passed : DiagStatus::Inconclusive;
    }
    log.step("raw", "done");
    return r;
  }

  DiagResult diagNfc(DiagLog& log, const CancelToken* cancel) override {
    DiagResult r;
    log.step("nfc", "nfcInitialize(user)");
    ::Result rc = nfcInitialize(NfcServiceType_User);
    if (R_FAILED(rc)) {
      r.status = DiagStatus::Failed;
      r.code = resultCodeHex(rc);
      return r;
    }
    NfcState state = NfcState_NonInitialized;
    nfcGetState(&state);
    r.lines.push_back(line("nfc_state", {{"state", std::to_string(static_cast<int>(state))}}));
    NfcDeviceHandle handles[4];
    s32 total = 0;
    log.step("nfc", "nfcListDevices");
    rc = nfcListDevices(&total, handles, 4);
    r.lines.push_back(line("nfc_devices", {{"count", std::to_string(R_SUCCEEDED(rc) ? total : 0)}}));
    if (R_FAILED(rc) || total <= 0) {
      r.status = DiagStatus::Failed;
      r.code = R_FAILED(rc) ? resultCodeHex(rc) : std::string();
      nfcExit();
      return r;
    }
    Event activate;
    log.step("nfc", "attach activate event and start detection");
    rc = nfcAttachActivateEvent(&handles[0], &activate);
    if (R_SUCCEEDED(rc)) rc = nfcStartDetection(&handles[0], NfcProtocol_All);
    if (R_FAILED(rc)) {
      r.status = DiagStatus::Failed;
      r.code = resultCodeHex(rc);
      nfcExit();
      return r;
    }
    bool found = false;
    for (int i = 0; i < 100 && !isCancelled(cancel); ++i) {  // 10 seconds in 100 ms steps
      if (R_SUCCEEDED(eventWait(&activate, 100'000'000ULL))) {
        found = true;
        break;
      }
    }
    if (found) {
      NfcTagInfo info{};
      log.step("nfc", "nfcGetTagInfo");
      rc = nfcGetTagInfo(&handles[0], &info);
      if (R_SUCCEEDED(rc)) {
        // Type and protocol only: the UID and the content are never kept.
        r.lines.push_back(line("nfc_tag", {{"type", std::to_string(info.tag_type)}, {"protocol", std::to_string(info.protocol)}}));
        r.status = DiagStatus::Passed;
      } else {
        r.status = DiagStatus::Failed;
        r.code = resultCodeHex(rc);
      }
    } else {
      r.lines.push_back(line("nfc_no_tag"));
      r.status = isCancelled(cancel) ? DiagStatus::Cancelled : DiagStatus::Inconclusive;
    }
    r.lines.push_back(line("nfc_ndef"));
    log.step("nfc", "stop detection");
    nfcStopDetection(&handles[0]);
    eventClose(&activate);
    nfcExit();
    return r;
  }

  DiagResult diagBluetooth(DiagLog& log) override {
    DiagResult r;
    log.step("bluetooth", "btmuInitialize");
    ::Result rc = btmuInitialize();
    r.lines.push_back(line("bt_service", {{"result", okOr(rc)}}));
    if (R_SUCCEEDED(rc)) btmuExit();
    r.lines.push_back(line("bt_scan"));
    r.status = DiagStatus::NotImplemented;
    if (R_FAILED(rc)) r.code = resultCodeHex(rc);
    return r;
  }

  DiagResult diagUsb(DiagLog& log) override {
    DiagResult r;
    log.step("usb", "usbHsInitialize");
    ::Result rc = usbHsInitialize();
    r.lines.push_back(line("usb_service", {{"result", okOr(rc)}}));
    if (R_FAILED(rc)) {
      r.status = DiagStatus::Failed;
      r.code = resultCodeHex(rc);
      return r;
    }
    UsbHsInterfaceFilter filter{};  // no flags: every interface
    auto ifaces = std::make_unique<UsbHsInterface[]>(8);
    s32 total = 0;
    log.step("usb", "usbHsQueryAllInterfaces");
    rc = usbHsQueryAllInterfaces(&filter, ifaces.get(), sizeof(UsbHsInterface) * 8, &total);
    usbHsExit();
    if (R_FAILED(rc)) {
      r.status = DiagStatus::Failed;
      r.code = resultCodeHex(rc);
      return r;
    }
    r.lines.push_back(line("usb_devices", {{"count", std::to_string(total)}}));
    r.status = DiagStatus::Passed;
    return r;
  }

  DiagResult diagSystem(DiagLog& log) override {
    DiagResult r;
    log.step("system", "firmware, Atmosphère, memory");
    r.lines.push_back(line("firmware", {{"version", firmwareVersion()}}));
    r.lines.push_back(line("atmosphere", {{"version", atmosphereVersion()}}));
    LaunchMode lm = launch();
    r.lines.push_back(line("launch", {{"mode", lm.id}, {"sessions", std::to_string(lm.bsdSessions)}}));
    MemoryInfo m = memory();
    if (m.known)
      r.lines.push_back(line("memory", {{"used", std::to_string(m.used >> 20)}, {"total", std::to_string(m.total >> 20)}}));
    if (m.heap.known)
      r.lines.push_back(line("heap", {{"free", std::to_string(m.heap.free() >> 20)},
                                      {"size", std::to_string(m.heap.size >> 20)},
                                      {"allocated", std::to_string(m.heap.allocated >> 20)},
                                      {"need", std::to_string(app::kScanMinFreeHeap >> 20)}}));
    else
      r.lines.push_back(line("heap_unknown"));
    r.status = DiagStatus::Passed;
    return r;
  }

  std::string firmwareVersion() override {
    SetSysFirmwareVersion fw{};
    if (R_FAILED(setsysGetFirmwareVersion(&fw))) return "?";
    return std::to_string(fw.major) + "." + std::to_string(fw.minor) + "." + std::to_string(fw.micro);
  }

  // Exosphère's config item 65000 (ExosphereApiVersion): major << 56 | minor << 48 |
  // micro << 40 (Atmosphère, exosphere/program/source/smc/secmon_smc_info.cpp).
  std::string atmosphereVersion() override {
    if (R_FAILED(splInitialize())) return "?";
    u64 v = 0;
    ::Result rc = splGetConfig(static_cast<SplConfigItem>(65000), &v);
    splExit();
    if (R_FAILED(rc)) return "?";
    return std::to_string((v >> 56) & 0xFF) + "." + std::to_string((v >> 48) & 0xFF) + "." + std::to_string((v >> 40) & 0xFF);
  }
  std::unique_ptr<app::KeyboardDevice> usbKeyboard() override { return makeSwitchUsbKeyboard(launch().applet); }
  bool inFocus() override { return appletGetFocusState() == AppletFocusState_InFocus; }

 private:
  SwitchPlatform platform_;
};

}  // namespace

Services& services() {
  static SwitchServices s;
  return s;
}

}  // namespace faina::ui
