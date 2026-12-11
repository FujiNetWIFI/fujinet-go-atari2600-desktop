/*
 * keyportari_test -- the host keyboard as a KeyPortari (ASCII mode), seen by
 * a program on the console.
 *
 * A 4K image copies SWCHA to $80 on every line, and drives SWCHA bit 7 (the
 * adapter's chip enable) low while $81 is nonzero. Through the session's own
 * key path it checks the bytes the adapter sends and the firmware's quirks:
 * any key going up floats the bus, a key pressed with the chip enable low is
 * dropped until the keyboard repeats it, and with no key held a joystick
 * passes through. Then auto mode: an image tagged "KP" (after the "FUJI"
 * claim) attaches the adapter, an untagged one and a reboot to CONFIG detach
 * it.
 *
 * Copyright (C) 2026 Thomas Cherryhomes
 * SPDX-License-Identifier: GPL-3.0-or-later
 */

#include <stdint.h>
#include <stdio.h>
#include <string.h>
#include <time.h>

#include "a2600debug.h"
#include "a2600session.h"
#include "test_tmpdir.h"

static int failures;
static a2600session *g_s;

static void check(int ok, const char *what)
{
    printf("%s: %s\n", ok ? "ok" : "FAIL", what);
    if (!ok) failures++;
}

static void sleep_ms(int ms)
{
    struct timespec ts = { ms / 1000, (long)(ms % 1000) * 1000000L };
    nanosleep(&ts, NULL);
}

static void frames(int n)
{
    uint64_t until = a2600session_frame_count(g_s) + (uint64_t)n;
    int waited = 0;
    while (a2600session_frame_count(g_s) < until && waited < 10000) {
        sleep_ms(2);
        waited += 2;
    }
}

static uint8_t swcha(void)
{
    uint8_t v = 0;
    a2600debug_read(a2600debug_get(g_s), 0x80, &v, 1);
    return v;
}

/* Wait up to n frames for SWCHA to read `want` */
static int reads(uint8_t want, int n)
{
    int i;
    for (i = 0; i < n; i++) {
        if (swcha() == want) return 1;
        frames(1);
    }
    return swcha() == want;
}

static void key(uint32_t keysym, int down)
{
    a2600session_key(g_s, keysym, down);
}

static void write_image(const char *path, int tagged)
{
    static const uint8_t code[] = {
        0x78, 0xD8, 0xA2, 0xFF, 0x9A,     /* SEI CLD LDX #$FF TXS          */
        0xA9, 0x00, 0x85, 0x81,           /* LDA #0  STA $81               */
        0xA9, 0x02, 0x85, 0x00,           /* frame: LDA #2 STA VSYNC       */
        0x85, 0x02, 0x85, 0x02, 0x85, 0x02,
        0xA9, 0x00, 0x85, 0x00,           /* LDA #0 STA VSYNC              */
        0xA5, 0x81, 0xF0, 0x0C,           /* LDA $81 BEQ input             */
        0xA9, 0x80, 0x8D, 0x81, 0x02,     /* LDA #$80 STA SWACNT           */
        0xA9, 0x00, 0x8D, 0x80, 0x02,     /* LDA #0 STA SWCHA: bit 7 low   */
        0xF0, 0x05,                       /* BEQ lines                     */
        0xA9, 0x00, 0x8D, 0x81, 0x02,     /* input: LDA #0 STA SWACNT      */
        0xA2, 0x00,                       /* lines: LDX #0                 */
        0x85, 0x02,                       /* line: STA WSYNC               */
        0xAD, 0x80, 0x02, 0x85, 0x80,     /* LDA SWCHA STA $80             */
        0xCA, 0xD0, 0xF6,                 /* DEX BNE line                  */
        0x4C, 0x09, 0xF0,                 /* JMP frame                     */
    };
    uint8_t rom[4096];
    FILE *f;

    memset(rom, 0xEA, sizeof rom);
    memcpy(rom, code, sizeof code);
    rom[0xFFC] = 0x00; rom[0xFFD] = 0xF0;
    rom[0xFFE] = 0x00; rom[0xFFF] = 0xF0;
    if (tagged) {
        memcpy(rom + 0xF10, "FUJI", 4);
        memcpy(rom + 0xF1A, "KP", 2);
    }
    f = fopen(path, "wb");
    if (f) {
        fwrite(rom, 1, sizeof rom, f);
        fclose(f);
    }
}

static void keymap(void)
{
    check(a2600session_keyportari_code('a', 0) == 'a', "a is $61");
    check(a2600session_keyportari_code('a', 1) == 'A', "Shift+a is $41");
    check(a2600session_keyportari_code('2', 1) == '@', "Shift+2 is @");
    check(a2600session_keyportari_code('/', 1) == '?', "Shift+/ is ?");
    check(a2600session_keyportari_code(A2600_KEYSYM_UP, 0) == 0x0B, "Up is $0B");
    check(a2600session_keyportari_code(A2600_KEYSYM_RIGHT, 0) == 0x15, "Right is $15");
    check(a2600session_keyportari_code(A2600_KEYSYM_F5, 0) == 0x12, "F5 is $12");
    check(a2600session_keyportari_code(A2600_KEYSYM_F10, 0) == 0x14, "F10 is $14");
    check(a2600session_keyportari_code(A2600_KEYSYM_F12, 0) == 0, "F12 is $00");
    check(a2600session_keyportari_code(A2600_KEYSYM_LCTRL, 0) == 0, "Ctrl is $00");
    check(a2600session_keyportari_code(A2600_KEYSYM_KP_7, 0) == '7', "keypad 7 is 7");
    check(a2600session_keyportari_code(0xffff, 0) == 0x7F, "Delete is $7F");
    check(a2600session_keyportari_code(A2600_KEYSYM_LSHIFT, 0) == -1, "Shift sends nothing");
}

static void manual(void)
{
    check(!a2600session_keyportari_attached(g_s), "an untagged image: not attached");
    check(reads(0xFF, 30), "idle reads $FF");

    a2600session_set_keyportari(g_s, 1);
    check(a2600session_keyportari_attached(g_s), "attached by hand");
    check(a2600session_key_sysaction(g_s, A2600_KEYSYM_ESCAPE) == -1,
          "Escape is no longer Back to CONFIG");
    check(reads(0xFF, 30), "attached, idle still reads $FF");

    key('a', 1);
    check(reads(0xE1, 10), "a held: $61 with bit 7 high");
    key('a', 0);
    check(reads(0xFF, 10), "let go: the bus floats");

    key(A2600_KEYSYM_LSHIFT, 1);
    frames(3);
    check(swcha() == 0xFF, "Shift alone sends nothing");
    key('a', 1);
    check(reads(0xC1, 10), "Shift+a: $41");
    key('a', 0);
    key(A2600_KEYSYM_LSHIFT, 0);
    check(reads(0xFF, 10), "released");

    key(A2600_KEYSYM_LCTRL, 1);
    check(reads(0x80, 10), "Ctrl sends $00");
    key(A2600_KEYSYM_LCTRL, 0);
    check(reads(0xFF, 10), "released");

    key(A2600_KEYSYM_ESCAPE, 1);
    check(reads(0x9B, 10), "Escape reaches the 2600: $1B");
    key(A2600_KEYSYM_ESCAPE, 0);
    check(reads(0xFF, 10), "released");

    /* rollover: the firmware floats the bus on ANY key going up */
    key('a', 1);
    check(reads(0xE1, 10), "a down");
    key('b', 1);
    check(reads(0xE2, 10), "b down over it: $62");
    key('a', 0);
    check(reads(0xFF, 5), "a up while b is held: the bus floats anyway");
    check(reads(0xE2, 60), "the keyboard repeats b: it comes back");
    key('b', 0);
    check(reads(0xFF, 10), "released");

    /* the chip enable: a key pressed while it is low is dropped */
    a2600debug_write(a2600debug_get(g_s), 0x81, 1);
    check(reads(0x7F, 10), "chip enable driven low: bit 7 reads 0, the sticks idle");
    key('c', 1);
    frames(5);
    check(swcha() == 0x7F, "a key pressed with the chip enable low is dropped");
    a2600debug_write(a2600debug_get(g_s), 0x81, 0);
    check(reads(0xFF, 5), "chip enable high again: still nothing on the bus");
    check(reads(0xE3, 60), "the keyboard's repeat brings the held key in");
    key('c', 0);
    check(reads(0xFF, 10), "released");

    /* with no key held, a joystick passes through */
    a2600session_press(g_s, A2600_TARGET_PORT(0, A2600_ACT_JOY_LEFT), 1);
    check(reads(0xBF, 10), "the left stick pushed left passes through");
    a2600session_press(g_s, A2600_TARGET_PORT(0, A2600_ACT_JOY_LEFT), 0);
    check(reads(0xFF, 10), "and lets go");

    a2600session_set_keyportari(g_s, 0);
    check(!a2600session_keyportari_attached(g_s), "detached by hand");
    check(a2600session_key_sysaction(g_s, A2600_KEYSYM_ESCAPE) >= 0,
          "Escape is Back to CONFIG again");
}

/* A load starts a console, and Stella clears every input 0.5 s later */
#define SETTLE 60

static void automatic(const char *tagged, const char *plain)
{
    char line[128];

    a2600session_keyportari_take_event(g_s, NULL, 0);
    check(a2600session_keyportari_auto(g_s), "auto mode is on by default");
    check(a2600session_load_cart(g_s, tagged) == 0, "load the tagged image");
    frames(SETTLE);
    check(a2600session_keyportari_attached(g_s), "a tagged image attaches it");
    check(a2600session_keyportari_take_event(g_s, line, sizeof line) > 0 &&
          strstr(line, "attached") != NULL, "with a toast");
    key('z', 1);
    check(reads(0xFA, 10), "and the keyboard types into it");
    key('z', 0);
    check(reads(0xFF, 10), "released");

    check(a2600session_load_cart(g_s, plain) == 0, "load the untagged image");
    frames(5);
    check(!a2600session_keyportari_attached(g_s), "an untagged image detaches it");
    check(a2600session_keyportari_take_event(g_s, line, sizeof line) > 0 &&
          strstr(line, "detached") != NULL, "with a toast");

    check(a2600session_load_cart(g_s, tagged) == 0, "the tagged image again");
    frames(5);
    check(a2600session_keyportari_attached(g_s), "attached");
    a2600session_reboot_to_config(g_s);
    frames(5);
    check(!a2600session_keyportari_attached(g_s), "back to CONFIG detaches it");

    a2600session_set_keyportari_auto(g_s, 0);
    check(a2600session_load_cart(g_s, tagged) == 0, "auto mode off, the tagged image");
    frames(5);
    check(!a2600session_keyportari_attached(g_s), "it is not attached");
    a2600session_set_keyportari_auto(g_s, 1);
    frames(5);
    check(a2600session_keyportari_attached(g_s), "auto mode back on attaches it");
}

int main(void)
{
    char cfg[512], data[512], tagged[600], plain[600];
    a2600session_paths p;
    a2600session_start_opts o;

    keymap();

    test_tmpdir(cfg, sizeof cfg, "keyportari");
    snprintf(data, sizeof data, "%s-d", cfg);
    test_mkdir(data);
    snprintf(plain, sizeof plain, "%s/echo.bin", data);
    snprintf(tagged, sizeof tagged, "%s/echo-kp.bin", data);
    write_image(plain, 0);
    write_image(tagged, 1);

    memset(&p, 0, sizeof p);
    p.config_dir = cfg; p.data_dir = data; p.fujinet_lib = "";
    g_s = a2600session_new(&p);
    if (!g_s) return 1;

    a2600session_default_opts(g_s, &o);
    o.enable_fujinet = 0; o.enable_audio = 0; o.enable_gamepad = 0;
    o.cart_path = plain;
    if (a2600session_start(g_s, &o) != 0) {
        printf("SKIP: the machine would not start: %s\n", a2600session_last_error(g_s));
        a2600session_free(g_s);
        return 0;
    }
    /* Stella clears every input 0.5 s after a console starts
     * (EventHandler::reset), so a key pressed sooner can be dropped */
    frames(60);

    manual();
    automatic(tagged, plain);

    a2600session_stop(g_s);
    a2600session_free(g_s);
    printf("%d failure(s)\n", failures);
    return failures ? 1 : 0;
}
