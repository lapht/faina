// SPDX-License-Identifier: GPL-3.0-or-later
#pragma once
// "What your devices reveal" (#28): follows mDNS service types to their instances and
// reads their SRV and TXT records (RFC 6762, RFC 6763), reads the UPnP descriptions
// that SSDP announcements point to, and sorts what devices say about themselves with
// rules that are data (data/privacy/rules.json), each with its source and uncertainty.
//
// Everything here is visible to devices on the same local network, not to the
// Internet. Values are returned as found (sanitized) for the screen; callers mask them
// before saving (app::maskValue). Descriptions are fetched only from the address that
// announced them.

#include <cstdint>
#include <map>
#include <optional>
#include <set>
#include <string>
#include <vector>

#include "faina/discovery.hpp"
#include "faina/message.hpp"
#include "faina/upnp.hpp"

namespace faina {

struct PrivacyRule {
  std::string id;
  std::string where;  // "instance", "host", "service", "txt", "xml", "header"
  std::vector<std::string> keys;  // lowercase; empty: any key
  std::string value;  // "", "owner", "mac"
  std::string category;     // personal_name, model_firmware, unique_id, internal_path, services
  std::string uncertainty;  // low, medium, high
  std::string source;
  std::string note;
};

const std::vector<std::string>& privacyCategories();
// Errors: error.privacy_rules{reason}.
Result<std::vector<PrivacyRule>> parsePrivacyRules(const std::string& json);
Result<std::vector<PrivacyRule>> loadPrivacyRules(const std::string& path);

// Value tests named by the rules.
bool looksLikeOwnerName(const std::string& s);  // "Anna's iPhone", "iPhone di Anna", "Annas-MacBook"
bool looksLikeMac(const std::string& s);        // 00:11:22:33:44:55, 00-11-..., 001122334455

// One thing a device said about itself.
struct Observed {
  std::string where;    // as in PrivacyRule
  std::string key;      // TXT key, XML element, header name; "" for names and types
  std::string value;    // sanitized
  std::string context;  // the service instance or description it came from (sanitized)
};

struct Revealed {
  Observed item;
  std::string category, ruleId, uncertainty;
};

std::vector<Revealed> classifyObserved(const std::vector<PrivacyRule>& rules, const std::vector<Observed>& items);

struct PrivacyDevice {
  Ipv4 address;
  std::string label;  // a host or instance name, sanitized; may be empty
  std::vector<Observed> observed;
  std::vector<Revealed> revealed;
  std::size_t count(const std::string& category) const;
};

struct PrivacyOptions {
  MdnsOptions mdns;
  SsdpOptions ssdp;
  HttpFetchOptions http;
  int listenMs = 1200;              // per mDNS/SSDP question
  std::size_t maxServiceTypes = 24;
  std::size_t maxInstances = 48;
  std::size_t maxDescriptions = 12;
  bool useMdns = true, useSsdp = true;
  std::optional<Cidr> network;      // answers from outside it are ignored
};

struct PrivacyReport {
  std::vector<PrivacyDevice> devices;  // sorted by address
  std::size_t serviceTypes = 0, instances = 0, descriptions = 0;
  std::size_t skippedOtherHost = 0;    // descriptions on another address: not fetched
  bool cancelled = false;
  std::vector<Message> notes;
  std::vector<Finding> findings;
};

PrivacyReport inspectPrivacy(Platform& platform, const std::vector<PrivacyRule>& rules, const PrivacyOptions& options,
                             const CancelToken* cancel = nullptr, const ProgressFn& progress = {});

// Pure helpers, unit-tested without the network.
// mDNS: what the answers say about one host (instances, SRV targets, TXT strings).
void collectMdns(const std::vector<MdnsAnswer>& answers, std::map<std::uint32_t, PrivacyDevice>& devices,
                 std::set<std::string>* instances = nullptr);
// A UPnP description: every device element's interesting fields.
std::vector<Observed> descriptionItems(std::string_view xml, const std::string& context);
std::vector<Finding> privacyFindings(const PrivacyReport& r);

}  // namespace faina
