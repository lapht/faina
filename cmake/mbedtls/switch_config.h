/* SPDX-License-Identifier: GPL-3.0-or-later */
/* mbedTLS user configuration for the Switch build (MBEDTLS_USER_CONFIG_FILE).
 * Applied on top of the default mbedtls_config.h of the pinned 3.6 release.
 * See docs/decisions/0014-mbedtls-36-on-switch.md. */
#ifndef FAINA_MBEDTLS_SWITCH_CONFIG_H
#define FAINA_MBEDTLS_SWITCH_CONFIG_H

/* No /dev/urandom or getrandom(): entropy comes from mbedtls_hardware_poll(),
 * implemented with libnx randomGet() in switch_platform.c. The default entropy
 * context, and therefore psa_crypto_init() (TLS 1.3), uses it as a strong source. */
#define MBEDTLS_NO_PLATFORM_ENTROPY
#define MBEDTLS_ENTROPY_HARDWARE_ALT

/* newlib has no clock_gettime(CLOCK_MONOTONIC) mbedTLS recognises: mbedtls_ms_time()
 * comes from the system tick counter (switch_platform.c). */
#define MBEDTLS_PLATFORM_MS_TIME_ALT

/* Not used by Faina, and written for Unix or Windows only. */
#undef MBEDTLS_NET_C
#undef MBEDTLS_TIMING_C

/* No persistent PSA keys: nothing may be written outside sdmc:/switch/faina/. */
#undef MBEDTLS_PSA_CRYPTO_STORAGE_C
#undef MBEDTLS_PSA_ITS_FILE_C

/* Saves code size; the library is tested on PC with the same version. */
#undef MBEDTLS_SELF_TEST

#endif
