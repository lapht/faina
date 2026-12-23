// SPDX-License-Identifier: GPL-3.0-or-later
#include "faina/app/guest_test.hpp"

#include <algorithm>
#include <nlohmann/json.hpp>

#include "faina/text.hpp"
#include "faina/version.hpp"

namespace faina::app {

namespace {

using ojson = nlohmann::ordered_json;

std::string str(const ojson& o, const char* k, std::size_t max = 128) {
  auto it = o.find(k);
  return it != o.end() && it->is_string() ? sanitizeForDisplay(it->get<std::string>(), max) : std::string();
}

ojson fpJson(const NetworkFingerprint& f) {
  ojson dns = ojson::array();
  for (const auto& d : f.dns) dns.push_back(d.str());
  return {{"address", f.address.str()}, {"netmask", f.netmask.str()}, {"gateway", f.gateway.str()}, {"dns", dns}};
}

std::optional<NetworkFingerprint> fpFrom(const ojson& o) {
  if (!o.is_object()) return std::nullopt;
  NetworkFingerprint f;
  auto a = Ipv4::parse(str(o, "address", 16)), m = Ipv4::parse(str(o, "netmask", 16)), g = Ipv4::parse(str(o, "gateway", 16));
  if (!a || !m || !g) return std::nullopt;
  f.address = *a;
  f.netmask = *m;
  f.gateway = *g;
  auto d = o.find("dns");
  if (d != o.end() && d->is_array())
    for (const auto& x : *d)
      if (x.is_string() && f.dns.size() < 4)
        if (auto ip = Ipv4::parse(x.get<std::string>())) f.dns.push_back(*ip);
  return f;
}

ojson checksJson(const std::vector<RefCheck>& v) {
  ojson a = ojson::array();
  for (const auto& c : v)
    a.push_back({{"reference", c.reference}, {"outcome", refOutcomeId(c.outcome)}, {"state", c.state}, {"connect_ms", c.connectMs}});
  return a;
}

bool checksFrom(const ojson& o, const char* key, std::size_t refs, std::vector<RefCheck>& out) {
  auto it = o.find(key);
  if (it == o.end()) return true;
  if (!it->is_array() || it->size() > kMaxGuestReferences) return false;
  for (const auto& x : *it) {
    if (!x.is_object()) return false;
    RefCheck c;
    auto r = x.find("reference");
    if (r == x.end() || !r->is_number_unsigned() || r->get<std::size_t>() >= refs) return false;
    c.reference = r->get<std::size_t>();
    std::string oc = str(x, "outcome", 16);
    bool known = false;
    for (RefOutcome v : {RefOutcome::Reachable, RefOutcome::NotReachable, RefOutcome::Error})
      if (oc == refOutcomeId(v)) {
        c.outcome = v;
        known = true;
      }
    if (!known) return false;
    c.state = str(x, "state", 16);
    auto ms = x.find("connect_ms");
    if (ms != x.end() && ms->is_number_unsigned()) c.connectMs = static_cast<std::uint32_t>(std::min<std::uint64_t>(ms->get<std::uint64_t>(), 600000));
    out.push_back(c);
  }
  return true;
}

std::vector<Ipv4> sortedDns(std::vector<Ipv4> v) {
  std::sort(v.begin(), v.end());
  return v;
}

}  // namespace

const char* networkChangeId(NetworkChange c) {
  switch (c) {
    case NetworkChange::NoNetwork: return "no_network";
    case NetworkChange::Same: return "same";
    case NetworkChange::Different: return "different";
    case NetworkChange::Indistinct: break;
  }
  return "indistinct";
}

NetworkChange compareNetworks(const NetworkFingerprint& main, const std::optional<NetworkFingerprint>& now) {
  if (!now || now->address.value == 0) return NetworkChange::NoNetwork;
  bool sameNet = main.network().str() == now->network().str();
  bool sameGw = main.gateway == now->gateway;
  if (!sameNet || !sameGw) return NetworkChange::Different;
  // Same subnet and gateway: the main network with a new address (DHCP), or a guest
  // network built on the same addresses. Other DNS servers hint at the second.
  if (!main.dns.empty() && !now->dns.empty() && sortedDns(main.dns) != sortedDns(now->dns)) return NetworkChange::Indistinct;
  return NetworkChange::Same;
}

const char* refOutcomeId(RefOutcome o) {
  switch (o) {
    case RefOutcome::Reachable: return "reachable";
    case RefOutcome::NotReachable: return "not_reachable";
    case RefOutcome::Error: break;
  }
  return "error";
}

const char* guestPhaseId(GuestPhase p) {
  switch (p) {
    case GuestPhase::Choosing: return "choosing";
    case GuestPhase::WaitingGuest: return "waiting_guest";
    case GuestPhase::Tested: return "tested";
    case GuestPhase::Confirmed: break;
  }
  return "confirmed";
}

const char* guestVerdictId(GuestVerdict v) {
  switch (v) {
    case GuestVerdict::None: return "none";
    case GuestVerdict::NotIsolated: return "not_isolated";
    case GuestVerdict::NotReachable: return "not_reachable";
    case GuestVerdict::Inconclusive: break;
  }
  return "inconclusive";
}

GuestVerdict GuestExperiment::verdict() const {
  if (phase != GuestPhase::Tested && phase != GuestPhase::Confirmed) return GuestVerdict::None;
  bool anyReached = false, anyNotReached = false, anyError = false;
  for (const auto& c : fromGuest) {
    anyReached |= c.outcome == RefOutcome::Reachable;
    anyNotReached |= c.outcome == RefOutcome::NotReachable;
    anyError |= c.outcome == RefOutcome::Error;
  }
  // Unless the network surely changed, an answer may have come from the main network.
  if (guestChange != NetworkChange::Different) return GuestVerdict::Inconclusive;
  // One answer is enough: the guest network can reach the main one.
  if (anyReached) return GuestVerdict::NotIsolated;
  if (!anyNotReached || anyError) return GuestVerdict::Inconclusive;
  if (phase == GuestPhase::Confirmed) {
    // Every reference that did not answer from the guest network must answer from the
    // main one now; otherwise it may simply have been off.
    for (const auto& g : fromGuest) {
      if (g.outcome != RefOutcome::NotReachable) continue;
      bool up = false;
      for (const auto& m : confirmFromMain) up |= m.reference == g.reference && m.outcome == RefOutcome::Reachable;
      if (!up) return GuestVerdict::Inconclusive;
    }
  }
  return GuestVerdict::NotReachable;
}

std::vector<Message> GuestExperiment::reasons() const {
  std::vector<Message> out;
  GuestVerdict v = verdict();
  if (v == GuestVerdict::None) return out;
  if (guestChange == NetworkChange::Indistinct) out.push_back({"note.guest_indistinct", {}});
  if (guestChange == NetworkChange::Same) out.push_back({"note.guest_same_network", {}});
  for (const auto& c : fromGuest)
    if (c.outcome == RefOutcome::Error)
      out.push_back({"note.guest_check_error", {{"reference", references[c.reference].label}}});
  if (phase == GuestPhase::Confirmed) {
    for (const auto& g : fromGuest) {
      if (g.outcome != RefOutcome::NotReachable) continue;
      bool up = false;
      for (const auto& m : confirmFromMain) up |= m.reference == g.reference && m.outcome == RefOutcome::Reachable;
      if (!up) out.push_back({"note.guest_reference_offline", {{"reference", references[g.reference].label}}});
    }
  } else if (v == GuestVerdict::NotReachable) {
    out.push_back({"note.guest_confirm_suggested", {}});
  }
  return out;
}

// ---- JSON ---------------------------------------------------------------------------------

std::string guestToJson(const GuestExperiment& e) {
  ojson j;
  j["schema"] = "faina.guest_test";
  j["schema_version"] = kGuestSchemaVersion;
  j["tool"] = {{"name", "faina"}, {"version", version()}};
  j["phase"] = guestPhaseId(e.phase);
  j["created_at"] = e.createdAt;
  j["main"] = fpJson(e.main);
  ojson refs = ojson::array();
  for (const auto& r : e.references)
    refs.push_back({{"address", r.address.str()}, {"port", r.port}, {"kind", r.kind}, {"label", r.label}});
  j["references"] = refs;
  j["guest"] = e.guest ? fpJson(*e.guest) : ojson(nullptr);
  j["guest_change"] = networkChangeId(e.guestChange);
  j["from_guest"] = checksJson(e.fromGuest);
  j["confirm_from_main"] = checksJson(e.confirmFromMain);
  j["tested_at"] = e.testedAt;
  j["confirmed_at"] = e.confirmedAt;
  return j.dump(1, ' ', true, ojson::error_handler_t::replace) + "\n";
}

Result<GuestExperiment> guestFromJson(const std::string& text) {
  using R = Result<GuestExperiment>;
  auto bad = [](const char* f) { return R::fail("error.guest_invalid", {{"field", f}}); };
  ojson j = ojson::parse(text, nullptr, false);
  if (j.is_discarded() || !j.is_object()) return R::fail("error.guest_json");
  if (str(j, "schema") != "faina.guest_test") return bad("schema");
  auto v = j.find("schema_version");
  if (v == j.end() || !v->is_number_integer()) return bad("schema_version");
  if (v->get<std::int64_t>() > kGuestSchemaVersion) return R::fail("error.guest_newer", {{"version", std::to_string(v->get<std::int64_t>())}});
  if (v->get<std::int64_t>() < 1) return bad("schema_version");
  GuestExperiment e;
  std::string phase = str(j, "phase", 16);
  bool known = false;
  for (GuestPhase p : {GuestPhase::Choosing, GuestPhase::WaitingGuest, GuestPhase::Tested, GuestPhase::Confirmed})
    if (phase == guestPhaseId(p)) {
      e.phase = p;
      known = true;
    }
  if (!known) return bad("phase");
  e.createdAt = str(j, "created_at", 32);
  auto main = j.find("main");
  if (main == j.end()) return bad("main");
  auto mf = fpFrom(*main);
  if (!mf) return bad("main");
  e.main = *mf;
  auto refs = j.find("references");
  if (refs == j.end() || !refs->is_array() || refs->size() > kMaxGuestReferences) return bad("references");
  for (const auto& r : *refs) {
    if (!r.is_object()) return bad("references");
    GuestReference g;
    auto a = Ipv4::parse(str(r, "address", 16));
    auto p = r.find("port");
    if (!a || p == r.end() || !p->is_number_unsigned() || p->get<std::uint64_t>() == 0 || p->get<std::uint64_t>() > 65535)
      return bad("references");
    g.address = *a;
    g.port = static_cast<std::uint16_t>(p->get<std::uint64_t>());
    g.kind = str(r, "kind", 16);
    g.label = str(r, "label", 80);
    e.references.push_back(std::move(g));
  }
  auto g = j.find("guest");
  if (g != j.end() && !g->is_null()) {
    e.guest = fpFrom(*g);
    if (!e.guest) return bad("guest");
  }
  std::string change = str(j, "guest_change", 16);
  for (NetworkChange c : {NetworkChange::NoNetwork, NetworkChange::Same, NetworkChange::Different, NetworkChange::Indistinct})
    if (change == networkChangeId(c)) e.guestChange = c;
  if (!checksFrom(j, "from_guest", e.references.size(), e.fromGuest)) return bad("from_guest");
  if (!checksFrom(j, "confirm_from_main", e.references.size(), e.confirmFromMain)) return bad("confirm_from_main");
  e.testedAt = str(j, "tested_at", 32);
  e.confirmedAt = str(j, "confirmed_at", 32);
  if ((e.phase == GuestPhase::Tested || e.phase == GuestPhase::Confirmed) && (e.fromGuest.empty() || !e.guest)) return bad("from_guest");
  return e;
}

std::string guestPath(const std::string& dataDir) { return joinPath(dataDir, "guest-test.json"); }

LoadedGuest loadGuest(const std::string& dataDir) {
  LoadedGuest out;
  Message firstError;
  bool newer = false, any = false;
  auto text = readWithRecovery(
      guestPath(dataDir),
      [&](const std::string& t) {
        any = true;
        if (newer) return false;
        auto r = guestFromJson(t);
        if (!r && firstError.id.empty()) {
          firstError = r.error();
          newer = firstError.id == "error.guest_newer";
        }
        return r.ok();
      },
      &out.from);
  if (text) out.experiment = guestFromJson(*text).value();
  else if (any) out.error = firstError;
  return out;
}

bool saveGuest(const std::string& dataDir, const GuestExperiment& e) { return writeFileAtomic(guestPath(dataDir), guestToJson(e)); }

bool deleteGuest(const std::string& dataDir) {
  removeWithSiblings(guestPath(dataDir));
  return !readFile(guestPath(dataDir));
}

// ---- checks -------------------------------------------------------------------------------

ProbeFn tcpProbe(Platform& platform) {
  return [&platform](Ipv4 address, std::uint16_t port, int timeoutMs, const CancelToken* cancel) {
    TcpTask t;
    t.address = address;
    t.port = port;
    t.connectTimeoutMs = timeoutMs;
    auto r = runTcpTasks(platform, {t}, EngineOptions{1, 0}, cancel);
    return r.empty() ? TcpOutcome{} : r[0];
  };
}

std::vector<RefCheck> checkReferences(const std::vector<GuestReference>& refs, const ProbeFn& probe, int timeoutMs,
                                      const CancelToken* cancel) {
  std::vector<RefCheck> out;
  for (std::size_t i = 0; i < refs.size(); ++i) {
    RefCheck c;
    c.reference = i;
    if (isCancelled(cancel)) {
      c.state = "cancelled";
      out.push_back(c);
      continue;
    }
    TcpOutcome o = probe(refs[i].address, refs[i].port, timeoutMs, cancel);
    c.state = tcpStateId(o.state);
    c.connectMs = o.connectMs;
    // A refusal is an answer too: the host is reachable, only that port is closed.
    if (o.state == TcpState::Open || o.state == TcpState::Refused) c.outcome = RefOutcome::Reachable;
    else if (o.state == TcpState::Timeout || o.state == TcpState::Unreachable) c.outcome = RefOutcome::NotReachable;
    else c.outcome = RefOutcome::Error;
    out.push_back(c);
  }
  return out;
}

std::string saveReferences(GuestExperiment& e, NetworkSource& net, const std::vector<RefCheck>& checks, const std::string& at) {
  auto now = net.current();
  if (!now) return "note.guest_no_network";
  std::vector<GuestReference> kept;
  for (const auto& c : checks)
    if (c.outcome == RefOutcome::Reachable && c.reference < e.references.size() && kept.size() < kMaxGuestReferences)
      kept.push_back(e.references[c.reference]);
  if (kept.empty()) return "note.guest_no_reference";
  e.references = kept;
  e.main = *now;
  e.phase = GuestPhase::WaitingGuest;
  e.createdAt = at;
  e.guest.reset();
  e.fromGuest.clear();
  e.confirmFromMain.clear();
  return {};
}

std::string recordGuestTest(GuestExperiment& e, NetworkSource& net, bool acceptIndistinct, const ProbeFn& probe, int timeoutMs,
                            const std::string& at, const CancelToken* cancel) {
  if (e.phase == GuestPhase::Choosing) return "note.guest_no_reference";
  auto now = net.current();
  NetworkChange c = compareNetworks(e.main, now);
  if (c == NetworkChange::NoNetwork) return "note.guest_no_network";
  if (c == NetworkChange::Same) return "note.guest_still_main";
  if (c == NetworkChange::Indistinct && !acceptIndistinct) return "note.guest_indistinct";
  auto checks = checkReferences(e.references, probe, timeoutMs, cancel);
  if (isCancelled(cancel)) return "note.cancelled";
  // The network may have changed during the checks (sleep, roaming): do not trust them.
  if (compareNetworks(*now, net.current()) != NetworkChange::Same) return "note.guest_network_moved";
  e.guest = now;
  e.guestChange = c;
  e.fromGuest = checks;
  e.confirmFromMain.clear();
  e.phase = GuestPhase::Tested;
  e.testedAt = at;
  return {};
}

std::string recordConfirmation(GuestExperiment& e, NetworkSource& net, const ProbeFn& probe, int timeoutMs, const std::string& at,
                               const CancelToken* cancel) {
  if (e.phase != GuestPhase::Tested && e.phase != GuestPhase::Confirmed) return "note.guest_not_tested";
  auto now = net.current();
  NetworkChange c = compareNetworks(e.main, now);
  if (c == NetworkChange::NoNetwork) return "note.guest_no_network";
  if (c != NetworkChange::Same) return "note.guest_not_main";
  auto checks = checkReferences(e.references, probe, timeoutMs, cancel);
  if (isCancelled(cancel)) return "note.cancelled";
  if (compareNetworks(*now, net.current()) != NetworkChange::Same) return "note.guest_network_moved";
  e.confirmFromMain = checks;
  e.phase = GuestPhase::Confirmed;
  e.confirmedAt = at;
  return {};
}

}  // namespace faina::app
