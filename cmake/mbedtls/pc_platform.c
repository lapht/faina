/* SPDX-License-Identifier: GPL-3.0-or-later */
/* PC stand-ins for the Switch hooks in switch_platform.c, so the Switch mbedTLS
 * configuration (switch_config.h) runs the whole test suite on Linux and macOS
 * (FAINA_MBEDTLS_SWITCH_CONFIG=ON, used by the asan preset). */
#define _DEFAULT_SOURCE 1
#include <stddef.h>
#include <time.h>
#if defined(__linux__)
#include <sys/random.h>
#else
#include <stdlib.h>
#endif

#include "mbedtls/entropy.h"
#include "mbedtls/platform_time.h"

int mbedtls_hardware_poll(void* data, unsigned char* output, size_t len, size_t* olen);

int mbedtls_hardware_poll(void* data, unsigned char* output, size_t len, size_t* olen) {
  (void)data;
#if defined(__linux__)
  size_t done = 0;
  while (done < len) {
    ssize_t n = getrandom(output + done, len - done, 0);
    if (n <= 0) return MBEDTLS_ERR_ENTROPY_SOURCE_FAILED;
    done += (size_t)n;
  }
#else
  arc4random_buf(output, len);
#endif
  if (olen != NULL) *olen = len;
  return 0;
}

mbedtls_ms_time_t mbedtls_ms_time(void) {
  struct timespec ts;
  clock_gettime(CLOCK_MONOTONIC, &ts);
  return (mbedtls_ms_time_t)ts.tv_sec * 1000 + ts.tv_nsec / 1000000;
}
