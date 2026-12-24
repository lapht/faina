// SPDX-License-Identifier: GPL-3.0-or-later
// Append-only log on the SD card: sdmc:/switch/faina-usb-spike/log.txt. It records
// times, states and result codes only: no serial numbers, no names, no host details.
#pragma once
#include <stdbool.h>
#include <stdint.h>

#define SPIKE_LOG_DIR "sdmc:/switch/faina-usb-spike"
#define SPIKE_LOG_PATH SPIKE_LOG_DIR "/log.txt"

// Opens the log (creates the folder). False if the SD card cannot be written; the
// spike still runs and says so on screen.
bool spike_log_open(void);
void spike_log_close(void);
// printf-style line, prefixed with the milliseconds since start; flushed at once so a
// crash or a pulled cable keeps every line written before it.
void spike_log(const char *fmt, ...) __attribute__((format(printf, 1, 2)));
uint64_t spike_ms(void);
