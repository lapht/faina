// SPDX-License-Identifier: GPL-3.0-or-later
#include "spike_log.h"
#include <switch.h>
#include <stdarg.h>
#include <stdio.h>
#include <sys/stat.h>

// A log above this size is moved to log.old.txt at start, so it never fills the card.
#define SPIKE_LOG_MAX (256 * 1024)

static FILE *log_file;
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
    fflush(log_file);
}
