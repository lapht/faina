// SPDX-License-Identifier: GPL-3.0-or-later
// Split-horizon DNS check (#27): the network's resolver against one the user chooses.
// A public resolver is asked only after the user confirms, every time.
#include <mutex>

#include "faina/app/case_log.hpp"
#include "faina/dns_check.hpp"
#include "faina/findings.hpp"
#include "faina/text.hpp"
#include "ui/app_state.hpp"
#include "ui/panes.hpp"
#include "ui/screens.hpp"

namespace faina::ui {

namespace {

// Choices for this session (until the app closes).
std::optional<Endpoint> g_manualLocal;
std::optional<Endpoint> g_other;
std::vector<std::string> g_names;
std::optional<DnsCheckReport> g_last;
struct DnsRun {
  std::mutex mu;
  std::optional<DnsCheckReport> report;
};
std::shared_ptr<DnsRun> g_run = std::make_shared<DnsRun>();

std::string endpointText(const Endpoint& e) { return e.address.str() + (e.port == 53 ? "" : ":" + std::to_string(e.port)); }

std::optional<Endpoint> parseEndpoint(const std::string& text) {
  std::string t = trim(text);
  auto colon = t.rfind(':');
  unsigned long port = 53;
  auto a = Ipv4::parse(t.substr(0, colon));
  if (!a || (colon != std::string::npos && (!parseUint(t.substr(colon + 1), 65535, port) || port == 0))) return std::nullopt;
  return Endpoint{*a, static_cast<std::uint16_t>(port)};
}

std::string namesText() {
  std::string s;
  for (const auto& n : g_names) s += (s.empty() ? "" : " ") + n;
  return s;
}

std::string lookupLine(const DnsLookup& l) {
  if (!l.answered) return tr(l.error, {{"target", ""}});
  std::string rc = tr("dns.rcode." + std::to_string(l.rcode == 0 || l.rcode == 2 || l.rcode == 3 || l.rcode == 5 ? l.rcode : 99));
  if (l.addresses.empty()) return rc;
  std::string a;
  for (const auto& x : l.addresses) a += (a.empty() ? "" : ", ") + x.str();
  return rc + "  ·  " + a + "  ·  " + tr("dns.ttl", {{"ttl", std::to_string(l.ttl)}});
}

class DnsScreen;
DnsScreen* g_screen = nullptr;

class DnsScreen : public PaneScreen {
 public:
  DnsScreen() : PaneScreen("web", tr("dns.title")) { g_screen = this; }
  ~DnsScreen() override {
    timer_.stop();
    if (g_screen == this) g_screen = nullptr;
  }
  void startForTour() { start(); }

 protected:
  void build() override {
    buildPanes();
    action(brls::BUTTON_A, "A", tr("app.nav.open"), nullptr);
    action(brls::BUTTON_X, "X", tr("app.nav.stop"), [] { job("dns").cancel(); }, false);
    action(brls::BUTTON_B, "B", tr("app.nav.back"), [this] { back(); });
    timer_.setCallback([this] { poll(); });
    if (job("dns").running()) timer_.start(250);
    rebuild(0);
  }

 private:
  std::optional<Endpoint> localResolver(std::string* source) const {
    if (g_manualLocal) {
      *source = "manual";
      return g_manualLocal;
    }
    NetStatus n = ctx().svc->network();
    *source = n.dnsSource;
    if (n.dns.empty()) return std::nullopt;
    return n.dns.front();
  }

  void rebuild(std::size_t focus) {
    clearList();
    bool running = job("dns").running();
    setHeaderNote(running ? tr("dns.asking") : tr("dns.names_count", {{"count", std::to_string(g_names.size())}}));
    addListNote(tr("dns.plain"), col::muted());
    std::string source;
    auto local = localResolver(&source);
    addRow(local ? "ok" : "warning", tr("dns.local"), local ? endpointText(*local) + (source.empty() ? "" : "  ·  " + tr("dns.source." + source)) : tr("dns.local_none"),
           [this] { setLocal(); }, [this] { showText(tr(g_manualLocal || ctx().svc->network().dns.size() ? "dns.local_about" : "dns.local_none_about")); });
    addRow("compare", tr("dns.other"), g_other ? endpointText(*g_other) : tr("dns.other_none"), [this] { setOther(); },
           [this] { showText(tr("dns.other_about")); });
    addRow("hash", tr("dns.names"), g_names.empty() ? tr("dns.names_none") : namesText(), [this] { setNames(); },
           [this] { showText(tr("dns.names_about")); });
    addRow(running ? "scan-stop" : "scan-start", running ? tr("dns.stop") : tr("dns.start"), tr("dns.start_sub"),
           [this] { job("dns").running() ? job("dns").cancel() : start(); }, [this] { showAbout(); });
    if (g_last) {
      addSection(tr("dns.section.results"));
      for (std::size_t i = 0; i < g_last->names.size(); ++i) {
        const auto& n = g_last->names[i];
        std::string sub = !n.other ? lookupLine(n.local) : (n.differs ? tr("dns.differs") : tr("dns.same"));
        addRow(toneFor(n.name), n.name, sub, nullptr, [this, i] { showName(i); });
      }
      if (g_last->probe)
        addRow(toneFor(g_last->probe->name), tr("dns.probe"), g_last->probe->name, nullptr, [this] { showProbe(); });
      addRow("learn", tr("dns.lesson"), tr("dns.lesson_sub"), [] { pushLesson("dns-split-horizon"); }, [this] { showAbout(); }, 70);
      addRow("report", tr("dns.save_case"), tr("dns.save_case_sub"), [this] { saveToCase(); }, [this] { showText(tr("dns.save_case_about")); },
             70);
    }
    focusRow(focus);
  }

  std::string toneFor(const std::string& name) const {
    std::string tone = "ok";
    for (const auto& f : g_last->findings) {
      if (f.target != name && !(g_last->probe && name == g_last->probe->name && f.id == "dns_nxdomain_rewritten")) continue;
      std::string t = severityTone(f.severity);
      if (t == "warning" || tone == "ok") tone = t;
    }
    return tone;
  }

  void showText(const std::string& t) {
    clearDetail();
    para(t);
  }
  void showAbout() {
    clearDetail();
    detailTitle(tr("dns.about_title"));
    para(tr("dns.about"));
    heading(tr("dns.legit_title"));
    para(tr("dns.legit"), Face::Regular, col::muted());
  }

  void findingsFor(const std::string& target, bool probe) {
    for (const auto& f : g_last->findings) {
      bool mine = probe ? f.id == "dns_nxdomain_rewritten" : f.target == target;
      if (!mine) continue;
      heading(tr("finding." + f.id + ".title", f.params));
      chip(severityTone(f.severity));
      para(tr("finding." + f.id + ".explain", f.params));
      para(tr("finding." + f.id + ".fix", f.params), Face::Regular, col::muted());
    }
  }

  void showName(std::size_t i) {
    const DnsNameResult& n = g_last->names[i];
    clearDetail();
    detailTitle(n.name);
    para(tr(n.kind == NameKind::Internal ? "dns.kind.internal" : "dns.kind.public"), Face::Regular, col::muted());
    heading(tr("dns.answer_from", {{"resolver", endpointText(g_last->local)}}));
    para(lookupLine(n.local));
    for (const auto& c : n.local.cnames) para(tr("dns.cname", {{"name", c}}), Face::Regular, col::muted());
    if (n.other) {
      heading(tr("dns.answer_from", {{"resolver", endpointText(*g_last->other)}}));
      para(lookupLine(*n.other));
      for (const auto& c : n.other->cnames) para(tr("dns.cname", {{"name", c}}), Face::Regular, col::muted());
    }
    findingsFor(n.name, false);
    if (!n.notes.empty()) {
      heading(tr("dns.reasons"));
      for (const auto& m : n.notes) para(tr(m));
    }
  }

  void showProbe() {
    const DnsNameResult& p = *g_last->probe;
    clearDetail();
    detailTitle(tr("dns.probe"));
    para(tr("dns.probe_about", {{"name", p.name}}));
    heading(tr("dns.answer_from", {{"resolver", endpointText(g_last->local)}}));
    para(lookupLine(p.local));
    if (p.other) {
      heading(tr("dns.answer_from", {{"resolver", endpointText(*g_last->other)}}));
      para(lookupLine(*p.other));
    }
    findingsFor(p.name, true);
  }

  void setLocal() {
    if (job("dns").running()) return;
    brls::Application::getImeManager()->openForText(
        [this](std::string text) {
          if (trim(text).empty()) {
            g_manualLocal.reset();
          } else if (auto e = parseEndpoint(text)) {
            g_manualLocal = e;
          } else {
            message(tr("dns.bad_resolver"));
            return;
          }
          rebuild(0);
        },
        tr("dns.local"), tr("dns.resolver_hint"), 21, g_manualLocal ? endpointText(*g_manualLocal) : "");
  }

  void setOther() {
    if (job("dns").running()) return;
    brls::Application::getImeManager()->openForText(
        [this](std::string text) {
          if (trim(text).empty()) {
            g_other.reset();
          } else if (auto e = parseEndpoint(text)) {
            g_other = e;
          } else {
            message(tr("dns.bad_resolver"));
            return;
          }
          rebuild(1);
        },
        tr("dns.other"), tr("dns.resolver_hint"), 21, g_other ? endpointText(*g_other) : "");
  }

  void setNames() {
    if (job("dns").running()) return;
    brls::Application::getImeManager()->openForText(
        [this](std::string text) {
          std::vector<std::string> names;
          std::string cur;
          for (char c : text + " ") {
            if (c == ' ' || c == ',' || c == ';') {
              if (!cur.empty() && names.size() < 8) {
                if (!validDnsName(cur)) {
                  message(tr("dns.bad_name", {{"name", sanitizeForDisplay(cur, 64)}}));
                  return;
                }
                names.push_back(toLowerAscii(cur));
              }
              cur.clear();
            } else {
              cur += c;
            }
          }
          g_names = names;
          rebuild(2);
        },
        tr("dns.names"), tr("dns.names_hint"), 400, namesText());
  }

  void start() {
    std::string source;
    auto local = localResolver(&source);
    if (!local) {
      // Never a public resolver in its place: the user sets the network's one by hand.
      message(tr("dns.local_none_about"));
      return;
    }
    DnsCheckOptions o;
    o.local = *local;
    o.other = g_other;
    o.names = g_names;
    if (g_other && !isLocalScope(classify(g_other->address))) {
      std::string list = g_names.empty() ? tr("dns.only_probe") : namesText();
      confirm(tr("dns.confirm_title"), tr("dns.confirm", {{"resolver", endpointText(*g_other)}, {"names", list}}), tr("dns.confirm_yes"),
              tr("hints.cancel"), [this, o] { run(o); });
      return;
    }
    run(o);
  }

  void run(const DnsCheckOptions& o) {
    Platform& platform = ctx().svc->platform();
    auto r = g_run;
    {
      std::lock_guard<std::mutex> lock(r->mu);
      r->report.reset();
    }
    job("dns").start([r, o, &platform](app::Job& j) {
      DnsCheckReport rep = checkDns(platform, o, &j.token(), [&j](const char*, std::size_t d, std::size_t t) { j.setProgress(d, t); });
      std::lock_guard<std::mutex> lock(r->mu);
      r->report = std::move(rep);
    });
    timer_.start(250);
    rebuild(3);
  }

  void poll() {
    if (job("dns").running()) return;
    timer_.stop();
    {
      std::lock_guard<std::mutex> lock(g_run->mu);
      if (g_run->report) g_last = std::move(g_run->report);
      g_run->report.reset();
    }
    rebuild(4);
  }

  void saveToCase() {
    DnsCheckReport r = *g_last;
    saveInspection(
        "dns",
        [r](bool) {
          auto lookup = [](const DnsLookup& l) {
            app::ojson a = app::ojson::array();
            for (const auto& x : l.addresses) a.push_back(x.str());
            app::ojson o{{"answered", l.answered}, {"rcode", l.rcode}, {"addresses", a}, {"ttl", l.ttl}, {"cnames", l.cnames}};
            if (!l.answered) o["error"] = l.error;
            return o;
          };
          app::ojson names = app::ojson::array();
          for (const auto& n : r.names) {
            app::ojson o{{"name", n.name}, {"kind", n.kind == NameKind::Internal ? "internal" : "public"}, {"local", lookup(n.local)},
                         {"differs", n.differs}};
            if (n.other) o["other"] = lookup(*n.other);
            names.push_back(std::move(o));
          }
          app::ojson data{{"local_resolver", endpointText(r.local)}, {"names", names}};
          if (r.other) data["other_resolver"] = endpointText(*r.other);
          app::ojson findings = app::ojson::array();
          for (const auto& f : r.findings) findings.push_back({{"id", f.id}, {"target", f.target}});
          data["findings"] = findings;
          return data;
        },
        tr("dns.title"));
  }

  brls::RepeatingTimer timer_;
};

}  // namespace

void pushDns() { brls::Application::pushActivity(new DnsScreen()); }

// Screenshots: names to check without the keyboard.
void setDnsTourNames(const std::vector<std::string>& names) { g_names = names; }
void setDnsTourOther(const std::string& endpoint) { g_other = parseEndpoint(endpoint); }
void startDnsTour() {
  if (g_screen) g_screen->startForTour();
}

}  // namespace faina::ui
