# 0005 Signature format

**Decision.** Our own JSON format (`docs/SIGNATURES.md`), written from RFCs, vendor
documentation and test servers. Every signature must name its `source`.
No regular expressions: patterns are literal text, `{name}` captures and `*`, matched
in linear time without backtracking. Lines are capped (512 bytes, 64 lines).

**Why.** Regex engines (std::regex in particular) can recurse or backtrack badly on
hostile input. A small matcher is easy to fuzz and easy for contributors to read.

**Licensing.** No nmap data files (`nmap-service-probes`, `nmap-services`,
`nmap-os-db`, NSE) or anything derived from them: the NPSL would extend to Faina.
Contributors must not copy from them, nor from other scanners' databases.
