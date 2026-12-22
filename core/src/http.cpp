// SPDX-License-Identifier: GPL-3.0-or-later
#include "faina/http.hpp"

#include <algorithm>

#include "faina/engine.hpp"
#include "faina/findings.hpp"
#include "faina/text.hpp"
#include "faina/tls.hpp"
#include "faina/version.hpp"

namespace faina {

namespace {

bool hasDigit(const std::string& s) {
  return std::any_of(s.begin(), s.end(), [](char c) { return c >= '0' && c <= '9'; });
}

std::string requestFor(const HttpTarget& t) {
  std::string host = t.host.empty() ? t.address.str() : t.host;
  bool defaultPort = (t.tls && t.port == 443) || (!t.tls && t.port == 80);
  if (!defaultPort) host += ":" + std::to_string(t.port);
  std::string path = t.path.empty() || t.path[0] != '/' ? "/" : t.path;
  // Only printable ASCII goes on the wire.
  for (char& c : path)
    if (static_cast<unsigned char>(c) <= 0x20 || static_cast<unsigned char>(c) >= 0x7F) c = '_';
  return "GET " + path + " HTTP/1.1\r\nHost: " + host + "\r\nUser-Agent: Faina/" + std::string(version()) +
         " (+https://github.com/lapht/faina)\r\nAccept: */*\r\nConnection: close\r\n\r\n";
}

}  // namespace

std::vector<Finding> analyzeHttpHead(const HttpHead& head, const HttpTarget& t) {
  std::vector<Finding> out;
  std::string target = (t.host.empty() ? t.address.str() : t.host) + ":" + std::to_string(t.port);
  bool redirect = head.status >= 300 && head.status < 400;
  auto location = head.get("location");
  bool toHttps = redirect && location && startsWithIcase(*location, "https://");

  if (!t.tls) {
    if (!toHttps) out.push_back(makeFinding("http_no_https_redirect", {{"port", std::to_string(t.port)}}, target,
                                            sanitizeForDisplay(std::to_string(head.status) + " " + head.reason, 120)));
  } else {
    if (!head.get("strict-transport-security")) out.push_back(makeFinding("http_hsts_missing", {}, target));
  }
  // Content headers matter for pages actually served (not for a redirect).
  if (!redirect) {
    auto csp = head.get("content-security-policy");
    if (!csp) out.push_back(makeFinding("http_csp_missing", {}, target));
    auto xcto = head.get("x-content-type-options");
    if (!xcto || !iequals(trim(*xcto), "nosniff")) out.push_back(makeFinding("http_nosniff_missing", {}, target));
    bool frameAncestors = csp && toLowerAscii(*csp).find("frame-ancestors") != std::string::npos;
    if (!head.get("x-frame-options") && !frameAncestors) out.push_back(makeFinding("http_clickjacking_unprotected", {}, target));
    if (!head.get("referrer-policy")) out.push_back(makeFinding("http_referrer_policy_missing", {}, target));
  }
  if (auto server = head.get("server"); server && hasDigit(*server))
    out.push_back(makeFinding("http_server_version", {{"server", sanitizeForDisplay(*server, 120)}}, target));
  for (const char* h : {"x-powered-by", "x-aspnet-version", "x-aspnetmvc-version"}) {
    if (auto v = head.get(h))
      out.push_back(makeFinding("http_powered_by", {{"value", sanitizeForDisplay(*v, 120)}}, target, h));
  }
  if (t.tls) {
    for (const auto& c : head.getAll("set-cookie")) {
      std::string lower = toLowerAscii(c);
      std::string name = sanitizeForDisplay(trim(c.substr(0, c.find('='))), 64);
      std::string missing;
      if (lower.find("secure") == std::string::npos) missing = "Secure";
      if (lower.find("httponly") == std::string::npos) missing += missing.empty() ? "HttpOnly" : ", HttpOnly";
      if (!missing.empty()) out.push_back(makeFinding("http_cookie_insecure", {{"cookie", name}, {"missing", missing}}, target));
      if (out.size() > 64) break;
    }
  }
  return out;
}

HttpReport checkHttp(Platform& platform, const HttpTarget& target, const HttpCheckOptions& options) {
  HttpReport rep;
  std::string request = requestFor(target);
  std::string data;
  if (target.tls) {
    TlsClient client(platform);
    std::string sni = target.host.empty() ? std::string() : target.host;
    std::string err = client.connect(target.address, target.port, sni, options.connectTimeoutMs, options.readTimeoutMs);
    if (!err.empty()) {
      rep.error = err;
      return rep;
    }
    if (!client.writeAll(request, options.readTimeoutMs)) {
      rep.error = "error.send_failed";
      return rep;
    }
    data = client.readUntil([](const std::string& d) { return httpHeadComplete(d); }, options.maxBytes, options.readTimeoutMs);
  } else {
    TcpTask t;
    t.address = target.address;
    t.port = target.port;
    t.payload = request;
    t.maxRead = options.maxBytes;
    t.connectTimeoutMs = options.connectTimeoutMs;
    t.readTimeoutMs = options.readTimeoutMs;
    t.complete = [](const std::string& d) { return httpHeadComplete(d); };
    auto res = runTcpTasks(platform, {t}, EngineOptions{1, 0});
    if (res.empty() || res[0].state != TcpState::Open) {
      rep.error = res.empty() || res[0].state == TcpState::Refused ? "error.connection_refused" : "error.connect_failed";
      return rep;
    }
    data = std::move(res[0].data);
  }
  auto head = parseHttpHead(data);
  if (!head) {
    rep.error = data.empty() ? "error.no_response" : "error.not_http";
    return rep;
  }
  rep.ok = true;
  rep.status = head->status;
  for (const auto& h : head->headers)
    rep.headers.push_back({sanitizeForDisplay(h.name, 64), sanitizeForDisplay(h.value, 256)});
  if (auto loc = head->get("location")) rep.location = sanitizeForDisplay(*loc, 256);
  rep.redirectsToHttps = head->status >= 300 && head->status < 400 && startsWithIcase(rep.location, "https://");
  rep.findings = analyzeHttpHead(*head, target);
  return rep;
}

}  // namespace faina
