// SPDX-License-Identifier: GPL-3.0-or-later
// Faina USB spike (#16): can a homebrew app on a Switch Lite act as a USB keyboard?
// A separate test build, not part of the Faina app. It types one fixed, harmless line
// (TYPER_LINE) only after A and a 3-second countdown; any button stops it at once.
#include <switch.h>
#include <stdio.h>
#include <string.h>
#include <time.h>

#include "spike_log.h"
#include "typer.h"
#include "usb_keyboard.h"

#ifndef SPIKE_VERSION
#define SPIKE_VERSION "dev"
#endif

enum {
    COUNTDOWN_MS = 3000,
    KEY_HOLD_MS = 20,       // time between two reports: a press is held this long
    SLOW_GAP_MS = 600,      // slow mode (X): pause after each release, never a longer press,
                            // so a stop can be tried mid-line without the host repeating a key
    JUMP_MS = 5000,         // clock jump that means the console slept or was paused
    DRAW_MS = 100,
};

typedef enum { STAGE_NO_USB, STAGE_WAITING, STAGE_READY, STAGE_COUNTDOWN, STAGE_TYPING } Stage;

static const char *state_name(UsbState s) {
    switch (s) {
    case UsbState_Detached: return "detached";
    case UsbState_Attached: return "attached";
    case UsbState_Powered: return "powered";
    case UsbState_Default: return "default";
    case UsbState_Address: return "address";
    case UsbState_Configured: return "configured";
    case UsbState_Suspended: return "suspended";
    }
    return "unknown";
}

static const char *speed_name(UsbDeviceSpeed s) {
    switch (s) {
    case UsbDeviceSpeed_Low: return "low (USB 1.0)";
    case UsbDeviceSpeed_Full: return "full (USB 1.1)";
    case UsbDeviceSpeed_High: return "high (USB 2.0)";
    case UsbDeviceSpeed_Super: return "super (USB 3.0)";
    default: return "none";
    }
}

static const char *launch_mode(AppletType t) {
    switch (t) {
    case AppletType_Application:
    case AppletType_SystemApplication: return "application (from a game, holding R)";
    case AppletType_LibraryApplet: return "library applet (from the album)";
    default: return "other applet";
    }
}

// "0x00000000 (2xxx-yyyy)", the form the console's error screens use.
static void format_rc(char *out, size_t size, Result rc) {
    snprintf(out, size, "0x%08X (%04u-%04u)", (unsigned)rc, 2000 + R_MODULE(rc), R_DESCRIPTION(rc));
}

typedef struct {
    Stage stage;
    bool usb_open;
    Result last_rc;
    char message[200];
    char hint[200];
    UsbState state;
    bool state_known;
    u64 usb_started_ms;
    long enumeration_ms;      // -1 until the host configured the keyboard
    UsbDeviceSpeed speed;
    u32 usb_starts;
    u64 countdown_end_ms;
    Typer typer;
    u64 next_report_ms;
    u64 typing_started_ms;
    u32 lines_typed;
    bool slow;
    bool log_ok;
} Spike;

static void set_message(Spike *s, const char *message, const char *hint) {
    snprintf(s->message, sizeof(s->message), "%s", message);
    snprintf(s->hint, sizeof(s->hint), "%s", hint ? hint : "");
}

static void start_usb(Spike *s) {
    char code[48];
    s->usb_starts++;
    s->usb_started_ms = spike_ms();
    s->enumeration_ms = -1;
    s->speed = UsbDeviceSpeed_None;
    s->state_known = false;
    Result rc = usb_keyboard_init();
    s->last_rc = rc;
    if (R_FAILED(rc)) {
        format_rc(code, sizeof(code), rc);
        const char *step = usb_keyboard_failed_step();
        spike_log("usb start %lu failed: %s at %s", (unsigned long)s->usb_starts, code, *step ? step : "?");
        s->usb_open = false;
        s->stage = STAGE_NO_USB;
        if (hosversionBefore(5, 0, 0))
            set_message(s, "This firmware is older than 5.0.0: usb:ds cannot register a keyboard.", NULL);
        else if (!strcmp(step, "usbDsInitialize()"))
            set_message(s, "Could not open usb:ds.",
                        "Another program may be using it (an MTP or USB install sysmodule, or an "
                        "app with USB transfer open). Close it, then press Y to retry.");
        else
            set_message(s, "Could not set up the USB keyboard.",
                        "usb:ds may be busy (an MTP or USB install sysmodule). Close it, then press Y "
                        "to retry. Note the code and the failed step from the log.");
        return;
    }
    spike_log("usb start %lu: usb:ds open, keyboard registered, waiting for a host",
              (unsigned long)s->usb_starts);
    s->usb_open = true;
    s->stage = STAGE_WAITING;
    set_message(s, "Waiting for a computer.",
                "Connect the console's USB-C port to the computer with a data cable.");
}

static void stop_usb(Spike *s, const char *why) {
    if (!s->usb_open) return;
    usb_keyboard_exit(); // detaches the device: the host releases any key it held
    s->usb_open = false;
    spike_log("usb closed (%s): device detached from the host", why);
}

// Ends typing. The all-zero report releases every key; if it cannot be delivered the
// session is closed, which detaches the keyboard and makes the host release its keys.
static void stop_typing(Spike *s, const char *why) {
    uint8_t report[8];
    bool key_was_down = typer_key_down(&s->typer);
    typer_stop(&s->typer, report);
    char code[48] = "";
    bool released = false;
    if (s->usb_open) {
        Result rc = usb_keyboard_write(report);
        released = R_SUCCEEDED(rc);
        if (!released) format_rc(code, sizeof(code), rc);
    }
    spike_log("typing stopped (%s) after %zu of %zu characters, key down: %s, release report: %s%s",
              why, s->typer.pos, s->typer.length, key_was_down ? "yes" : "no",
              released ? "delivered" : "not delivered ", code);
    if (!released && s->usb_open) stop_usb(s, "release not delivered");
    s->stage = s->usb_open ? (usb_keyboard_ready() ? STAGE_READY : STAGE_WAITING) : STAGE_NO_USB;
    char line[200];
    snprintf(line, sizeof(line), "Stopped (%s): %zu of %zu characters typed.", why, s->typer.pos,
             s->typer.length);
    set_message(s, line, released ? "No key is held on the computer." :
                "The keyboard was detached, so the computer released every key.");
}

static void log_versions(void) {
    u32 v = hosversionGet();
    char ams[32] = "unknown";
    if (R_SUCCEEDED(splInitialize())) {
        u64 c = 0;
        if (R_SUCCEEDED(splGetConfig((SplConfigItem)65000, &c))) // ExosphereApiVersion
            snprintf(ams, sizeof(ams), "%u.%u.%u", (unsigned)((c >> 56) & 0xff),
                     (unsigned)((c >> 48) & 0xff), (unsigned)((c >> 40) & 0xff));
        splExit();
    }
    spike_log("session start: spike %s, firmware %u.%u.%u, Atmosphere %s, launch mode: %s", SPIKE_VERSION,
              HOSVER_MAJOR(v), HOSVER_MINOR(v), HOSVER_MICRO(v), ams, launch_mode(appletGetAppletType()));
    spike_log("line to type: \"%s\" (%zu characters, no Enter)", TYPER_LINE, strlen(TYPER_LINE));
}

static void draw(const Spike *s) {
    u32 v = hosversionGet();
    printf("\x1b[2J\x1b[H");
    printf("Faina USB spike %s  (test build, #16)\n\n", SPIKE_VERSION);
    printf("Launch mode:  %s\n", launch_mode(appletGetAppletType()));
    printf("Firmware:     %u.%u.%u\n", HOSVER_MAJOR(v), HOSVER_MINOR(v), HOSVER_MICRO(v));
    printf("USB state:    %s\n", !s->usb_open ? "closed" : s->state_known ? state_name(s->state) : "...");
    if (s->enumeration_ms >= 0)
        printf("Enumeration:  %ld ms, speed %s\n", s->enumeration_ms, speed_name(s->speed));
    else if (s->usb_open)
        printf("Enumeration:  waiting (%lu s)\n", (unsigned long)((spike_ms() - s->usb_started_ms) / 1000));
    else
        printf("Enumeration:  -\n");
    printf("USB starts:   %lu\n", (unsigned long)s->usb_starts);
    if (s->usb_open && usb_keyboard_ready() && (usb_keyboard_leds() & 2))
        printf("Caps Lock:    ON on the computer: turn it off before typing\n");
    char code[48];
    format_rc(code, sizeof(code), s->last_rc);
    printf("Last code:    %s\n", R_SUCCEEDED(s->last_rc) ? "none" : code);
    if (s->log_ok)
        printf("Log:          %s (%lu lines on the card%s)\n\n", SPIKE_LOG_PATH, spike_log_lines(),
               spike_log_failures() ? ", SOME WRITES FAILED" : "");
    else
        printf("Log:          NOT WRITTEN (%s)\n\n", spike_log_open_error());
    printf("Line:         \"%s\" (no Enter)\n", TYPER_LINE);
    printf("Speed:        %s\n\n", s->slow ? "slow (about 11 s for the line)" : "normal (under 1 s)");

    switch (s->stage) {
    case STAGE_COUNTDOWN:
        printf(">> Typing in %lu s. Click into the text editor on the computer.\n",
               (unsigned long)((s->countdown_end_ms - spike_ms() + 999) / 1000));
        printf(">> Any button cancels.\n\n");
        break;
    case STAGE_TYPING:
        printf(">> TYPING %zu / %zu   (any button: STOP)\n\n", s->typer.pos, s->typer.length);
        break;
    default:
        printf("%s\n%s\n\n", s->message, s->hint);
        break;
    }
    if (s->stage == STAGE_READY)
        printf("A: type the line (after 3 s)    X: slow/normal    Y: restart USB    +: exit\n");
    else if (s->stage == STAGE_TYPING || s->stage == STAGE_COUNTDOWN)
        printf("Any button: stop now\n");
    else
        printf("Y: restart USB    +: exit\n");
    consoleUpdate(NULL);
}

int main(void) {
    consoleInit(NULL);
    padConfigureInput(1, HidNpadStyleSet_NpadStandard);
    PadState pad;
    padInitializeDefault(&pad);

    Spike s;
    memset(&s, 0, sizeof(s));
    s.enumeration_ms = -1;
    s.log_ok = spike_log_open();
    log_versions();

    bool application = appletGetAppletType() == AppletType_Application ||
                       appletGetAppletType() == AppletType_SystemApplication;
    if (application) {
        // Keep servicing USB behind the HOME menu, as NXHID does.
        Result rc = appletSetFocusHandlingMode(AppletFocusHandlingMode_NoSuspend);
        if (R_FAILED(rc)) {
            char code[48];
            format_rc(code, sizeof(code), rc);
            spike_log("appletSetFocusHandlingMode failed: %s", code);
        }
    } else {
        spike_log("not application mode: NXHID needs it; trying anyway to record the result");
    }
    appletSetAutoSleepDisabled(true);

    start_usb(&s);
    if (!application && s.stage != STAGE_NO_USB)
        set_message(&s, "Started from the album: waiting for a computer.",
                    "NXHID needs full application mode; note whether a computer sees the keyboard.");

    u64 last_ms = spike_ms(), next_draw = 0;
    time_t last_wall = time(NULL);
    bool was_focused = true;
    while (appletMainLoop()) {
        padUpdate(&pad);
        u64 now = spike_ms();
        bool focused = appletGetFocusState() == AppletFocusState_InFocus;
        u64 down = focused ? padGetButtonsDown(&pad) : 0;

        // Sleep or a long pause: the monotonic clock stopped (wall clock jumped) or the
        // loop did not run for a while.
        time_t wall = time(NULL);
        long wall_ms = (long)(wall - last_wall) * 1000, mono_ms = (long)(now - last_ms);
        if (wall_ms - mono_ms > JUMP_MS || mono_ms > JUMP_MS) {
            spike_log("standby or pause noticed: wall clock +%ld ms, monotonic +%ld ms", wall_ms, mono_ms);
            if (s.stage == STAGE_TYPING) {
                stop_typing(&s, "standby or pause");
            } else {
                if (s.stage == STAGE_COUNTDOWN) s.stage = STAGE_READY;
                set_message(&s, "The console slept or was paused.",
                            "USB may restart by itself; watch the USB state.");
            }
        }
        last_wall = wall;
        last_ms = now;
        if (focused != was_focused) spike_log("focus %s", focused ? "back" : "lost (HOME or a system screen)");
        was_focused = focused;

        if (down & HidNpadButton_Plus && s.stage != STAGE_TYPING && s.stage != STAGE_COUNTDOWN) break;

        if (s.usb_open) {
            Result rc = usb_keyboard_tick();
            UsbState st;
            if (R_SUCCEEDED(usb_keyboard_state(&st)) && (!s.state_known || st != s.state)) {
                spike_log("usb state %s -> %s", s.state_known ? state_name(s.state) : "-", state_name(st));
                s.state = st;
                s.state_known = true;
            }
            if (R_FAILED(rc)) {
                char code[48];
                format_rc(code, sizeof(code), rc);
                s.last_rc = rc;
                bool unplugged = s.state_known && s.state != UsbState_Configured;
                spike_log("usb error %s, state %s", code, s.state_known ? state_name(s.state) : "?");
                if (s.stage == STAGE_TYPING) stop_typing(&s, "USB error");
                stop_usb(&s, "error");
                start_usb(&s); // a fresh session for the next host, as NXHID does
                if (s.stage != STAGE_NO_USB)
                    set_message(&s, unplugged ? "Cable unplugged or the computer reset USB."
                                              : "USB error: the keyboard was restarted.",
                                "Waiting for a computer again. Note the code shown above.");
            } else if (usb_keyboard_ready()) {
                if (s.enumeration_ms < 0) {
                    s.enumeration_ms = (long)(now - s.usb_started_ms);
                    usb_keyboard_speed(&s.speed);
                    spike_log("keyboard ready: enumerated in %ld ms, speed %s", s.enumeration_ms,
                              speed_name(s.speed));
                }
                if (s.stage == STAGE_WAITING) {
                    s.stage = STAGE_READY;
                    set_message(&s, "Keyboard ready.",
                                "Open a text editor on the computer, click into it, then press A.");
                }
            } else if (s.stage == STAGE_READY || s.stage == STAGE_COUNTDOWN) {
                if (s.stage == STAGE_COUNTDOWN) spike_log("countdown cancelled: keyboard not ready");
                s.stage = STAGE_WAITING;
                set_message(&s, "The computer is not using the keyboard now.",
                            s.state_known && s.state == UsbState_Suspended
                                ? "USB is suspended (the computer sleeps?). Wake it up."
                                : "Waiting for a computer.");
            }
        }

        switch (s.stage) {
        case STAGE_READY:
            if (down & HidNpadButton_A) {
                s.stage = STAGE_COUNTDOWN;
                s.countdown_end_ms = now + COUNTDOWN_MS;
                spike_log("A pressed: countdown %d ms", COUNTDOWN_MS);
            } else if (down & HidNpadButton_X) {
                s.slow = !s.slow;
                spike_log("speed: %s", s.slow ? "slow" : "normal");
            } else if (down & HidNpadButton_Y) {
                spike_log("Y pressed: restart USB");
                stop_usb(&s, "restart");
                start_usb(&s);
            }
            break;
        case STAGE_COUNTDOWN:
            if (down || !focused) {
                spike_log("countdown cancelled (%s)", down ? "button" : "focus lost");
                s.stage = STAGE_READY;
                set_message(&s, "Cancelled: nothing was typed.", "A: try again.");
            } else if (now >= s.countdown_end_ms) {
                typer_start(&s.typer, TYPER_LINE);
                s.stage = STAGE_TYPING;
                s.typing_started_ms = now;
                s.next_report_ms = now;
                spike_log("typing starts (%s)", s.slow ? "slow" : "normal");
            }
            break;
        case STAGE_TYPING:
            if (down || !focused) {
                stop_typing(&s, down ? "button" : "focus lost");
            } else if (now >= s.next_report_ms) {
                uint8_t report[8];
                if (typer_next(&s.typer, report)) {
                    Result rc = usb_keyboard_write(report);
                    if (R_SUCCEEDED(rc)) {
                        typer_delivered(&s.typer);
                        bool held = typer_key_down(&s.typer);
                        s.next_report_ms = spike_ms() + (s.slow && !held ? SLOW_GAP_MS : KEY_HOLD_MS);
                    } else {
                        // The fault is latched; the next tick restarts USB. Detaching
                        // releases every key on the host.
                        char code[48];
                        format_rc(code, sizeof(code), rc);
                        s.last_rc = rc;
                        spike_log("report not delivered: %s", code);
                        stop_typing(&s, "USB error");
                        if (!s.usb_open) start_usb(&s);
                    }
                }
                if (s.stage == STAGE_TYPING && typer_done(&s.typer)) {
                    s.lines_typed++;
                    spike_log("line typed: %zu characters in %lu ms", s.typer.length,
                              (unsigned long)(spike_ms() - s.typing_started_ms));
                    s.stage = STAGE_READY;
                    set_message(&s, "Done: the line was typed once.",
                                "Check it on the computer. A: type it again.");
                }
            }
            break;
        case STAGE_NO_USB:
        case STAGE_WAITING:
            if (down & HidNpadButton_Y) {
                spike_log("Y pressed: restart USB");
                stop_usb(&s, "restart");
                start_usb(&s);
            }
            break;
        }

        if (focused && now >= next_draw) {
            next_draw = now + DRAW_MS;
            draw(&s);
        }
        svcSleepThread(1000000);
    }

    if (s.stage == STAGE_TYPING) stop_typing(&s, "exit");
    if (s.usb_open && usb_keyboard_ready()) {
        // One more all-zero report before leaving, then detach.
        uint8_t zero[8] = {0};
        Result rc = usb_keyboard_write(zero);
        spike_log("exit: release report %s", R_SUCCEEDED(rc) ? "delivered" : "not delivered");
    }
    stop_usb(&s, "exit");
    spike_log("session end: %lu lines typed", (unsigned long)s.lines_typed);
    spike_log_close();
    appletSetAutoSleepDisabled(false);
    consoleExit(NULL);
    return 0;
}
