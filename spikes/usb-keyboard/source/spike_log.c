// SPDX-License-Identifier: GPL-3.0-or-later
#include "spike_log.h"
#include <switch.h>
#include <stdarg.h>
#include <stdio.h>
#include <sys/stat.h>
#include <errno.h>
#include <string.h>
#include <unistd.h>

// A log above this size is moved to log.old.txt at start, so it never fills the card.
#define SPIKE_LOG_MAX (256 * 1024)

static FILE *log_file;
static unsigned long lines_written, lines_failed;
static int open_errno;
static uint64_t start_tick;

uint64_t spike_ms(void) { return armTicksToNs(armGetSystemTick() - start_tick) / 1000000; }

bool spike_log_open(void) {
    start_tick = armGetSystemTick();
    mkdir("sdmc:/switch", 0777);
    mkdir(SPIKE_LOG_DIR, 0777);
    struct stat st;
    if (stat(SPIKE_LOG_PATH, &st) == 0 && st.st_size > SPIKE_LOG_MAX) {
        remove(SPIKE_LOG_DIR "/log.old.txt");
        rename(SPIKE_LOG_PATH, SPIKE_LOG_DIR "/log.old.txt");
    }
    log_file = fopen(SPIKE_LOG_PATH, "a");
    if (!log_file) open_errno = errno;
    return log_file != NULL;
}

void spike_log_close(void) {
    if (log_file) fclose(log_file);
    log_file = NULL;
}

void spike_log(const char *fmt, ...) {
    if (!log_file) return;
    fprintf(log_file, "[%8lu ms] ", (unsigned long)spike_ms());
    va_list ap;
    va_start(ap, fmt);
    vfprintf(log_file, fmt, ap);
    va_end(ap);
    fputc('\n', log_file);
    // fflush() only hands the bytes to the FS service: libnx writes with
    // FsWriteOption_None and calls fsFileFlush() only on fsync() or fclose(). Without
    // fsync() a session that does not end with fclose() (power off, SD card pulled,
    // crash) can leave the file empty or missing on the card (#16, block 4.5).
    bool ok = fflush(log_file) == 0 && fsync(fileno(log_file)) == 0;
    if (ok) lines_written++;
    else lines_failed++;
}

unsigned long spike_log_lines(void) { return lines_written; }
unsigned long spike_log_failures(void) { return lines_failed; }
const char *spike_log_open_error(void) { return open_errno ? strerror(open_errno) : ""; }
