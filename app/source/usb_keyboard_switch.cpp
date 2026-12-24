// SPDX-License-Identifier: GPL-3.0-or-later
// The Switch as a USB keyboard for the USB Studio (#20), behind app::KeyboardDevice.
// The USB code is NXHID's (usb/usb_keyboard.c, MIT, THIRD_PARTY.md), tested first in
// the separate spike build (#16). Called only from the ScriptRunner thread.
#include <switch.h>

#include <chrono>
#include <cstring>
#include <memory>

#include "faina/app/diagnostics.hpp"
#include "faina/app/script_runner.hpp"

extern "C" {
#include "usb/usb_keyboard.h"
}

namespace faina::ui {

namespace {

std::uint64_t nowMs() {
  return static_cast<std::uint64_t>(
      std::chrono::duration_cast<std::chrono::milliseconds>(std::chrono::steady_clock::now().time_since_epoch()).count());
}

class SwitchUsbKeyboard : public app::KeyboardDevice {
 public:
  explicit SwitchUsbKeyboard(bool applet) : applet_(applet) {}
  ~SwitchUsbKeyboard() override { close(); }

  app::UsbStatus open() override {
    if (open_) return status();
    ::Result rc = usb_keyboard_init();
    if (R_FAILED(rc)) {
      bool first = std::strcmp(usb_keyboard_failed_step(), "usbDsInitialize()") == 0;
      st_ = {first ? app::UsbState::Busy : app::UsbState::Error, app::resultCodeHex(rc),
             applet_ ? "studio.usb.detail.applet" : (first ? "studio.usb.detail.busy" : "studio.usb.detail.setup"), -1};
      return st_;
    }
    open_ = true;
    openedAt_ = nowMs();
    st_ = {app::UsbState::Waiting, "", "", -1};
    return st_;
  }

  void close() override {
    if (!open_) return;
    if (usb_keyboard_ready()) {
      const std::uint8_t zero[8] = {0};
      usb_keyboard_write(zero);
    }
    usb_keyboard_exit();  // detaches the keyboard: the host releases every key
    open_ = false;
    st_ = {app::UsbState::Closed, "", "", -1};
  }

  void service() override {
    if (!open_) return;
    ::Result rc = usb_keyboard_tick();
    if (R_FAILED(rc)) {
      // Unplugged or reset by the host: a fresh session for the next one, as NXHID does.
      usb_keyboard_exit();
      open_ = false;
      std::string code = app::resultCodeHex(rc);
      open();
      if (open_) st_.code = code;
      if (open_) st_.detail = "studio.usb.detail.reset";
      return;
    }
    UsbState s = UsbState_Detached;
    usb_keyboard_state(&s);
    if (usb_keyboard_ready()) {
      if (st_.enumerationMs < 0) st_.enumerationMs = static_cast<long>(nowMs() - openedAt_);
      st_.state = app::UsbState::Ready;
      st_.detail.clear();
    } else {
      st_.state = s == UsbState_Suspended ? app::UsbState::Suspended : app::UsbState::Waiting;
    }
  }

  app::UsbStatus status() const override { return st_; }

  bool send(const script::Report& r) override {
    if (!open_) return false;
    return R_SUCCEEDED(usb_keyboard_write(r.data()));
  }

  bool connected() const override { return open_ && usb_keyboard_ready(); }

 private:
  bool applet_ = false, open_ = false;
  std::uint64_t openedAt_ = 0;
  app::UsbStatus st_;
};

}  // namespace

std::unique_ptr<app::KeyboardDevice> makeSwitchUsbKeyboard(bool applet) {
  if (hosversionBefore(5, 0, 0)) return std::make_unique<app::UnavailableDevice>("studio.usb.detail.firmware");
  return std::make_unique<SwitchUsbKeyboard>(applet);
}

}  // namespace faina::ui
