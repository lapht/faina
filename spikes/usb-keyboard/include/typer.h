// SPDX-License-Identifier: GPL-3.0-or-later
// Turns a fixed line into boot-keyboard reports: one press, one release per character,
// so no key is ever held between two characters. Pure C, no libnx: tested on PC.
#pragma once
#include <stdbool.h>
#include <stddef.h>
#include <stdint.h>

// The only line the spike types. Lowercase letters without y/z, digits and spaces: the
// same characters on US, UK, Italian, Spanish and German layouts. No Enter, so nothing
// is submitted on the computer.
#define TYPER_LINE "faina usb test 123"

typedef struct {
    const char *text;
    size_t length;
    size_t pos;     // characters fully typed (pressed and released)
    bool pressed;   // the key of text[pos] is down on the host
    bool stopped;
} Typer;

// HID usage (keyboard page 0x07) of a character the line may contain; 0 if unsupported.
uint8_t typer_usage(char c);
// False if any character of text has no usage.
bool typer_supported(const char *text);
void typer_start(Typer *t, const char *text);
// Writes the next report into report[8]. Returns false (and writes nothing) when the
// line is complete or stopped. After a press the next report is always its release.
bool typer_next(Typer *t, uint8_t report[8]);
// Call after the report from typer_next() was delivered.
void typer_delivered(Typer *t);
// Stops now. Always writes the all-zero report, which releases every key.
void typer_stop(Typer *t, uint8_t report[8]);
bool typer_done(const Typer *t);
// True while a key of this line is down on the host (a release is still owed).
bool typer_key_down(const Typer *t);
