# 0014 mbedTLS 3.6 LTS on Switch

Supersedes 0002.

**Context.** The devkitPro portlibs ship mbedTLS 2.28.10, which is end of life and
stops at TLS 1.2, so the console could not read the certificate of a TLS 1.3-only
server. PC builds already used 3.6.8.

**Decision.**
- PC and Switch build **mbedTLS 3.6.8** from the same release tarball, pinned by
  SHA-256 in `cmake/Dependencies.cmake`.
- On Switch, `MBEDTLS_USER_CONFIG_FILE` = `cmake/mbedtls/switch_config.h`:
  - `MBEDTLS_NO_PLATFORM_ENTROPY` + `MBEDTLS_ENTROPY_HARDWARE_ALT`. `mbedtls_hardware_poll()`
    (`cmake/mbedtls/switch_platform.c`) calls libnx `randomGet()`. mbedTLS registers it
    as a strong source in every entropy context, including the one `psa_crypto_init()`
    seeds its DRBG from, which TLS 1.3 needs (`library/entropy.c`, 3.6.8).
  - `MBEDTLS_PLATFORM_MS_TIME_ALT`: `mbedtls_ms_time()` from `armGetSystemTick()`;
    3.6 has no monotonic clock for newlib otherwise (`platform_util.c` stops with an error).
  - `NET_C` and `TIMING_C` off (Unix/Windows only, unused); PSA key storage off, so
    nothing is written outside `sdmc:/switch/faina/`; self-tests off.
  This mirrors what the devkitPro package does for 2.28 (`config.pl set
  MBEDTLS_ENTROPY_HARDWARE_ALT`, `MBEDTLS_NO_PLATFORM_ENTROPY`), with `randomGet()`
  instead of `csrngGetRandomBytes()`.
- PC can build the same configuration (`FAINA_MBEDTLS_SWITCH_CONFIG=ON`, with PC
  stand-ins in `cmake/mbedtls/pc_platform.c`). The `asan` preset and CI job use it, so
  the whole test suite, including a TLS 1.3-only server, runs on that configuration.
- No second mbedTLS: the app links only our build. The Switch build writes a link
  map and CI runs `tools/check_link_map.py`, which fails if any input comes from
  `portlibs/switch/lib/libmbed*.a` (for example through the portlibs `libcurl`, which
  Faina does not use). The core has a `static_assert` for 3.6.
- The `mbedtls2` preset, its CI job and the 2.28 compatibility code are removed; the
  required check "mbedTLS 2.28 (Switch version)" is removed from `main`'s protection.

**Not verified.** The entropy path and the TLS 1.3 handshake are tested on PC only;
`randomGet()` on the console is used by libnx itself, but the full handshake needs a
console test (`docs/CONSOLE_TEST.md`).
