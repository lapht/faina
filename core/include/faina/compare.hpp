// SPDX-License-Identifier: GPL-3.0-or-later
#pragma once
// Comparison of two scans (#29): new and missing hosts, opened and closed ports,
// changed services, findings that appeared or went away. No UI: used by the app's
// case log and by `faina-cli compare`.
//
// Hosts are matched carefully because DHCP moves addresses around:
//   1. same address and no contradicting identity (mDNS names, SSDP identity)
//   2. different address, same mDNS name (the address changed)
//   3. different address, same SSDP identity or the same set of open services, when
//      that profile is unique on both sides (a guess: reported as low confidence)
// "Missing" only means "did not answer this time": devices sleep, and a scan that
// stopped early never reached them. Changes that a stopped or partial scan cannot
// prove are marked as such.

#include <cstdint>
#include <map>
#include <optional>
#include <set>
#include <string>
#include <vector>

#include "faina/ipv4.hpp"
#include "faina/message.hpp"
#include "faina/report.hpp"
#include "faina/signatures.hpp"

namespace faina {

// What the comparison needs from a report (schema v1). Built from a Report or from
// its exported JSON, so saved reports and cases can be compared.
struct ScanViewService {
  std::string service, product, version;
  bool operator==(const ScanViewService& o) const {
    return service == o.service && product == o.product && version == o.version;
  }
};

struct ScanViewHost {
  Ipv4 address;
  std::set<std::string> names;     // mDNS names
  std::set<std::string> services;  // mDNS service types
  std::string ssdpServer, ssdpType;
  std::map<std::uint16_t, ScanViewService> ports;  // open ports (service may be empty)
  std::set<std::pair<std::string, std::uint16_t>> findings;  // finding id, port (0: none)
};

struct ScanView {
  std::string command;     // "discover", "scan", ...
  std::string startedAt;   // ISO 8601, empty when the clock was not plausible
  std::string network;     // CIDR when discovery ran
  bool cancelled = false;
  bool portsScanned = false;  // a port scan ran (ports.probed > 0)
  std::size_t portsProbed = 0;
  std::vector<ScanViewHost> hosts;  // sorted by address
};

ScanView scanViewFromReport(const Report& report);
// Parses an exported report (schema faina.report, version 1). Errors:
// error.report_json, error.report_schema, error.report_version{version}.
Result<ScanView> scanViewFromJson(const std::string& json);

enum class MatchBasis {
  AddressAndName,  // same address, a common mDNS name
  Address,         // same address, nothing contradicts it
  Name,            // a common mDNS name on a different address
  Profile,         // same SSDP identity or open services on a different address (a guess)
};
const char* matchBasisId(MatchBasis b);  // "address_and_name", "address", "name", "profile"

struct PortChange {
  std::uint16_t port = 0;
  // Opened: open now, not before. Closed: open before, not now. When the scan that
  // should prove the change was incomplete, `proven` is false ("not seen").
  bool proven = true;
};

struct ServiceChange {
  std::uint16_t port = 0;
  ScanViewService before, after;
};

struct HostDiff {
  std::size_t before = 0, after = 0;  // indexes in ScanView::hosts
  MatchBasis basis = MatchBasis::Address;
  Confidence confidence = Confidence::Medium;
  bool addressChanged = false;
  std::vector<PortChange> opened, closed;
  std::vector<ServiceChange> changed;
  std::vector<std::pair<std::string, std::uint16_t>> findingsNew, findingsGone;
  bool unchanged() const {
    return !addressChanged && opened.empty() && closed.empty() && changed.empty() && findingsNew.empty() &&
           findingsGone.empty();
  }
};

struct ScanDiff {
  std::vector<HostDiff> matched;
  std::vector<std::size_t> added;    // hosts only in `after` (indexes in after.hosts)
  std::vector<std::size_t> missing;  // hosts only in `before`: did not answer this time
  // False when `after` stopped early: missing hosts and closed ports are "not seen".
  bool afterComplete = true;
  // False when `before` stopped early: new hosts and opened ports may have been there.
  bool beforeComplete = true;
  bool portsCompared = true;  // both reports include a port scan
  std::vector<Message> notes;  // note.compare_* ids
  std::size_t uncertainMatches() const;
  bool empty() const;  // nothing changed at all
};

ScanDiff compareScans(const ScanView& before, const ScanView& after);

// JSON (ordered keys) for faina-cli and case exports.
std::string scanDiffJson(const ScanView& before, const ScanView& after, const ScanDiff& diff);

}  // namespace faina
