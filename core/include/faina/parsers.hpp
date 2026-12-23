// SPDX-License-Identifier: GPL-3.0-or-later
#pragma once
// Parsers for untrusted network data. All of them are bounded, never throw,
// and are covered by fuzz targets in tests/fuzz.

#include <cstddef>
#include <cstdint>
#include <optional>
#include <string>
#include <string_view>
#include <vector>

#include "faina/ipv4.hpp"

namespace faina {

// ---- HTTP/1.x and SSDP response heads ------------------------------------
struct HttpHeader {
  std::string name;   // as received (raw, untrusted)
  std::string value;  // trimmed (raw, untrusted)
};

struct HttpHead {
  bool complete = false;  // the blank line ending the head was seen
  std::string version;    // "HTTP/1.1"
  int status = 0;
  std::string reason;
  std::vector<HttpHeader> headers;
  std::size_t headerBytes = 0;
  // First value of a header (case-insensitive), if present.
  std::optional<std::string> get(std::string_view name) const;
  std::vector<std::string> getAll(std::string_view name) const;
};

constexpr std::size_t kMaxHttpHeaders = 100;
constexpr std::size_t kMaxHttpHeadBytes = 32 * 1024;

// Parses a response status line and headers. Returns nullopt if the data does
// not start with "HTTP/" + digit or the head is malformed.
std::optional<HttpHead> parseHttpHead(std::string_view data);
// True once `data` contains the end of an HTTP head (or exceeds the limit).
bool httpHeadComplete(std::string_view data);

// ---- DNS (mDNS responses and unicast DNS answers) ---------------------------
struct DnsRecord {
  enum class Section { Answer, Authority, Additional };
  Section section = Section::Answer;
  std::string name;
  std::uint16_t type = 0;   // 1=A, 12=PTR, 16=TXT, 33=SRV
  std::uint16_t rclass = 0;
  std::uint32_t ttl = 0;
  std::string target;       // PTR/SRV/CNAME target name
  std::optional<Ipv4> a;    // A record
  std::uint16_t port = 0;   // SRV
  // TXT: the character-strings as received (raw, untrusted), at most kMaxTxtStrings.
  // RFC 6763 section 6 gives them as "key=value" (or "key" alone).
  std::vector<std::string> txt;
};

constexpr std::size_t kMaxTxtStrings = 64;

// Splits a DNS-SD TXT string into key and value (RFC 6763 section 6.3/6.4): the key is
// everything before the first '=', compared case-insensitively; no '=' means a boolean
// attribute with no value. An empty key is invalid (nullopt).
struct TxtEntry {
  std::string key;    // lowercase
  std::string value;  // raw bytes (untrusted)
  bool hasValue = false;
};
std::optional<TxtEntry> parseTxtEntry(std::string_view s);

struct DnsMessage {
  std::uint16_t id = 0;
  std::uint16_t flags = 0;
  std::vector<std::string> questions;
  std::vector<std::uint16_t> questionTypes;  // QTYPE of each question
  bool response() const { return (flags & 0x8000) != 0; }
  bool authoritative() const { return (flags & 0x0400) != 0; }
  bool truncated() const { return (flags & 0x0200) != 0; }
  bool recursionAvailable() const { return (flags & 0x0080) != 0; }
  int rcode() const { return flags & 0x000F; }  // 0 NOERROR, 2 SERVFAIL, 3 NXDOMAIN, 5 REFUSED
  std::vector<DnsRecord> records;  // answers + authority + additional
};

constexpr std::size_t kMaxDnsRecords = 64;

std::optional<DnsMessage> parseDnsMessage(const std::uint8_t* data, std::size_t len);
// Builds a query with the "unicast response" bit set (RFC 6762 section 5.4).
std::string buildMdnsQuery(const std::string& name, std::uint16_t type);
// One query with several questions of the same type (at most 16); "" if a name is invalid.
std::string buildMdnsQuery(const std::vector<std::string>& names, std::uint16_t type);
// A unicast DNS query (RFC 1035) with recursion desired; "" if the name is invalid.
std::string buildDnsQuery(std::uint16_t id, const std::string& name, std::uint16_t type);

// ---- TLS records -----------------------------------------------------------
enum class TlsReplyKind { Incomplete, ServerHello, HelloRetryRequest, Alert, NotTls };

struct TlsReply {
  TlsReplyKind kind = TlsReplyKind::Incomplete;
  std::uint16_t recordVersion = 0;
  std::uint16_t serverVersion = 0;   // legacy_version from ServerHello
  std::uint16_t selectedVersion = 0; // supported_versions extension (TLS 1.3), or serverVersion
  std::uint16_t cipherSuite = 0;
  std::uint8_t alertLevel = 0;
  std::uint8_t alertDescription = 0;
};

constexpr std::size_t kMaxTlsHandshakeBytes = 64 * 1024;

// Parses the first server flight far enough to classify the reply.
TlsReply parseTlsReply(const std::uint8_t* data, std::size_t len);

// ---- XML (UPnP device descriptions and SOAP) -------------------------------
// A small, strict subset: elements, character data, CDATA, comments and processing
// instructions. No DTD at all (a DOCTYPE is refused, so no entity can be declared,
// expanded or fetched), only the five predefined entities and numeric character
// references. Attributes are checked for syntax and dropped. Names keep only their
// local part ("s:Envelope" -> "Envelope"). Bounded in size, depth, nodes and text.
struct XmlNode {
  std::string name;  // local name
  std::string text;  // character data directly inside, decoded (untrusted)
  std::vector<XmlNode> children;
  const XmlNode* child(std::string_view localName) const;
  std::string childText(std::string_view localName) const;  // trimmed, "" if absent
  // Every descendant (depth first) with this local name.
  void findAll(std::string_view localName, std::vector<const XmlNode*>& out) const;
};

struct XmlLimits {
  std::size_t maxBytes = 64 * 1024;
  std::size_t maxDepth = 16;
  std::size_t maxNodes = 2048;
  std::size_t maxTextBytes = 2048;  // per element; longer text is cut
};

enum class XmlError { None, TooLarge, TooDeep, TooManyNodes, Doctype, Entity, Malformed };
const char* xmlErrorId(XmlError e);  // "none", "too_large", "too_deep", "too_many_nodes", "doctype", "entity", "malformed"

struct XmlDocument {
  XmlError error = XmlError::None;
  XmlNode root;
  bool ok() const { return error == XmlError::None; }
};

XmlDocument parseXml(std::string_view data, const XmlLimits& limits = {});

}  // namespace faina
