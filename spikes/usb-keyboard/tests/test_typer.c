// SPDX-License-Identifier: GPL-3.0-or-later
// PC test of the report sequence: cc -std=c11 -Iinclude source/typer.c tests/test_typer.c
#include "typer.h"
#include <stdio.h>
#include <string.h>

static int failures;
#define CHECK(x) do { if (!(x)) { printf("FAIL %s:%d %s\n", __FILE__, __LINE__, #x); ++failures; } } while (0)

static bool all_zero(const uint8_t r[8]) {
    static const uint8_t z[8];
    return !memcmp(r, z, 8);
}

int main(void) {
    CHECK(typer_supported(TYPER_LINE));
    CHECK(!strchr(TYPER_LINE, 'y') && !strchr(TYPER_LINE, 'z') && !strchr(TYPER_LINE, '\n'));
    CHECK(typer_usage('a') == 0x04 && typer_usage('t') == 0x17 && typer_usage('1') == 0x1E);
    CHECK(typer_usage('0') == 0x27 && typer_usage(' ') == 0x2C);
    CHECK(typer_usage('A') == 0 && typer_usage('\n') == 0 && typer_usage(';') == 0);
    CHECK(!typer_supported("Hello"));

    // Full line: press, release alternate; one key at most; ends released.
    Typer t;
    uint8_t r[8];
    typer_start(&t, TYPER_LINE);
    size_t presses = 0, releases = 0, reports = 0;
    while (typer_next(&t, r)) {
        CHECK(r[0] == 0 && r[1] == 0 && r[3] == 0 && r[4] == 0 && r[5] == 0 && r[6] == 0 && r[7] == 0);
        if (all_zero(r)) {
            CHECK(typer_key_down(&t));
            ++releases;
        } else {
            CHECK(!typer_key_down(&t));
            CHECK(r[2] == typer_usage(TYPER_LINE[presses]));
            ++presses;
        }
        typer_delivered(&t);
        CHECK(++reports < 1000);
    }
    CHECK(presses == strlen(TYPER_LINE) && releases == presses);
    CHECK(typer_done(&t) && !typer_key_down(&t));
    CHECK(!typer_next(&t, r));

    // Stop while a key is down: the stop report releases everything, nothing follows.
    typer_start(&t, TYPER_LINE);
    CHECK(typer_next(&t, r) && !all_zero(r));
    typer_delivered(&t);
    CHECK(typer_key_down(&t));
    memset(r, 0xAA, 8);
    typer_stop(&t, r);
    CHECK(all_zero(r) && !typer_key_down(&t) && typer_done(&t));
    CHECK(!typer_next(&t, r));

    // A delivery that never happened (error) leaves the press owed: the caller must
    // send the stop report before giving up.
    typer_start(&t, TYPER_LINE);
    CHECK(typer_next(&t, r));
    typer_delivered(&t);
    CHECK(typer_next(&t, r) && all_zero(r));
    CHECK(typer_key_down(&t)); // not delivered yet

    // Unsupported text never starts.
    typer_start(&t, "Tab\there");
    CHECK(typer_done(&t) && !typer_next(&t, r));

    if (failures) return 1;
    printf("typer: all checks passed\n");
    return 0;
}
