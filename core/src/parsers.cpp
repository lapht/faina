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
    r.u16();
    r.u16();
    if (!r.ok) return std::nullopt;
    m.questions.push_back(std::move(name));
  }
  std::size_t count = static_cast<std::size_t>(an) + ns + ar;
  for (std::size_t i = 0; i < count && m.records.size() < kMaxDnsRecords; ++i) {
    DnsRecord rec;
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
    } else if (rec.type == 12) {
      std::size_t p = rdStart;
      if (!readName(data, rdEnd, p, rec.target)) return std::nullopt;
    } else if (rec.type == 33 && rdlen >= 7) {
      rec.port = static_cast<std::uint16_t>((data[rdStart + 4] << 8) | data[rdStart + 5]);
      std::size_t p = rdStart + 6;
      if (!readName(data, rdEnd, p, rec.target)) return std::nullopt;
    }
    r.pos = rdEnd;
    m.records.push_back(std::move(rec));
  }
  return m;
}

std::string buildMdnsQuery(const std::string& name, std::uint16_t type) {
  std::string q;
  const char header[12] = {0, 0, 0, 0, 0, 1, 0, 0, 0, 0, 0, 0};
  q.append(header, sizeof header);
  std::size_t start = 0;
  while (start < name.size()) {
    std::size_t dot = name.find('.', start);
    std::size_t end = dot == std::string::npos ? name.size() : dot;
    std::size_t l = end - start;
    if (l == 0 || l > 63) return {};
    q += static_cast<char>(l);
    q.append(name, start, l);
    start = end + 1;
  }
  q += '\0';
  q += static_cast<char>(type >> 8);
  q += static_cast<char>(type & 0xFF);
  q += static_cast<char>(0x80);  // QU bit: please answer by unicast
  q += static_cast<char>(0x01);  // class IN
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

}  // namespace faina
