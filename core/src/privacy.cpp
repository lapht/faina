// SPDX-License-Identifier: GPL-3.0-or-later
#include "faina/privacy.hpp"

#include <algorithm>
#include <fstream>
#include <nlohmann/json.hpp>
#include <sstream>

#include "faina/findings.hpp"
#include "faina/text.hpp"

namespace faina {

namespace {

const std::string kServicesMeta = "_services._dns-sd._udp.local";

bool isHex(char c) { return (c >= '0' && c <= '9') || (c >= 'a' && c <= 'f') || (c >= 'A' && c <= 'F'); }

bool endsWithIcase(const std::string& s, const std::string& suffix) {
  return s.size() >= suffix.size() && iequals(std::string_view(s).substr(s.size() - suffix.size()), suffix);
}

std::string withoutLocal(const std::string& name) {
  std::string n = name;
  if (!n.empty() && n.back() == '.') n.pop_back();
  if (endsWithIcase(n, ".local")) n.resize(n.size() - 6);
  return n;
}

PrivacyDevice& deviceFor(std::map<std::uint32_t, PrivacyDevice>& m, Ipv4 a) {
  PrivacyDevice& d = m[a.value];
  d.address = a;
  return d;
}

void add(PrivacyDevice& d, Observed o) {
  if (o.value.empty() || d.observed.size() >= 400) return;
  // Host names come from SRV and A records alike: once per name is enough.
  for (const auto& x : d.observed)
    if (x.where == o.where && x.key == o.key && x.value == o.value && (x.context == o.context || o.where == "host")) return;
  d.observed.push_back(std::move(o));
}

const char* const kDeviceWords[] = {"iphone", "ipad",   "macbook", "imac", "mac",  "watch",  "galaxy", "pixel",
                                    "phone",  "laptop", "pc",      "tv",   "echo", "kindle", "android", "notebook",
                                    "printer", "speaker", "nas", "camera"};

bool isDeviceWord(std::string_view w) {
  for (const char* d : kDeviceWords)
    if (w == d) return true;
  return false;
}

std::vector<std::string> words(const std::string& lower) {
  std::vector<std::string> out;
  std::string cur;
  for (char c : lower) {
    if ((c >= 'a' && c <= 'z') || (c >= '0' && c <= '9') || static_cast<unsigned char>(c) >= 0x80 || c == '\'') {
      cur += c;
    } else {
      if (!cur.empty()) out.push_back(cur);
      cur.clear();
    }
  }
  if (!cur.empty()) out.push_back(cur);
  return out;
}

}  // namespace

const std::vector<std::string>& privacyCategories() {
  static const std::vector<std::string> c = {"personal_name", "unique_id", "model_firmware", "internal_path", "services"};
  return c;
}

bool looksLikeOwnerName(const std::string& s) {
  std::string l = toLowerAscii(s);
  // "Anna's iPhone", "Anna’s TV" (U+2019 is E2 80 99 in UTF-8).
  if (l.find("'s ") != std::string::npos || l.find("'s-") != std::string::npos || l.find("\xE2\x80\x99s") != std::string::npos)
    return true;
  auto w = words(l);
  for (std::size_t i = 0; i + 1 < w.size(); ++i) {
    // "Annas-MacBook-Pro": a name ending in s, then a device word.
    if (w[i].size() >= 4 && w[i].back() == 's' && isDeviceWord(w[i + 1]) && !isDeviceWord(w[i])) return true;
    // "iPhone di Anna" (Italian default names).
    if (isDeviceWord(w[i]) && w[i + 1] == "di" && i + 2 < w.size() && w[i + 2].size() >= 2) return true;
  }
  return false;
}

bool looksLikeMac(const std::string& s) {
  std::string t = trim(s);
  if (t.size() == 12) return std::all_of(t.begin(), t.end(), isHex);
  if (t.size() != 17) return false;
  char sep = t[2];
  if (sep != ':' && sep != '-') return false;
  for (std::size_t i = 0; i < t.size(); ++i) {
    if (i % 3 == 2) {
      if (t[i] != sep) return false;
    } else if (!isHex(t[i])) {
      return false;
    }
  }
  return true;
}

Result<std::vector<PrivacyRule>> parsePrivacyRules(const std::string& text) {
  using R = Result<std::vector<PrivacyRule>>;
  auto j = nlohmann::json::parse(text, nullptr, false);
  if (j.is_discarded() || !j.is_object()) return R::fail("error.privacy_rules", {{"reason", "json"}});
  if (!j.contains("schema") || j["schema"] != "faina.privacy_rules" || !j.contains("schema_version") || j["schema_version"] != 1)
    return R::fail("error.privacy_rules", {{"reason", "schema"}});
  if (!j.contains("rules") || !j["rules"].is_array()) return R::fail("error.privacy_rules", {{"reason", "rules"}});
  static const std::set<std::string> wheres = {"instance", "host", "service", "txt", "xml", "header"};
  static const std::set<std::string> uncertain = {"low", "medium", "high"};
  static const std::set<std::string> values = {"", "owner", "mac"};
  std::vector<PrivacyRule> out;
  std::set<std::string> ids;
  for (const auto& r : j["rules"]) {
    auto s = [&](const char* k) { return r.contains(k) && r[k].is_string() ? r[k].get<std::string>() : std::string(); };
    PrivacyRule p;
    if (!r.is_object()) return R::fail("error.privacy_rules", {{"reason", "rule"}});
    p.id = s("id");
    p.where = s("where");
    p.value = s("value");
    p.category = s("category");
    p.uncertainty = s("uncertainty");
    p.source = s("source");
    p.note = s("note");
    if (r.contains("keys")) {
      if (!r["keys"].is_array()) return R::fail("error.privacy_rules", {{"reason", p.id + ": keys"}});
      for (const auto& k : r["keys"]) {
        if (!k.is_string()) return R::fail("error.privacy_rules", {{"reason", p.id + ": keys"}});
        p.keys.push_back(toLowerAscii(k.get<std::string>()));
      }
    }
    bool knownCategory =
        std::find(privacyCategories().begin(), privacyCategories().end(), p.category) != privacyCategories().end();
    if (p.id.empty() || !ids.insert(p.id).second || !wheres.count(p.where) || !uncertain.count(p.uncertainty) ||
        !values.count(p.value) || !knownCategory || p.source.empty())
      return R::fail("error.privacy_rules", {{"reason", p.id.empty() ? std::string("rule") : p.id}});
    out.push_back(std::move(p));
  }
  return out;
}

Result<std::vector<PrivacyRule>> loadPrivacyRules(const std::string& path) {
  std::ifstream in(path, std::ios::binary);
  if (!in) return Result<std::vector<PrivacyRule>>::fail("error.privacy_rules", {{"reason", "missing"}});
  std::stringstream ss;
  ss << in.rdbuf();
  return parsePrivacyRules(ss.str());
}

std::vector<Revealed> classifyObserved(const std::vector<PrivacyRule>& rules, const std::vector<Observed>& items) {
  std::vector<Revealed> out;
  for (const auto& it : items) {
    std::string key = toLowerAscii(it.key);
    for (const auto& r : rules) {
      if (r.where != it.where) continue;
      if (!r.keys.empty() && std::find(r.keys.begin(), r.keys.end(), key) == r.keys.end()) continue;
      if (r.value == "owner" && !looksLikeOwnerName(it.value)) continue;
      if (r.value == "mac" && !looksLikeMac(it.value)) continue;
      out.push_back({it, r.category, r.id, r.uncertainty});
      break;  // the first rule that matches decides
    }
  }
  return out;
}

std::size_t PrivacyDevice::count(const std::string& category) const {
  return static_cast<std::size_t>(
      std::count_if(revealed.begin(), revealed.end(), [&](const Revealed& r) { return r.category == category; }));
}

void collectMdns(const std::vector<MdnsAnswer>& answers, std::map<std::uint32_t, PrivacyDevice>& devices,
                 std::set<std::string>* instances) {
  for (const auto& a : answers) {
    PrivacyDevice& d = deviceFor(devices, a.from);
    for (const auto& r : a.message.records) {
      std::string name = sanitizeForDisplay(r.name, 256);
      if (r.type == 12 && iequals(r.name, kServicesMeta)) {
        add(d, {"service", "", sanitizeForDisplay(withoutLocal(r.target), 128), ""});
      } else if (r.type == 12 && !r.target.empty()) {
        // <instance>.<service type>: the instance label is what the owner sees.
        std::string type = withoutLocal(r.name);
        std::string inst = withoutLocal(r.target);
        std::string label = inst;
        if (endsWithIcase(inst, "." + type)) label = inst.substr(0, inst.size() - type.size() - 1);
        add(d, {"instance", "", sanitizeForDisplay(label, 128), sanitizeForDisplay(r.target, 256)});
        add(d, {"service", "", sanitizeForDisplay(type, 128), ""});
        if (instances && instances->size() < 256) instances->insert(r.target);
      } else if (r.type == 33 && !r.target.empty()) {
        add(d, {"host", "", sanitizeForDisplay(withoutLocal(r.target), 128), name});
      } else if (r.type == 1 && !r.name.empty()) {
        add(d, {"host", "", sanitizeForDisplay(withoutLocal(r.name), 128), ""});
      } else if (r.type == 16) {
        for (const auto& t : r.txt) {
          auto e = parseTxtEntry(t);
          if (!e || !e->hasValue || e->value.empty()) continue;
          add(d, {"txt", sanitizeForDisplay(e->key, 32), sanitizeForDisplay(e->value, 200), name});
        }
      }
    }
  }
}

std::vector<Observed> descriptionItems(std::string_view xml, const std::string& context) {
  std::vector<Observed> out;
  XmlDocument doc = parseXml(xml);
  if (!doc.ok() || doc.root.name != "root") return out;
  std::vector<const XmlNode*> devices;
  doc.root.findAll("device", devices);
  static const char* const fields[] = {"friendlyName", "manufacturer", "modelName", "modelNumber", "modelDescription",
                                       "serialNumber", "UDN", "presentationURL"};
  for (const XmlNode* dev : devices)
    for (const char* f : fields) {
      std::string v = dev->childText(f);
      if (v.empty()) continue;
      Observed o{"xml", toLowerAscii(f), sanitizeForDisplay(v, 200), context};
      bool dup = false;
      for (const auto& x : out) dup |= x.key == o.key && x.value == o.value;
      if (!dup && out.size() < 64) out.push_back(std::move(o));
    }
  return out;
}

std::vector<Finding> privacyFindings(const PrivacyReport& r) {
  std::vector<Finding> out;
  for (const auto& d : r.devices) {
    std::string target = d.address.str();
    if (std::size_t n = d.count("personal_name"))
      out.push_back(makeFinding("privacy_personal_name", {{"count", std::to_string(n)}}, target));
    if (std::size_t n = d.count("unique_id"))
      out.push_back(makeFinding("privacy_unique_id", {{"count", std::to_string(n)}}, target));
  }
  return out;
}

PrivacyReport inspectPrivacy(Platform& platform, const std::vector<PrivacyRule>& rules, const PrivacyOptions& o,
                             const CancelToken* cancel, const ProgressFn& progress) {
  PrivacyReport rep;
  std::map<std::uint32_t, PrivacyDevice> devices;
  MdnsOptions mo = o.mdns;
  mo.listenMs = o.listenMs;
  SsdpOptions so = o.ssdp;
  so.listenMs = std::max(o.listenMs, 1500);  // MX: 1, and some devices answer late

  if (o.useMdns && !isCancelled(cancel)) {
    if (progress) progress("phase.privacy_mdns", 0, 1);
    collectMdns(mdnsQuery(platform, mo, kServicesMeta, 12, cancel), devices);
    std::set<std::string> types;
    for (const auto& kv : devices)
      for (const auto& ob : kv.second.observed)
        if (ob.where == "service" && types.size() < o.maxServiceTypes) types.insert(ob.value + ".local");
    rep.serviceTypes = types.size();
    std::set<std::string> instances;
    std::size_t step = 0, steps = types.size() + 1;
    for (const auto& t : types) {
      if (isCancelled(cancel)) break;
      if (progress) progress("phase.privacy_mdns", ++step, steps);
      collectMdns(mdnsQuery(platform, mo, t, 12, cancel), devices, &instances);
    }
    // Instances whose TXT record did not come with the PTR answer.
    std::size_t asked = 0;
    for (const auto& inst : instances) {
      if (isCancelled(cancel) || asked >= o.maxInstances) break;
      bool haveTxt = false;
      for (const auto& kv : devices)
        for (const auto& ob : kv.second.observed) haveTxt |= ob.where == "txt" && iequals(ob.context, inst);
      if (haveTxt) continue;
      ++asked;
      collectMdns(mdnsQuery(platform, mo, inst, 16, cancel), devices);
    }
    rep.instances = instances.size();
    if (progress) progress("phase.privacy_mdns", steps, steps);
  }

  if (o.useSsdp && !isCancelled(cancel)) {
    if (progress) progress("phase.privacy_ssdp", 0, 1);
    auto answers = ssdpQuery(platform, so, "ssdp:all", cancel);
    std::set<std::string> fetched;
    for (const auto& a : answers) {
      if (isCancelled(cancel)) break;
      PrivacyDevice& d = deviceFor(devices, a.from);
      add(d, {"header", "server", a.server, ""});
      auto url = parseHttpUrl(a.location);
      if (!url) continue;
      if (url->address != a.from) {  // only the device that announced it
        ++rep.skippedOtherHost;
        continue;
      }
      std::string key = a.from.str() + ":" + std::to_string(url->port) + url->path;
      if (fetched.count(key) || fetched.size() >= o.maxDescriptions) continue;
      fetched.insert(key);
      if (progress) progress("phase.privacy_ssdp", fetched.size(), o.maxDescriptions);
      HttpResponse r = httpRequest(platform, *url, "GET", "Accept: text/xml\r\n", "", o.http, cancel);
      if (!r.ok || r.status != 200 || r.truncated) continue;
      for (auto& ob : descriptionItems(r.body, sanitizeForDisplay(url->path, 120))) add(d, std::move(ob));
    }
    rep.descriptions = fetched.size();
  }

  for (auto& kv : devices) {
    PrivacyDevice& d = kv.second;
    if (o.network && !o.network->contains(d.address)) continue;
    d.revealed = classifyObserved(rules, d.observed);
    for (const auto& ob : d.observed)
      if (d.label.empty() && (ob.where == "host" || ob.where == "instance")) d.label = ob.value;
    for (const auto& ob : d.observed)
      if (d.label.empty() && ob.where == "xml" && ob.key == "friendlyname") d.label = ob.value;
    if (!d.observed.empty()) rep.devices.push_back(std::move(d));
  }
  rep.cancelled = isCancelled(cancel);
  if (rep.skippedOtherHost) rep.notes.push_back({"note.privacy_other_host", {{"count", std::to_string(rep.skippedOtherHost)}}});
  rep.findings = privacyFindings(rep);
  return rep;
}

}  // namespace faina
