// SPDX-License-Identifier: GPL-3.0-or-later
#pragma once
// Trust ledger (#30): the TLS identities of the services the user chose to follow,
// and what changed when one looks different (trust on first use). Saved next to the
// cases as cases/trust-ledger.json (schema faina.trust v1, decision 0025), with the
// same atomic writes and recovery.
//
// A service may show several certificates (load balancing): every identity the user
// accepted is kept, and a certificate already accepted or already reported never
// raises a second alarm. A change is described, never judged: renewals are normal and
// the texts start with the harmless causes. SSH host keys are not followed (0025).

#include <cstdint>
#include <optional>
#include <string>
#include <vector>

#include "faina/app/storage.hpp"
#include "faina/ipv4.hpp"
#include "faina/message.hpp"
#include "faina/tls.hpp"

namespace faina::app {

constexpr int kTrustSchemaVersion = 1;
constexpr std::size_t kMaxTrustEntries = 64;
constexpr std::size_t kMaxIdentitiesPerEntry = 8;

struct TrustIdentity {
  std::string certSha256, spkiSha256;
  std::string subject, issuer;
  std::string notBefore, notAfter;  // ISO 8601
  bool selfIssued = false;
  std::string firstSeen, lastSeen;  // "" when the clock was not plausible
  static TrustIdentity fromCert(const CertInfo& leaf, const std::string& at);
};

// What kind of change, from the most to the least ordinary.
enum class IdentityChange {
  None,
  Renewed,           // new certificate, same key
  NewKey,            // new key, same issuer
  NewIssuer,         // signed by someone else
  NowSelfSigned,     // was signed by an issuer, now signs itself
};
const char* identityChangeId(IdentityChange c);  // "none", "renewed", "new_key", "new_issuer", "now_self_signed"
const char* identityChangeTone(IdentityChange c);  // brand tone: "ok", "info", "warning"

IdentityChange classifyChange(const TrustIdentity& before, const TrustIdentity& after);

// One line per field that differs: {"field": subject|issuer|not_before|not_after|key|certificate|self_signed,
// "before", "after"}.
std::vector<Params> identityDifferences(const TrustIdentity& before, const TrustIdentity& after);

enum class TrustState { Trusted, Changed, ToCheck };
const char* trustStateId(TrustState s);  // "trusted", "changed", "to_check"

struct TrustEntry {
  Ipv4 address;
  std::uint16_t port = 443;
  std::string name;  // host name sent as SNI and checked; empty: the address
  std::vector<TrustIdentity> known;      // accepted identities, oldest first
  std::optional<TrustIdentity> pending;  // the new one, waiting for the user
  IdentityChange change = IdentityChange::None;  // pending versus the closest known one
  std::size_t comparedWith = 0;                  // index in `known` of that one
  TrustState state = TrustState::Trusted;
  std::string lastCheck;
  std::string lastError;  // error id of the last check, "" when it worked
  std::string key() const;  // "a.b.c.d:port" or "a.b.c.d:port name"
};

struct Observation {
  IdentityChange change = IdentityChange::None;
  bool alarm = false;  // a new identity the user has not seen yet
  bool firstUse = false;
};

// Records what a check saw. First use: the identity is trusted as is.
Observation observe(TrustEntry& e, const CertInfo& leaf, const std::string& at);
// The user accepts the pending identity: it joins the known ones.
void acceptPending(TrustEntry& e);
// The user wants to look into it: the state stays visible until accepted.
void markForCheck(TrustEntry& e);

struct TrustLedger {
  std::vector<TrustEntry> entries;
  TrustEntry* find(const std::string& key);
  // Adds a service (or returns the existing one); nullptr when the ledger is full.
  TrustEntry* follow(Ipv4 address, std::uint16_t port, const std::string& name);
  bool unfollow(const std::string& key);
};

std::string ledgerToJson(const TrustLedger& l);
// Errors: error.trust_json, error.trust_invalid{field}, error.trust_newer{version}.
Result<TrustLedger> ledgerFromJson(const std::string& text);

std::string ledgerPath(const std::string& dataDir);  // <data>/cases/trust-ledger.json
struct LoadedLedger {
  TrustLedger ledger;
  Recovered from = Recovered::None;
  Message error;  // set when a file exists but cannot be used (it is left alone)
};
LoadedLedger loadLedger(const std::string& dataDir);
bool saveLedger(const std::string& dataDir, const TrustLedger& l);
bool deleteLedger(const std::string& dataDir);

// Collects the leaf certificate of a followed service and records it. Blocking (TLS
// handshake with timeouts): run it on a worker thread.
Observation checkEntry(Platform& platform, TrustEntry& e, const std::string& at, int connectTimeoutMs = 3000,
                       int handshakeTimeoutMs = 6000);

}  // namespace faina::app
