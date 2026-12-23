// SPDX-License-Identifier: GPL-3.0-or-later
#include "faina/app/trust_ledger.hpp"

#include <algorithm>
#include <nlohmann/json.hpp>

#include "faina/text.hpp"
#include "faina/version.hpp"

namespace faina::app {

namespace {

using ojson = nlohmann::ordered_json;

std::string str(const ojson& o, const char* key, std::size_t max = 256) {
  auto it = o.find(key);
  return it != o.end() && it->is_string() ? sanitizeForDisplay(it->get<std::string>(), max) : std::string();
}

bool isHex64(const std::string& s) {
  if (s.size() != 64) return false;
  return std::all_of(s.begin(), s.end(), [](char c) { return (c >= '0' && c <= '9') || (c >= 'a' && c <= 'f'); });
}

ojson identityJson(const TrustIdentity& i) {
  return ojson{{"sha256", i.certSha256}, {"spki_sha256", i.spkiSha256}, {"subject", i.subject}, {"issuer", i.issuer},
               {"not_before", i.notBefore}, {"not_after", i.notAfter}, {"self_issued", i.selfIssued},
               {"first_seen", i.firstSeen.empty() ? ojson(nullptr) : ojson(i.firstSeen)},
               {"last_seen", i.lastSeen.empty() ? ojson(nullptr) : ojson(i.lastSeen)}};
}

std::optional<TrustIdentity> identityFrom(const ojson& o) {
  if (!o.is_object()) return std::nullopt;
  TrustIdentity i;
  i.certSha256 = str(o, "sha256", 64);
  i.spkiSha256 = str(o, "spki_sha256", 64);
  if (!isHex64(i.certSha256) || !isHex64(i.spkiSha256)) return std::nullopt;
  i.subject = str(o, "subject");
  i.issuer = str(o, "issuer");
  i.notBefore = str(o, "not_before", 32);
  i.notAfter = str(o, "not_after", 32);
  auto si = o.find("self_issued");
  i.selfIssued = si != o.end() && si->is_boolean() && si->get<bool>();
  i.firstSeen = str(o, "first_seen", 32);
  i.lastSeen = str(o, "last_seen", 32);
  return i;
}

// The known identity a new one is best compared with: same key, else same issuer,
// else the most recently seen.
std::size_t closest(const TrustEntry& e, const TrustIdentity& id) {
  for (std::size_t i = e.known.size(); i-- > 0;)
    if (e.known[i].spkiSha256 == id.spkiSha256) return i;
  for (std::size_t i = e.known.size(); i-- > 0;)
    if (e.known[i].issuer == id.issuer) return i;
  std::size_t best = 0;
  for (std::size_t i = 1; i < e.known.size(); ++i)
    if (e.known[i].lastSeen >= e.known[best].lastSeen) best = i;
  return best;
}

}  // namespace

TrustIdentity TrustIdentity::fromCert(const CertInfo& c, const std::string& at) {
  TrustIdentity i;
  i.certSha256 = c.sha256;
  i.spkiSha256 = c.spkiSha256;
  i.subject = c.subject;
  i.issuer = c.issuer;
  i.notBefore = c.notBefore;
  i.notAfter = c.notAfter;
  i.selfIssued = c.selfIssued;
  i.firstSeen = i.lastSeen = at;
  return i;
}

const char* identityChangeId(IdentityChange c) {
  switch (c) {
    case IdentityChange::None: return "none";
    case IdentityChange::Renewed: return "renewed";
    case IdentityChange::NewKey: return "new_key";
    case IdentityChange::NewIssuer: return "new_issuer";
    case IdentityChange::NowSelfSigned: break;
  }
  return "now_self_signed";
}

const char* identityChangeTone(IdentityChange c) {
  switch (c) {
    case IdentityChange::None:
    case IdentityChange::Renewed:
      return "ok";
    case IdentityChange::NewKey:
      return "info";
    default:
      break;
  }
  return "warning";
}

IdentityChange classifyChange(const TrustIdentity& before, const TrustIdentity& after) {
  if (before.certSha256 == after.certSha256) return IdentityChange::None;
  if (after.selfIssued && !before.selfIssued) return IdentityChange::NowSelfSigned;
  if (before.spkiSha256 == after.spkiSha256) return IdentityChange::Renewed;
  if (before.issuer == after.issuer) return IdentityChange::NewKey;
  return IdentityChange::NewIssuer;
}

std::vector<Params> identityDifferences(const TrustIdentity& a, const TrustIdentity& b) {
  std::vector<Params> out;
  auto add = [&](const char* field, const std::string& x, const std::string& y) {
    if (x != y) out.push_back({{"field", field}, {"before", x}, {"after", y}});
  };
  add("subject", a.subject, b.subject);
  add("issuer", a.issuer, b.issuer);
  add("not_before", a.notBefore, b.notBefore);
  add("not_after", a.notAfter, b.notAfter);
  add("key", a.spkiSha256.substr(0, 16), b.spkiSha256.substr(0, 16));
  add("certificate", a.certSha256.substr(0, 16), b.certSha256.substr(0, 16));
  if (a.selfIssued != b.selfIssued)
    out.push_back({{"field", "self_signed"}, {"before", a.selfIssued ? "yes" : "no"}, {"after", b.selfIssued ? "yes" : "no"}});
  return out;
}

const char* trustStateId(TrustState s) {
  switch (s) {
    case TrustState::Trusted: return "trusted";
    case TrustState::Changed: return "changed";
    case TrustState::ToCheck: break;
  }
  return "to_check";
}

std::string TrustEntry::key() const {
  std::string k = address.str() + ":" + std::to_string(port);
  if (!name.empty()) k += " " + name;
  return k;
}

Observation observe(TrustEntry& e, const CertInfo& leaf, const std::string& at) {
  Observation o;
  e.lastCheck = at;
  e.lastError.clear();
  TrustIdentity id = TrustIdentity::fromCert(leaf, at);
  if (e.known.empty() && !e.pending) {
    o.firstUse = true;
    e.known.push_back(id);
    e.state = TrustState::Trusted;
    return o;
  }
  for (auto& k : e.known)
    if (k.certSha256 == id.certSha256) {
      k.lastSeen = at;
      return o;  // one of the accepted identities (load balancing included)
    }
  if (e.pending && e.pending->certSha256 == id.certSha256) {
    e.pending->lastSeen = at;
    o.change = e.change;
    return o;  // already reported: no second alarm
  }
  std::size_t c = closest(e, id);
  o.change = classifyChange(e.known[c], id);
  o.alarm = true;
  e.pending = id;
  e.change = o.change;
  e.comparedWith = c;
  if (e.state != TrustState::ToCheck) e.state = TrustState::Changed;
  return o;
}

void acceptPending(TrustEntry& e) {
  if (!e.pending) return;
  e.known.push_back(*e.pending);
  if (e.known.size() > kMaxIdentitiesPerEntry) {
    // Forget the identity seen longest ago.
    auto oldest = std::min_element(e.known.begin(), e.known.end() - 1,
                                   [](const TrustIdentity& a, const TrustIdentity& b) { return a.lastSeen < b.lastSeen; });
    e.known.erase(oldest);
  }
  e.pending.reset();
  e.change = IdentityChange::None;
  e.state = TrustState::Trusted;
}

void markForCheck(TrustEntry& e) {
  if (e.pending) e.state = TrustState::ToCheck;
}

TrustEntry* TrustLedger::find(const std::string& key) {
  for (auto& e : entries)
    if (e.key() == key) return &e;
  return nullptr;
}

TrustEntry* TrustLedger::follow(Ipv4 address, std::uint16_t port, const std::string& name) {
  TrustEntry e;
  e.address = address;
  e.port = port;
  e.name = sanitizeForDisplay(trim(name), 253);
  if (TrustEntry* existing = find(e.key())) return existing;
  if (entries.size() >= kMaxTrustEntries) return nullptr;
  entries.push_back(std::move(e));
  return &entries.back();
}

bool TrustLedger::unfollow(const std::string& key) {
  auto it = std::find_if(entries.begin(), entries.end(), [&](const TrustEntry& e) { return e.key() == key; });
  if (it == entries.end()) return false;
  entries.erase(it);
  return true;
}

std::string ledgerToJson(const TrustLedger& l) {
  ojson j;
  j["schema"] = "faina.trust";
  j["schema_version"] = kTrustSchemaVersion;
  j["tool"] = {{"name", "faina"}, {"version", version()}};
  ojson entries = ojson::array();
  for (const auto& e : l.entries) {
    ojson known = ojson::array();
    for (const auto& k : e.known) known.push_back(identityJson(k));
    ojson o{{"address", e.address.str()}, {"port", e.port}, {"name", e.name}, {"known", known}};
    o["pending"] = e.pending ? identityJson(*e.pending) : ojson(nullptr);
    o["change"] = identityChangeId(e.change);
    o["compared_with"] = e.comparedWith;
    o["state"] = trustStateId(e.state);
    o["last_check"] = e.lastCheck.empty() ? ojson(nullptr) : ojson(e.lastCheck);
    o["last_error"] = e.lastError;
    entries.push_back(std::move(o));
  }
  j["entries"] = entries;
  return j.dump(1, ' ', true, ojson::error_handler_t::replace) + "\n";
}

Result<TrustLedger> ledgerFromJson(const std::string& text) {
  using R = Result<TrustLedger>;
  ojson j = ojson::parse(text, nullptr, false);
  if (j.is_discarded() || !j.is_object()) return R::fail("error.trust_json");
  if (str(j, "schema") != "faina.trust") return R::fail("error.trust_invalid", {{"field", "schema"}});
  auto v = j.find("schema_version");
  if (v == j.end() || !v->is_number_integer()) return R::fail("error.trust_invalid", {{"field", "schema_version"}});
  if (v->get<std::int64_t>() > kTrustSchemaVersion)
    return R::fail("error.trust_newer", {{"version", std::to_string(v->get<std::int64_t>())}});
  if (v->get<std::int64_t>() < 1) return R::fail("error.trust_invalid", {{"field", "schema_version"}});
  auto es = j.find("entries");
  if (es == j.end() || !es->is_array() || es->size() > kMaxTrustEntries) return R::fail("error.trust_invalid", {{"field", "entries"}});
  TrustLedger l;
  for (const auto& o : *es) {
    auto bad = [](const char* f) { return R::fail("error.trust_invalid", {{"field", f}}); };
    if (!o.is_object()) return bad("entries");
    TrustEntry e;
    auto a = Ipv4::parse(str(o, "address", 16));
    auto p = o.find("port");
    if (!a || p == o.end() || !p->is_number_unsigned() || p->get<std::uint64_t>() == 0 || p->get<std::uint64_t>() > 65535)
      return bad("entries.address");
    e.address = *a;
    e.port = static_cast<std::uint16_t>(p->get<std::uint64_t>());
    e.name = str(o, "name", 253);
    auto known = o.find("known");
    if (known == o.end() || !known->is_array() || known->size() > kMaxIdentitiesPerEntry) return bad("entries.known");
    for (const auto& k : *known) {
      auto id = identityFrom(k);
      if (!id) return bad("entries.known");
      e.known.push_back(*id);
    }
    auto pend = o.find("pending");
    if (pend != o.end() && !pend->is_null()) {
      auto id = identityFrom(*pend);
      if (!id) return bad("entries.pending");
      e.pending = *id;
    }
    std::string change = str(o, "change", 32);
    for (IdentityChange c : {IdentityChange::None, IdentityChange::Renewed, IdentityChange::NewKey, IdentityChange::NewIssuer,
                             IdentityChange::NowSelfSigned})
      if (change == identityChangeId(c)) e.change = c;
    auto cw = o.find("compared_with");
    if (cw != o.end() && cw->is_number_unsigned() && cw->get<std::uint64_t>() < e.known.size())
      e.comparedWith = static_cast<std::size_t>(cw->get<std::uint64_t>());
    std::string state = str(o, "state", 16);
    for (TrustState s : {TrustState::Trusted, TrustState::Changed, TrustState::ToCheck})
      if (state == trustStateId(s)) e.state = s;
    if (!e.pending) e.state = TrustState::Trusted;
    e.lastCheck = str(o, "last_check", 32);
    e.lastError = str(o, "last_error", 64);
    if (e.known.empty() && !e.pending && !e.lastError.empty()) {
      // A service followed before its first successful check: fine.
    }
    l.entries.push_back(std::move(e));
  }
  return l;
}

std::string ledgerPath(const std::string& dataDir) { return joinPath(joinPath(dataDir, "cases"), "trust-ledger.json"); }

LoadedLedger loadLedger(const std::string& dataDir) {
  LoadedLedger out;
  Message firstError;
  bool newer = false;
  auto text = readWithRecovery(
      ledgerPath(dataDir),
      [&](const std::string& t) {
        if (newer) return false;  // never fall back from a newer file to an older copy
        auto r = ledgerFromJson(t);
        if (!r && firstError.id.empty()) {
          firstError = r.error();
          newer = firstError.id == "error.trust_newer";
        }
        return r.ok();
      },
      &out.from);
  if (text) out.ledger = ledgerFromJson(*text).value();
  else out.error = firstError;
  return out;
}

bool saveLedger(const std::string& dataDir, const TrustLedger& l) {
  return writeFileAtomic(ledgerPath(dataDir), ledgerToJson(l));
}

bool deleteLedger(const std::string& dataDir) {
  removeWithSiblings(ledgerPath(dataDir));
  return !readFile(ledgerPath(dataDir));
}

Observation checkEntry(Platform& platform, TrustEntry& e, const std::string& at, int connectTimeoutMs, int handshakeTimeoutMs) {
  TlsCertOptions o;
  o.connectTimeoutMs = connectTimeoutMs;
  o.handshakeTimeoutMs = handshakeTimeoutMs;
  std::string host = e.name.empty() ? e.address.str() : e.name;
  CertReport r = inspectCertificate(platform, e.address, e.port, host, e.name, o);
  if (!r.handshakeOk || r.chain.empty() || r.chain.front().sha256.empty()) {
    e.lastCheck = at;
    e.lastError = r.error.empty() ? "error.tls_handshake_failed" : r.error;
    return {};
  }
  return observe(e, r.chain.front(), at);
}

}  // namespace faina::app
