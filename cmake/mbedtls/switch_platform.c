/* SPDX-License-Identifier: GPL-3.0-or-later */
/* Platform hooks for mbedTLS on Switch, enabled by cmake/mbedtls/switch_config.h. */
#include <stddef.h>
#include <switch.h>

#include "mbedtls/entropy.h"
#include "mbedtls/platform_time.h"

/* Declared in mbedTLS's private library/entropy_poll.h. */
int mbedtls_hardware_poll(void* data, unsigned char* output, size_t len, size_t* olen);

/* MBEDTLS_ENTROPY_HARDWARE_ALT: libnx randomGet(), an OS-seeded ChaCha generator
 * (libnx include/switch/kernel/random.h). */
int mbedtls_hardware_poll(void* data, unsigned char* output, size_t len, size_t* olen) {
  (void)data;
  randomGet(output, len);
  if (olen != NULL) *olen = len;
  return 0;
}

/* MBEDTLS_PLATFORM_MS_TIME_ALT: monotonic milliseconds from the system tick counter
 * (libnx include/switch/arm/counter.h). Used for TLS 1.3 ticket ages. */
mbedtls_ms_time_t mbedtls_ms_time(void) { return (mbedtls_ms_time_t)(armTicksToNs(armGetSystemTick()) / 1000000ULL); }
