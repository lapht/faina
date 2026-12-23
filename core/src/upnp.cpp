// SPDX-License-Identifier: GPL-3.0-or-later
#include "faina/upnp.hpp"

#include <algorithm>
#include <set>

#include "faina/findings.hpp"
#include "faina/text.hpp"
#include "faina/tls.hpp"
#include "faina/version.hpp"
#include "sock.hpp"

namespace faina {

namespace {

using detail::Fd;

std::string clean(const std::string& s, std::size_t max = 160) { return sanitizeForDisplay(trim(s), max); }

bool parsePort(std::string_view s, std::uint16_t& out) {
  unsigned long v = 0;
  if (!parseUint(trim(s), 65535, v)) return false;
  out = static_cast<std::uint16_t>(v);
  return true;
}

bool waitFor(int fd, short events, int ms) {
  pollfd p{fd, events, 0};
  return ::poll(&p, 1, ms) > 0;
}

// Removes chunked transfer coding; false when malformed.
bool dechunk(std::string_view in, std::string& out, std::size_t maxBytes) {
  std::size_t i = 0;
  while (i < in.size()) {
    std::size_t eol = in.find("\r\n", i);
    if (eol == std::string_view::npos) return false;
    std::string_view sizeField = in.substr(i, eol - i);
    sizeField = sizeField.substr(0, sizeField.find(';'));
    std::size_t size = 0;
    if (sizeField.empty() || sizeField.size() > 8) return false;
    for (char c : sizeField) {
      int v;
      if (c >= '0' && c <= '9') v = c - '0';
      else if (c >= 'a' && c <= 'f') v = c - 'a' + 10;
      else if (c >= 'A' && c <= 'F') v = c - 'A' + 10;
      else return false;
      size = size * 16 + static_cast<std::size_t>(v);
    }
    i = eol + 2;
    if (size == 0) return true;
    if (i + size > in.size()) {
      out.append(in.substr(i, std::min(maxBytes - std::min(maxBytes, out.size()), in.size() - i)));
      return true;  // cut short by our limit or the peer: keep what arrived
    }
    out.append(in.substr(i, std::min(size, maxBytes - std::min(maxBytes, out.size()))));
    i += size + 2;
  }
  return true;
}

std::string soapBody(const std::string& serviceType, std::size_t index) {
  return "<?xml version=\"1.0\"?>\r\n"
         "<s:Envelope xmlns:s=\"http://schemas.xmlsoap.org/soap/envelope/\" "
         "s:encodingStyle=\"http://schemas.xmlsoap.org/soap/encoding/\"><s:Body>"
         "<u:GetGenericPortMappingEntry xmlns:u=\"" +
         serviceType + "\"><NewPortMappingIndex>" + std::to_string(index) +
         "</NewPortMappingIndex></u:GetGenericPortMappingEntry></s:Body></s:Envelope>\r\n";
}

bool isWanService(const std::string& type) {
  return startsWithIcase(type, "urn:schemas-upnp-org:service:WANIPConnection:") ||
         startsWithIcase(type, "urn:schemas-upnp-org:service:WANPPPConnection:");
}

}  // namespace

// ---- URLs -------------------------------------------------------------------------------------

std::optional<HttpUrl> parseHttpUrl(const std::string& url) {
  if (url.size() > 512 || !startsWithIcase(url, "http://")) return std::nullopt;
  std::string rest = url.substr(7);
  std::size_t slash = rest.find('/');
  std::string hostPort = rest.substr(0, slash);
  HttpUrl u;
  u.path = slash == std::string::npos ? "/" : rest.substr(slash);
  if (hostPort.find('@') != std::string::npos) return std::nullopt;  // no user info tricks
  std::size_t colon = hostPort.rfind(':');
  std::string host = hostPort.substr(0, colon);
  if (colon != std::string::npos && (!parsePort(hostPort.substr(colon + 1), u.port) || u.port == 0)) return std::nullopt;
  auto a = Ipv4::parse(host);
  if (!a) return std::nullopt;
  u.address = *a;
  for (char c : u.path)
    if (static_cast<unsigned char>(c) <= 0x20 || static_cast<unsigned char>(c) >= 0x7F) return std::nullopt;
  return u;
}

std::optional<HttpUrl> resolveUrl(const HttpUrl& base, const std::string& ref) {
  std::string r = trim(ref);
  if (r.empty()) return std::nullopt;
  if (startsWithIcase(r, "http://")) return parseHttpUrl(r);
  if (r.find("://") != std::string::npos || r.rfind("//", 0) == 0) return std::nullopt;  // other schemes, other hosts
  HttpUrl u = base;
  if (r[0] == '/') {
    u.path = r;
  } else {
    std::string dir = base.path.substr(0, base.path.rfind('/') + 1);
    u.path = (dir.empty() ? "/" : dir) + r;
  }
  for (char c : u.path)
    if (static_cast<unsigned char>(c) <= 0x20 || static_cast<unsigned char>(c) >= 0x7F) return std::nullopt;
  return u;
}

// ---- HTTP -------------------------------------------------------------------------------------

HttpResponse httpRequest(Platform& platform, const HttpUrl& url, const std::string& method, const std::string& extraHeaders,
                         const std::string& body, const HttpFetchOptions& o, const CancelToken* cancel) {
  HttpResponse r;
  int err = 0;
  Fd fd(connectWithTimeout(url.address, url.port, o.connectTimeoutMs, &err));
  if (!fd.valid()) {
    r.error = "error.upnp_connect";
    return r;
  }
  detail::noSigPipe(fd.get());
  std::string host = url.address.str() + (url.port == 80 ? "" : ":" + std::to_string(url.port));
  std::string req = method + " " + url.path + " HTTP/1.1\r\nHost: " + host + "\r\nUser-Agent: Faina/" + std::string(version()) +
                    " UPnP/1.1\r\nConnection: close\r\n" + extraHeaders;
  if (!body.empty() || method == "POST") req += "Content-Length: " + std::to_string(body.size()) + "\r\n";
  req += "\r\n" + body;
  std::uint64_t deadline = platform.monotonicMs() + static_cast<std::uint64_t>(o.totalTimeoutMs);
  auto left = [&] {
    std::uint64_t now = platform.monotonicMs();
    return now >= deadline ? 0 : static_cast<int>(std::min<std::uint64_t>(deadline - now, 100));
  };
  std::size_t off = 0;
  while (off < req.size()) {
    if (isCancelled(cancel) || left() == 0) {
      r.error = isCancelled(cancel) ? "error.cancelled" : "error.timeout";
      return r;
    }
    if (!waitFor(fd.get(), POLLOUT, left())) continue;
    ssize_t n = ::send(fd.get(), req.data() + off, req.size() - off, detail::sendFlags());
    if (n < 0 && detail::wouldBlock(errno)) continue;
    if (n <= 0) {
      r.error = "error.upnp_connect";
      return r;
    }
    off += static_cast<std::size_t>(n);
  }
  std::string raw;
  const std::size_t cap = o.maxBytes + kMaxHttpHeadBytes;
  bool eof = false;
  std::optional<HttpHead> head;
  std::size_t headLen = 0;
  long long contentLength = -1;
  bool chunked = false;
  while (!eof && raw.size() < cap) {
    if (isCancelled(cancel)) {
      r.error = "error.cancelled";
      return r;
    }
    if (left() == 0) break;
    if (!waitFor(fd.get(), POLLIN, left())) continue;
    char buf[4096];
    ssize_t n = ::recv(fd.get(), buf, std::min(sizeof buf, cap - raw.size()), 0);
    if (n < 0 && detail::wouldBlock(errno)) continue;
    if (n <= 0) {
      eof = true;
      break;
    }
    raw.append(buf, static_cast<std::size_t>(n));
    if (!head && httpHeadComplete(raw)) {
      head = parseHttpHead(raw);
      if (!head || !head->complete) break;
      headLen = head->headerBytes;
      if (auto cl = head->get("content-length")) {
        unsigned long v = 0;
        if (parseUint(trim(*cl), 1u << 30, v)) contentLength = static_cast<long long>(v);
      }
      if (auto te = head->get("transfer-encoding")) chunked = toLowerAscii(*te).find("chunked") != std::string::npos;
    }
    if (head && !chunked && contentLength >= 0 && raw.size() >= headLen + static_cast<std::size_t>(contentLength)) break;
    if (head && chunked && raw.find("\r\n0\r\n", headLen > 2 ? headLen - 2 : 0) != std::string::npos) break;
  }
  if (!head) head = parseHttpHead(raw);
  if (!head || !head->complete) {
    r.error = raw.empty() ? "error.timeout" : "error.upnp_http";
    return r;
  }
  r.ok = true;
  r.status = head->status;
  std::string_view bodyRaw = std::string_view(raw).substr(std::min(raw.size(), head->headerBytes));
  if (chunked) {
    if (!dechunk(bodyRaw, r.body, o.maxBytes)) {
      r.ok = false;
      r.error = "error.upnp_http";
    }
  } else {
    if (contentLength >= 0 && bodyRaw.size() > static_cast<std::size_t>(contentLength))
      bodyRaw = bodyRaw.substr(0, static_cast<std::size_t>(contentLength));
    r.body.assign(bodyRaw.substr(0, std::min(bodyRaw.size(), o.maxBytes)));
  }
  r.truncated = raw.size() >= cap || r.body.size() >= o.maxBytes;
  return r;
}

// ---- parsing ----------------------------------------------------------------------------------

Result<UpnpDescription> parseUpnpDescription(std::string_view xml) {
  XmlDocument doc = parseXml(xml);
  if (!doc.ok()) return Result<UpnpDescription>::fail("error.upnp_xml", {{"reason", xmlErrorId(doc.error)}});
  if (doc.root.name != "root") return Result<UpnpDescription>::fail("error.upnp_xml", {{"reason", "not_a_description"}});
  UpnpDescription d;
  if (const XmlNode* dev = doc.root.child("device")) {
    d.friendlyName = clean(dev->childText("friendlyName"));
    std::string m = clean(dev->childText("manufacturer"), 80);
    std::string model = clean(dev->childText("modelName"), 80);
    std::string number = clean(dev->childText("modelNumber"), 40);
    d.model = trim(m + " " + model + (number.empty() ? "" : " " + number));
  }
  std::vector<const XmlNode*> services;
  doc.root.findAll("service", services);
  // Prefer WANIPConnection:2, then :1, then PPP.
  int best = -1;
  for (const XmlNode* s : services) {
    std::string type = trim(s->childText("serviceType"));
    if (!isWanService(type)) continue;
    int rank = startsWithIcase(type, "urn:schemas-upnp-org:service:WANIPConnection:2") ? 3
               : startsWithIcase(type, "urn:schemas-upnp-org:service:WANIPConnection:") ? 2
                                                                                          : 1;
    std::string control = trim(s->childText("controlURL"));
    if (control.empty() || rank <= best) continue;
    best = rank;
    d.hasWanService = true;
    d.serviceType = sanitizeForDisplay(type, 120);
    d.controlUrl = control.substr(0, 512);
  }
  return d;
}

SoapEntry parsePortMappingResponse(std::string_view xml) {
  SoapEntry e;
  XmlDocument doc = parseXml(xml);
  if (!doc.ok()) {
    e.malformed = true;
    return e;
  }
  std::vector<const XmlNode*> found;
  doc.root.findAll("UPnPError", found);
  if (!found.empty()) {
    unsigned long code = 0;
    parseUint(found[0]->childText("errorCode"), 9999, code);
    e.faultCode = static_cast<int>(code);
    if (e.faultCode == 0) e.malformed = true;
    return e;
  }
  found.clear();
  doc.root.findAll("GetGenericPortMappingEntryResponse", found);
  if (found.empty()) {
    e.malformed = true;
    return e;
  }
  const XmlNode& r = *found[0];
  UpnpMapping& m = e.mapping;
  m.remoteHost = clean(r.childText("NewRemoteHost"), 64);
  m.protocol = clean(r.childText("NewProtocol"), 8);
  m.internalClient = clean(r.childText("NewInternalClient"), 64);
  m.description = clean(r.childText("NewPortMappingDescription"), 120);
  std::string enabled = r.childText("NewEnabled");
  m.enabled = !(enabled == "0" || iequals(enabled, "false"));
  unsigned long lease = 0;
  if (parseUint(r.childText("NewLeaseDuration"), 0xFFFFFFFFul, lease)) m.leaseSeconds = static_cast<std::uint32_t>(lease);
  if (!parsePort(r.childText("NewExternalPort"), m.externalPort) || !parsePort(r.childText("NewInternalPort"), m.internalPort)) {
    e.malformed = true;
    return e;
  }
  e.ok = true;
  return e;
}

const char* upnpStatusId(UpnpStatus s) {
  switch (s) {
    case UpnpStatus::NoGateway: return "no_gateway";
    case UpnpStatus::NotSupported: return "not_supported";
    case UpnpStatus::Refused: return "refused";
    case UpnpStatus::Listed: return "listed";
    case UpnpStatus::Failed: break;
  }
  return "failed";
}

std::vector<Finding> upnpFindings(const UpnpReport& r) {
  std::vector<Finding> out;
  if (r.status != UpnpStatus::Listed) return out;
  std::string gw = r.gateway.str();
  out.push_back(makeFinding("upnp_mappings_readable", {{"count", std::to_string(r.mappings.size())}}, gw, r.serviceType));
  static const std::set<std::uint16_t> sensitive = {21, 22, 23, 445, 3389, 5900, 2375, 3306, 5432, 1433, 27017, 6379};
  for (const auto& m : r.mappings) {
    if (!m.enabled) continue;
    Params p{{"protocol", m.protocol},
             {"external", std::to_string(m.externalPort)},
             {"client", m.internalClient},
             {"internal", std::to_string(m.internalPort)},
             {"description", m.description}};
    bool risky = sensitive.count(m.internalPort) != 0;
    out.push_back(makeFinding(risky ? "upnp_mapping_sensitive" : "upnp_mapping", p, gw + ":" + std::to_string(m.externalPort),
                              m.leaseSeconds == 0 ? "permanent" : "lease " + std::to_string(m.leaseSeconds) + " s"));
  }
  return out;
}

// ---- the inspection ---------------------------------------------------------------------------

UpnpReport inspectUpnp(Platform& platform, const UpnpOptions& o, const CancelToken* cancel, const ProgressFn& progress) {
  UpnpReport rep;
  auto done = [&](UpnpStatus s, Message m = {}) {
    rep.status = s;
    rep.detail = std::move(m);
    rep.cancelled = isCancelled(cancel);
    rep.findings = upnpFindings(rep);
    return rep;
  };
  if (progress) progress("phase.upnp_search", 0, 1);
  std::vector<SsdpResponse> answers;
  for (const char* st : {"urn:schemas-upnp-org:device:InternetGatewayDevice:1", "urn:schemas-upnp-org:device:InternetGatewayDevice:2"}) {
    if (isCancelled(cancel)) break;
    answers = ssdpQuery(platform, o.ssdp, st, cancel);
    if (!answers.empty()) break;
  }
  if (progress) progress("phase.upnp_search", 1, 1);
  if (isCancelled(cancel)) return done(UpnpStatus::Failed, {"error.cancelled", {}});

  // One candidate per address, the expected gateway first.
  std::vector<SsdpResponse> candidates;
  std::set<std::uint32_t> seen;
  bool otherHost = false;
  for (const auto& a : answers) {
    if (o.expectedGateway && a.from != *o.expectedGateway) continue;
    if (seen.count(a.from.value)) continue;
    auto url = parseHttpUrl(a.location);
    if (!url) continue;
    if (url->address != a.from) {
      otherHost = true;  // a description elsewhere: never fetched
      continue;
    }
    seen.insert(a.from.value);
    candidates.push_back(a);
  }
  if (candidates.empty()) {
    if (otherHost) return done(UpnpStatus::Failed, {"error.upnp_other_host", {}});
    return done(UpnpStatus::NoGateway, {"note.upnp_no_gateway", {}});
  }

  const SsdpResponse& gw = candidates.front();
  rep.gateway = gw.from;
  rep.location = sanitizeForDisplay(gw.location, 200);
  HttpUrl descUrl = *parseHttpUrl(gw.location);
  HttpResponse desc = httpRequest(platform, descUrl, "GET", "Accept: text/xml\r\n", "", o.http, cancel);
  if (!desc.ok || desc.status != 200) {
    Message m{desc.ok ? "error.upnp_http_status" : desc.error, {{"status", std::to_string(desc.status)}, {"target", gw.from.str()}}};
    return done(UpnpStatus::Failed, m);
  }
  if (desc.truncated) return done(UpnpStatus::Failed, {"error.upnp_xml", {{"reason", "too_large"}}});
  auto parsed = parseUpnpDescription(desc.body);
  if (!parsed) return done(UpnpStatus::Failed, parsed.error());
  rep.friendlyName = parsed->friendlyName;
  rep.model = parsed->model;
  if (!parsed->hasWanService) return done(UpnpStatus::NotSupported, {"note.upnp_no_wan_service", {}});
  rep.serviceType = parsed->serviceType;
  auto control = resolveUrl(descUrl, parsed->controlUrl);
  if (!control || control->address != gw.from) return done(UpnpStatus::Failed, {"error.upnp_other_host", {}});

  std::string headers = "Content-Type: text/xml; charset=\"utf-8\"\r\nSOAPAction: \"" + parsed->serviceType +
                        "#GetGenericPortMappingEntry\"\r\n";
  std::set<std::string> keys;
  std::size_t repeats = 0;
  for (std::size_t i = 0;; ++i) {
    if (isCancelled(cancel)) return done(UpnpStatus::Listed, {"note.cancelled", {}});
    if (i >= o.maxEntries) {
      rep.truncated = true;
      return done(UpnpStatus::Listed, {"note.upnp_truncated", {{"max", std::to_string(o.maxEntries)}}});
    }
    if (progress) progress("phase.upnp_list", i, o.maxEntries);
    HttpResponse r = httpRequest(platform, *control, "POST", headers, soapBody(parsed->serviceType, i), o.http, cancel);
    if (!r.ok) {
      if (i > 0) return done(UpnpStatus::Listed, {"note.upnp_list_interrupted", {{"count", std::to_string(i)}}});
      return done(UpnpStatus::Failed, {r.error, {{"target", gw.from.str()}}});
    }
    SoapEntry e = parsePortMappingResponse(r.body);
    if (r.status == 200 && e.ok) {
      std::string key = e.mapping.protocol + "|" + std::to_string(e.mapping.externalPort) + "|" + e.mapping.remoteHost;
      if (keys.insert(key).second) {
        rep.mappings.push_back(e.mapping);
      } else if (++repeats >= 3) {
        // Some routers answer every index with the same entries: that is the end, not more ports.
        rep.truncated = true;
        return done(UpnpStatus::Listed, {"note.upnp_repeating", {}});
      }
      continue;
    }
    int code = e.faultCode;
    // 713 SpecifiedArrayIndexInvalid is the standard end; some routers use 714 or 402.
    if (code == 713 || code == 714 || code == 402) return done(UpnpStatus::Listed);
    if (code == 606 || r.status == 401 || r.status == 403)
      return done(UpnpStatus::Refused, {"note.upnp_refused", {{"code", std::to_string(code ? code : r.status)}}});
    if (code == 401 || code == 602 || r.status == 404 || r.status == 405 || r.status == 501)
      return done(UpnpStatus::NotSupported, {"note.upnp_no_listing", {{"code", std::to_string(code ? code : r.status)}}});
    if (e.malformed) return done(i > 0 ? UpnpStatus::Listed : UpnpStatus::Failed, {"error.upnp_soap", {{"index", std::to_string(i)}}});
    return done(i > 0 ? UpnpStatus::Listed : UpnpStatus::Failed,
                {"error.upnp_fault", {{"code", std::to_string(code)}, {"status", std::to_string(r.status)}}});
  }
}

}  // namespace faina
