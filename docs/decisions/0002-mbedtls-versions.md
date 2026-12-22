# 0002 mbedTLS versions

**Superseded by 0014** (mbedTLS 3.6 on Switch too).

**Context.** The devkitPro portlibs (`devkitpro/devkita64:20260219`) ship
`switch-mbedtls 2.28.10`. The 2.28 branch reached end of life (last release 2.28.10).
Current LTS is 3.6 (3.6.8 at the time of writing); 4.x removes the legacy APIs.

**Decision.**
- PC builds fetch **mbedTLS 3.6.8** (TLS 1.3 available).
- The Switch build links the portlibs **2.28.10** for now.
- The code compiles against both (`MBEDTLS_VERSION_MAJOR` checks, `MBEDTLS_PRIVATE`),
  and CI runs the full test suite against 2.28.10 on Linux (`mbedtls2` preset), so the
  Switch's library version is tested on PC.
- mbedTLS is used only for certificate parsing/verification, hashes and the HTTPS
  client. Version probing (SSL 3.0 - TLS 1.3) uses our own ClientHello, because modern
  stacks refuse old versions.

**Consequences.** With 2.28 the console negotiates up to TLS 1.2 when fetching
certificates; servers that only accept TLS 1.3 cannot be inspected there yet.
Open issue: build mbedTLS 3.6 for the Switch ourselves (needs an entropy source:
`randomGet()` through `mbedtls_entropy_add_source`, already used by the core).
