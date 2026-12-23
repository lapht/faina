// SPDX-License-Identifier: GPL-3.0-or-later
#include "faina/parsers.hpp"

#include <cstring>

#include "faina/text.hpp"

namespace faina {

// ---- HTTP ------------------------------------------------------------------

std::optional<std::string> HttpHead::get(std::string_view name) const {
  for (const auto& h : headers)
    if (iequals(h.name, name)) return h.value;
  return std::nullopt;
}

std::vector<std::string> HttpHead::getAll(std::string_view name) const {
  std::vector<std::string> out;
  for (const auto& h : headers)
    if (iequals(h.name, name)) out.push_back(h.value);
  return out;
}

static std::size_t findHeadEnd(std::string_view d, std::size_t& termLen) {
  std::size_t limit = d.size() < kMaxHttpHeadBytes ? d.size() : kMaxHttpHeadBytes;
  for (std::size_t i = 0; i < limit; ++i) {
    if (d[i] != '\n') continue;
    if (i + 1 < d.size() && d[i + 1] == '\n') {
      termLen = 2;
      return i;
    }
    if (i + 2 < d.size() && d[i + 1] == '\r' && d[i + 2] == '\n') {
      termLen = 3;
      return i;
    }
  }
  return std::string_view::npos;
}

bool httpHeadComplete(std::string_view data) {
  std::size_t t = 0;
  return findHeadEnd(data, t) != std::string_view::npos || data.size() >= kMaxHttpHeadBytes;
}

std::optional<HttpHead> parseHttpHead(std::string_view data) {
  if (data.size() < 12 || data.compare(0, 5, "HTTP/") != 0) return std::nullopt;
  HttpHead head;
  std::size_t termLen = 0;
  std::size_t end = findHeadEnd(data, termLen);
  std::string_view region;
  if (end != std::string_view::npos) {
    head.complete = true;
    region = data.substr(0, end + 1);
    head.headerBytes = end + termLen;
  } else {
    region = data.substr(0, data.size() < kMaxHttpHeadBytes ? data.size() : kMaxHttpHeadBytes);
    head.headerBytes = region.size();
  }
  auto lines = splitLines(region, kMaxHttpHeaders + 1);
  if (lines.empty()) return std::nullopt;

  // Status line: HTTP/x.y SP ddd [SP reason]
  std::string_view sl = lines[0];
  std::size_t sp = sl.find(' ');
  if (sp == std::string_view::npos || sp < 6 || sp > 10) return std::nullopt;
  head.version = std::string(sl.substr(0, sp));
  if (head.version.size() < 6 || head.version[5] < '0' || head.version[5] > '9') return std::nullopt;
  std::string_view rest = sl.substr(sp + 1);
  if (rest.size() < 3) return std::nullopt;
  unsigned long code = 0;
  if (!parseUint(rest.substr(0, 3), 999, code) || code < 100) return std::nullopt;
  if (rest.size() > 3 && rest[3] != ' ') return std::nullopt;
  head.status = static_cast<int>(code);
  if (rest.size() > 4) head.reason = trim(rest.substr(4));

  for (std::size_t i = 1; i < lines.size() && head.headers.size() < kMaxHttpHeaders; ++i) {
    std::string_view l = lines[i];
    if (l.empty()) break;
    if ((l[0] == ' ' || l[0] == '\t') && !head.headers.empty()) {  // obsolete line folding
      head.headers.back().value += " " + trim(l);
      continue;
    }
    std::size_t colon = l.find(':');
    if (colon == std::string_view::npos || colon == 0) continue;
    HttpHeader h;
    h.name = trim(l.substr(0, colon));
    h.value = trim(l.substr(colon + 1));
    if (h.name.empty() || h.name.find(' ') != std::string::npos) continue;
    head.headers.push_back(std::move(h));
  }
  return head;
}

// ---- DNS -------------------------------------------------------------------

namespace {

struct Reader {
  const std::uint8_t* d;
  std::size_t len;
  std::size_t pos = 0;
  bool ok = true;

  bool need(std::size_t n) {
    if (!ok || pos + n > len) ok = false;
    return ok;
  }
  std::uint8_t u8() { return need(1) ? d[pos++] : 0; }
  std::uint16_t u16() {
    if (!need(2)) return 0;
    std::uint16_t v = static_cast<std::uint16_t>((d[pos] << 8) | d[pos + 1]);
    pos += 2;
    return v;
  }
  std::uint32_t u32() {
    std::uint32_t hi = u16();
    return (hi << 16) | u16();
  }
};

// Reads a possibly compressed name starting at `pos`. Compression pointers
// must point strictly backwards, which rules out loops.
bool readName(const std::uint8_t* d, std::size_t len, std::size_t& pos, std::string& out) {
  out.clear();
  std::size_t p = pos;
  bool jumped = false;
  std::size_t limitBefore = p;  // pointers must target an offset < this
  int jumps = 0;
  std::size_t total = 0;
  while (true) {
    if (p >= len) return false;
    std::uint8_t l = d[p];
    if (l == 0) {
      if (!jumped) pos = p + 1;
      return true;
    }
    if ((l & 0xC0) == 0xC0) {
      if (p + 1 >= len) return false;
      std::size_t target = (static_cast<std::size_t>(l & 0x3F) << 8) | d[p + 1];
      if (target >= limitBefore || ++jumps > 32) return false;
      if (!jumped) pos = p + 2;
      jumped = true;
      limitBefore = target;
      p = target;
      continue;
    }
    if ((l & 0xC0) != 0) return false;  // reserved label types
    if (p + 1 + l > len) return false;
    total += l + 1u;
    if (total > 255) return false;
    if (!out.empty()) out += '.';
    out.append(reinterpret_cast<const char*>(d + p + 1), l);
    p += 1u + l;
  }
}

}  // namespace

std::optional<DnsMessage> parseDnsMessage(const std::uint8_t* data, std::size_t len) {
  if (data == nullptr || len < 12 || len > 9000) return std::nullopt;
  Reader r{data, len};
  DnsMessage m;
  m.id = r.u16();
  m.flags = r.u16();
  std::uint16_t qd = r.u16(), an = r.u16(), ns = r.u16(), ar = r.u16();
  if (qd > 32) return std::nullopt;
  for (std::uint16_t i = 0; i < qd; ++i) {
    std::string name;
    if (!readName(data, len, r.pos, name)) return std::nullopt;
    std::uint16_t qtype = r.u16();
    r.u16();
    if (!r.ok) return std::nullopt;
    m.questions.push_back(std::move(name));
    m.questionTypes.push_back(qtype);
  }
  std::size_t count = static_cast<std::size_t>(an) + ns + ar;
  for (std::size_t i = 0; i < count && m.records.size() < kMaxDnsRecords; ++i) {
    DnsRecord rec;
    rec.section = i < an ? DnsRecord::Section::Answer
                         : (i < static_cast<std::size_t>(an) + ns ? DnsRecord::Section::Authority : DnsRecord::Section::Additional);
    if (!readName(data, len, r.pos, rec.name)) return std::nullopt;
    rec.type = r.u16();
    rec.rclass = r.u16();
    rec.ttl = r.u32();
    std::uint16_t rdlen = r.u16();
    if (!r.ok || !r.need(rdlen)) return std::nullopt;
    std::size_t rdStart = r.pos;
    std::size_t rdEnd = rdStart + rdlen;
    if (rec.type == 1 && rdlen == 4) {
      rec.a = Ipv4{(static_cast<std::uint32_t>(data[rdStart]) << 24) | (data[rdStart + 1] << 16) |
                   (data[rdStart + 2] << 8) | data[rdStart + 3]};
    } else if (rec.type == 12 || rec.type == 5) {
      std::size_t p = rdStart;
      if (!readName(data, rdEnd, p, rec.target)) return std::nullopt;
    } else if (rec.type == 33 && rdlen >= 7) {
      rec.port = static_cast<std::uint16_t>((data[rdStart + 4] << 8) | data[rdStart + 5]);
      std::size_t p = rdStart + 6;
      if (!readName(data, rdEnd, p, rec.target)) return std::nullopt;
    } else if (rec.type == 16) {
      // TXT: a sequence of <length><bytes> strings filling the RDATA exactly.
      std::size_t p = rdStart;
      while (p < rdEnd) {
        std::size_t l = data[p++];
        if (p + l > rdEnd) return std::nullopt;
        if (rec.txt.size() < kMaxTxtStrings && l > 0)
          rec.txt.emplace_back(reinterpret_cast<const char*>(data + p), l);
        p += l;
      }
    }
    r.pos = rdEnd;
    m.records.push_back(std::move(rec));
  }
  return m;
}

std::string buildDnsQuery(std::uint16_t id, const std::string& name, std::uint16_t type) {
  std::string q = buildMdnsQuery(name, type);
  if (q.empty()) return q;
  q[0] = static_cast<char>(id >> 8);
  q[1] = static_cast<char>(id & 0xFF);
  q[2] = 0x01;  // RD: recursion desired
  q[q.size() - 2] = 0x00;  // no QU bit: that is for mDNS
  return q;
}

std::optional<TxtEntry> parseTxtEntry(std::string_view s) {
  if (s.empty() || s.size() > 255) return std::nullopt;
  TxtEntry e;
  std::size_t eq = s.find('=');
  std::string_view key = s.substr(0, eq);
  if (key.empty()) return std::nullopt;
  for (char c : key)
    if (static_cast<unsigned char>(c) < 0x20 || static_cast<unsigned char>(c) > 0x7E) return std::nullopt;  // printable ASCII only
  e.key = toLowerAscii(key);
  if (eq != std::string_view::npos) {
    e.hasValue = true;
    e.value = std::string(s.substr(eq + 1));
  }
  return e;
}

namespace {
// Appends one question; false if the name is invalid.
bool appendMdnsQuestion(std::string& q, const std::string& name, std::uint16_t type) {
  std::size_t start = 0;
  while (start < name.size()) {
    std::size_t dot = name.find('.', start);
    std::size_t end = dot == std::string::npos ? name.size() : dot;
    std::size_t l = end - start;
    if (l == 0 || l > 63) return false;
    q += static_cast<char>(l);
    q.append(name, start, l);
    start = end + 1;
  }
  q += '\0';
  q += static_cast<char>(type >> 8);
  q += static_cast<char>(type & 0xFF);
  q += static_cast<char>(0x80);  // QU bit: please answer by unicast
  q += static_cast<char>(0x01);  // class IN
  return true;
}
}  // namespace

std::string buildMdnsQuery(const std::string& name, std::uint16_t type) { return buildMdnsQuery(std::vector<std::string>{name}, type); }

std::string buildMdnsQuery(const std::vector<std::string>& names, std::uint16_t type) {
  if (names.empty() || names.size() > 16) return {};
  std::string q;
  const char header[12] = {0, 0, 0, 0, 0, static_cast<char>(names.size()), 0, 0, 0, 0, 0, 0};
  q.append(header, sizeof header);
  for (const auto& n : names)
    if (!appendMdnsQuestion(q, n, type)) return {};
  return q;
}

// ---- TLS -------------------------------------------------------------------

namespace {
const std::uint8_t kHrrRandom[32] = {0xCF, 0x21, 0xAD, 0x74, 0xE5, 0x9A, 0x61, 0x11, 0xBE, 0x1D, 0x8C,
                                     0x02, 0x1E, 0x65, 0xB8, 0x91, 0xC2, 0xA2, 0x11, 0x16, 0x7A, 0xBB,
                                     0x8C, 0x5E, 0x07, 0x9E, 0x09, 0xE2, 0xC8, 0xA8, 0x33, 0x9C};
}

TlsReply parseTlsReply(const std::uint8_t* data, std::size_t len) {
  TlsReply out;
  std::string hs;  // reassembled handshake bytes
  std::size_t pos = 0;
  while (true) {
    if (len - pos < 5) return out;  // Incomplete
    std::uint8_t type = data[pos];
    std::uint8_t major = data[pos + 1], minor = data[pos + 2];
    std::size_t rlen = (static_cast<std::size_t>(data[pos + 3]) << 8) | data[pos + 4];
    if ((type != 21 && type != 22) || major != 3 || minor > 4 || rlen == 0 || rlen > 16384 + 2048) {
      out.kind = TlsReplyKind::NotTls;
      return out;
    }
    if (out.recordVersion == 0) out.recordVersion = static_cast<std::uint16_t>((major << 8) | minor);
    if (len - pos - 5 < rlen) {
      // Partial record: an alert is tiny, so only handshake data can be partial.
      if (type == 21 && len - pos - 5 >= 2 && hs.empty()) {
        out.kind = TlsReplyKind::Alert;
        out.alertLevel = data[pos + 5];
        out.alertDescription = data[pos + 6];
      }
      return out;
    }
    const std::uint8_t* body = data + pos + 5;
    pos += 5 + rlen;
    if (type == 21) {
      if (!hs.empty() || rlen < 2) {
        out.kind = TlsReplyKind::NotTls;
        return out;
      }
      out.kind = TlsReplyKind::Alert;
      out.alertLevel = body[0];
      out.alertDescription = body[1];
      return out;
    }
    if (hs.size() + rlen > kMaxTlsHandshakeBytes) {
      out.kind = TlsReplyKind::NotTls;
      return out;
    }
    hs.append(reinterpret_cast<const char*>(body), rlen);
    if (hs.size() < 4) continue;
    if (static_cast<std::uint8_t>(hs[0]) != 2) {  // must start with ServerHello
      out.kind = TlsReplyKind::NotTls;
      return out;
    }
    std::size_t hlen = (static_cast<std::size_t>(static_cast<std::uint8_t>(hs[1])) << 16) |
                       (static_cast<std::size_t>(static_cast<std::uint8_t>(hs[2])) << 8) |
                       static_cast<std::uint8_t>(hs[3]);
    if (hlen < 38 || hlen > kMaxTlsHandshakeBytes) {
      out.kind = TlsReplyKind::NotTls;
      return out;
    }
    if (hs.size() < 4 + hlen) continue;

    Reader r{reinterpret_cast<const std::uint8_t*>(hs.data()) + 4, hlen};
    out.serverVersion = r.u16();
    if (!r.need(32)) break;
    bool hrr = std::memcmp(r.d + r.pos, kHrrRandom, 32) == 0;
    r.pos += 32;
    std::uint8_t sidLen = r.u8();
    if (sidLen > 32 || !r.need(sidLen)) break;
    r.pos += sidLen;
    out.cipherSuite = r.u16();
    r.u8();  // compression
    if (!r.ok) break;
    out.selectedVersion = out.serverVersion;
    if (r.pos + 2 <= r.len) {
      std::uint16_t extLen = r.u16();
      std::size_t extEnd = r.pos + extLen;
      if (extEnd > r.len) break;
      while (r.pos + 4 <= extEnd) {
        std::uint16_t et = r.u16(), el = r.u16();
        if (r.pos + el > extEnd) {
          r.ok = false;
          break;
        }
        if (et == 0x002B && el == 2) out.selectedVersion = static_cast<std::uint16_t>((r.d[r.pos] << 8) | r.d[r.pos + 1]);
        r.pos += el;
      }
      if (!r.ok) break;
    }
    out.kind = hrr ? TlsReplyKind::HelloRetryRequest : TlsReplyKind::ServerHello;
    return out;
  }
  out = TlsReply{};
  out.kind = TlsReplyKind::NotTls;
  return out;
}

// ---- XML -------------------------------------------------------------------

const XmlNode* XmlNode::child(std::string_view localName) const {
  for (const auto& c : children)
    if (c.name == localName) return &c;
  return nullptr;
}

std::string XmlNode::childText(std::string_view localName) const {
  const XmlNode* c = child(localName);
  return c ? trim(c->text) : std::string();
}

void XmlNode::findAll(std::string_view localName, std::vector<const XmlNode*>& out) const {
  // Iterative: the tree is bounded, but never recurse on untrusted shapes.
  std::vector<const XmlNode*> stack{this};
  while (!stack.empty()) {
    const XmlNode* n = stack.back();
    stack.pop_back();
    if (n != this && n->name == localName) out.push_back(n);
    for (auto it = n->children.rbegin(); it != n->children.rend(); ++it) stack.push_back(&*it);
  }
}

const char* xmlErrorId(XmlError e) {
  switch (e) {
    case XmlError::None: return "none";
    case XmlError::TooLarge: return "too_large";
    case XmlError::TooDeep: return "too_deep";
    case XmlError::TooManyNodes: return "too_many_nodes";
    case XmlError::Doctype: return "doctype";
    case XmlError::Entity: return "entity";
    case XmlError::Malformed: break;
  }
  return "malformed";
}

namespace {

bool isNameChar(char c) {
  unsigned char u = static_cast<unsigned char>(c);
  return u >= 0x80 || (c >= 'a' && c <= 'z') || (c >= 'A' && c <= 'Z') || (c >= '0' && c <= '9') || c == '_' || c == '-' ||
         c == '.' || c == ':';
}
bool isSpace(char c) { return c == ' ' || c == '\t' || c == '\r' || c == '\n'; }

void appendUtf8(std::string& out, std::uint32_t cp) {
  if (cp < 0x80) {
    out += static_cast<char>(cp);
  } else if (cp < 0x800) {
    out += static_cast<char>(0xC0 | (cp >> 6));
    out += static_cast<char>(0x80 | (cp & 0x3F));
  } else if (cp < 0x10000) {
    out += static_cast<char>(0xE0 | (cp >> 12));
    out += static_cast<char>(0x80 | ((cp >> 6) & 0x3F));
    out += static_cast<char>(0x80 | (cp & 0x3F));
  } else {
    out += static_cast<char>(0xF0 | (cp >> 18));
    out += static_cast<char>(0x80 | ((cp >> 12) & 0x3F));
    out += static_cast<char>(0x80 | ((cp >> 6) & 0x3F));
    out += static_cast<char>(0x80 | (cp & 0x3F));
  }
}

// Decodes character data; false on an unknown or malformed entity.
bool decodeText(std::string_view raw, std::string& out, std::size_t maxBytes) {
  for (std::size_t i = 0; i < raw.size(); ++i) {
    if (out.size() >= maxBytes) return true;
    char c = raw[i];
    if (c != '&') {
      out += c;
      continue;
    }
    std::size_t semi = raw.find(';', i);
    if (semi == std::string_view::npos || semi - i > 12) return false;
    std::string_view ent = raw.substr(i + 1, semi - i - 1);
    if (ent == "lt") out += '<';
    else if (ent == "gt") out += '>';
    else if (ent == "amp") out += '&';
    else if (ent == "quot") out += '"';
    else if (ent == "apos") out += '\'';
    else if (ent.size() >= 2 && ent[0] == '#') {
      std::uint32_t cp = 0;
      bool hex = ent[1] == 'x' || ent[1] == 'X';
      std::size_t start = hex ? 2 : 1;
      if (start >= ent.size()) return false;
      for (std::size_t k = start; k < ent.size(); ++k) {
        char d = ent[k];
        int v;
        if (d >= '0' && d <= '9') v = d - '0';
        else if (hex && d >= 'a' && d <= 'f') v = d - 'a' + 10;
        else if (hex && d >= 'A' && d <= 'F') v = d - 'A' + 10;
        else return false;
        cp = cp * (hex ? 16 : 10) + static_cast<std::uint32_t>(v);
        if (cp > 0x10FFFF) return false;
      }
      if (cp == 0 || (cp >= 0xD800 && cp <= 0xDFFF)) return false;
      appendUtf8(out, cp);
    } else {
      return false;  // no other entity exists without a DTD
    }
    i = semi;
  }
  return true;
}

}  // namespace

XmlDocument parseXml(std::string_view d, const XmlLimits& lim) {
  XmlDocument doc;
  auto fail = [&](XmlError e) {
    doc.error = e;
    doc.root = XmlNode{};
    return doc;
  };
  if (d.size() > lim.maxBytes) return fail(XmlError::TooLarge);
  // Skip a UTF-8 byte order mark.
  std::size_t i = d.size() >= 3 && static_cast<unsigned char>(d[0]) == 0xEF && static_cast<unsigned char>(d[1]) == 0xBB &&
                          static_cast<unsigned char>(d[2]) == 0xBF
                      ? 3
                      : 0;
  std::vector<XmlNode*> stack;
  std::size_t nodes = 0;
  bool haveRoot = false, rootClosed = false;
  while (i < d.size()) {
    if (d[i] != '<') {
      std::size_t lt = d.find('<', i);
      std::string_view raw = d.substr(i, lt == std::string_view::npos ? std::string_view::npos : lt - i);
      if (stack.empty()) {
        for (char c : raw)
          if (!isSpace(c)) return fail(XmlError::Malformed);  // text outside the root element
      } else if (!decodeText(raw, stack.back()->text, lim.maxTextBytes)) {
        return fail(XmlError::Entity);
      }
      if (lt == std::string_view::npos) break;
      i = lt;
      continue;
    }
    std::string_view rest = d.substr(i);
    if (rest.substr(0, 4) == "<!--") {
      std::size_t end = d.find("-->", i + 4);
      if (end == std::string_view::npos) return fail(XmlError::Malformed);
      i = end + 3;
      continue;
    }
    if (rest.substr(0, 9) == "<![CDATA[") {
      std::size_t end = d.find("]]>", i + 9);
      if (end == std::string_view::npos || stack.empty()) return fail(XmlError::Malformed);
      std::string& t = stack.back()->text;
      std::string_view cdata = d.substr(i + 9, end - i - 9);
      t.append(cdata.substr(0, t.size() < lim.maxTextBytes ? lim.maxTextBytes - t.size() : 0));
      i = end + 3;
      continue;
    }
    if (rest.substr(0, 2) == "<!") return fail(XmlError::Doctype);  // DOCTYPE, ENTITY, ...: never
    if (rest.substr(0, 2) == "<?") {
      std::size_t end = d.find("?>", i + 2);
      if (end == std::string_view::npos) return fail(XmlError::Malformed);
      i = end + 2;
      continue;
    }
    bool closing = rest.size() > 1 && rest[1] == '/';
    std::size_t p = i + (closing ? 2 : 1);
    std::size_t nameStart = p;
    while (p < d.size() && isNameChar(d[p])) ++p;
    if (p == nameStart) return fail(XmlError::Malformed);
    std::string_view qname = d.substr(nameStart, p - nameStart);
    std::size_t colon = qname.rfind(':');
    std::string local(colon == std::string_view::npos ? qname : qname.substr(colon + 1));
    if (local.empty()) return fail(XmlError::Malformed);
    if (closing) {
      while (p < d.size() && isSpace(d[p])) ++p;
      if (p >= d.size() || d[p] != '>' || stack.empty() || stack.back()->name != local) return fail(XmlError::Malformed);
      stack.pop_back();
      if (stack.empty()) rootClosed = true;
      i = p + 1;
      continue;
    }
    // Attributes: name="value" or name='value', checked and dropped.
    bool selfClosing = false;
    for (;;) {
      while (p < d.size() && isSpace(d[p])) ++p;
      if (p >= d.size()) return fail(XmlError::Malformed);
      if (d[p] == '>') {
        ++p;
        break;
      }
      if (d[p] == '/') {
        if (p + 1 >= d.size() || d[p + 1] != '>') return fail(XmlError::Malformed);
        selfClosing = true;
        p += 2;
        break;
      }
      std::size_t an = p;
      while (p < d.size() && isNameChar(d[p])) ++p;
      if (p == an) return fail(XmlError::Malformed);
      while (p < d.size() && isSpace(d[p])) ++p;
      if (p >= d.size() || d[p] != '=') return fail(XmlError::Malformed);
      ++p;
      while (p < d.size() && isSpace(d[p])) ++p;
      if (p >= d.size() || (d[p] != '"' && d[p] != '\'')) return fail(XmlError::Malformed);
      char q = d[p];
      std::size_t end = d.find(q, p + 1);
      if (end == std::string_view::npos) return fail(XmlError::Malformed);
      std::string scratch;
      if (!decodeText(d.substr(p + 1, end - p - 1), scratch, 256)) return fail(XmlError::Entity);
      if (d.substr(p + 1, end - p - 1).find('<') != std::string_view::npos) return fail(XmlError::Malformed);
      p = end + 1;
    }
    if (++nodes > lim.maxNodes) return fail(XmlError::TooManyNodes);
    XmlNode* node;
    if (stack.empty()) {
      if (haveRoot) return fail(XmlError::Malformed);  // a second root element
      haveRoot = true;
      doc.root.name = local;
      node = &doc.root;
    } else {
      if (stack.size() >= lim.maxDepth) return fail(XmlError::TooDeep);
      stack.back()->children.push_back(XmlNode{local, {}, {}});
      node = &stack.back()->children.back();
    }
    if (selfClosing) {
      if (stack.empty()) rootClosed = true;
    } else {
      stack.push_back(node);
    }
    i = p;
  }
  if (!haveRoot || !rootClosed || !stack.empty()) return fail(XmlError::Malformed);
  return doc;
}

}  // namespace faina
