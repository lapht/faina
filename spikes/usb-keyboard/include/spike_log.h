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
// printf-style line, prefixed with the milliseconds since start; flushed and synced to
// the card at once (fsync), so a crash or a power-off keeps every line written before it.
void spike_log(const char *fmt, ...) __attribute__((format(printf, 1, 2)));
uint64_t spike_ms(void);
// Lines synced to the card, lines whose write or sync failed, and why the log could not
// be opened ("" if it was): shown on screen, so a missing log is noticed during the test.
unsigned long spike_log_lines(void);
unsigned long spike_log_failures(void);
const char *spike_log_open_error(void);
