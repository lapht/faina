// SPDX-License-Identifier: GPL-3.0-or-later
#include "typer.h"
#include <string.h>

uint8_t typer_usage(char c) {
    if (c >= 'a' && c <= 'z') return (uint8_t)(0x04 + (c - 'a'));
    if (c >= '1' && c <= '9') return (uint8_t)(0x1E + (c - '1'));
    if (c == '0') return 0x27;
    if (c == ' ') return 0x2C;
    return 0;
}

bool typer_supported(const char *text) {
    for (; *text; ++text)
        if (!typer_usage(*text)) return false;
    return true;
}

void typer_start(Typer *t, const char *text) {
    t->text = text;
    t->length = strlen(text);
    t->pos = 0;
    t->pressed = false;
    t->stopped = !typer_supported(text);
}

bool typer_done(const Typer *t) { return t->stopped || (t->pos >= t->length && !t->pressed); }

bool typer_key_down(const Typer *t) { return t->pressed; }

bool typer_next(Typer *t, uint8_t report[8]) {
    if (typer_done(t)) return false;
    memset(report, 0, 8);
    if (!t->pressed) report[2] = typer_usage(t->text[t->pos]);
    return true;
}

void typer_delivered(Typer *t) {
    if (typer_done(t)) return;
    if (t->pressed) {
        t->pressed = false;
        ++t->pos;
    } else {
        t->pressed = true;
    }
}

void typer_stop(Typer *t, uint8_t report[8]) {
    memset(report, 0, 8);
    t->stopped = true;
    t->pressed = false;
}
