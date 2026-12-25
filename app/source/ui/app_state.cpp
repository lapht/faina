// SPDX-License-Identifier: GPL-3.0-or-later
#include "ui/app_state.hpp"

namespace faina::ui {

AppContext& ctx() {
  static AppContext c;
  return c;
}

app::Job& job(const std::string& name) {
  auto& j = ctx().jobs[name];
  if (!j) j = std::make_shared<app::Job>();
  return *j;
}

std::string tr(const std::string& key, const Params& params) { return ctx().cat.tr(key, params); }

std::string certificateMissing(const TlsTargetReport& t) {
  if (t.skipped == "limit")
    return tr("app.host.cert_missing.limit", {{"max", std::to_string(ctx().scanConfig.maxWebTargets)}});
  if (!t.certificate) return tr("app.host.cert_missing.cancelled");
  const CertReport& c = *t.certificate;
  if (c.handshakeOk && !c.chain.empty()) return "";
  if (c.handshakeOk) return tr("app.host.cert_missing.no_chain");
  return tr("app.host.cert_missing.failed", {{"error", tr(c.error.empty() ? "error.tls_handshake_failed" : c.error, {{"target", t.target}})},
                                              {"detail", c.errorDetail.empty() ? "-" : c.errorDetail},
                                              {"attempts", std::to_string(t.certificateAttempts)}});
}

app::ScriptRunner& studioRunner() {
  AppContext& c = ctx();
  if (!c.runner) {
    c.usbDevice = c.svc->usbKeyboard();
    // The runner thread stops a run by itself on HOME and on sleep (decision 0030);
    // inFocus only reads the state libnx keeps from the last applet message.
    app::RunnerGuard guard;
    Services* svc = c.svc;
    guard.inFocus = [svc] { return svc->inFocus(); };
    c.runner = std::make_unique<app::ScriptRunner>(*c.usbDevice, std::move(guard));
  }
  return *c.runner;
}

bool persistSettings() { return app::saveSettings(ctx().dataDir, ctx().settings); }
bool persistProgress() { return app::saveProgress(ctx().dataDir, ctx().progress); }

const std::vector<std::string>& uiLocales() {
  static const std::vector<std::string> l = {"en-US", "it"};
  return l;
}

}  // namespace faina::ui
