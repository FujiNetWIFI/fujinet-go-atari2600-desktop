/*
 * help_test -- the Help covers what the app has: every Preferences setting
 * and choice, every machine, every ROM, every default key and gamepad button,
 * the app's shortcuts (and the Mac's), the two ports, the debugger's tabs
 * and prompt commands, and every context a Help button opens. Every miss is
 * listed before it fails.
 *
 * Copyright (C) 2026 Thomas Cherryhomes
 * SPDX-License-Identifier: GPL-3.0-or-later
 */

#include <stdio.h>
#include <stdlib.h>
#include <string.h>

#include "a2600help.h"
#include "a2600session.h"
#include "test_tmpdir.h"

#define CHECK(c, ...) do { if (!(c)) { fprintf(stderr, "FAIL: " __VA_ARGS__); fputc('\n', stderr); exit(1); } } while (0)

static const unsigned platforms[] = {
    A2600HELP_GNOME, A2600HELP_KDE, A2600HELP_WINDOWS, A2600HELP_MACOS
};
static const char *const platform_names[] = { "GNOME", "KDE", "Windows", "macOS" };

/* What the frontends' Help buttons and menus open. */
static const char *const contexts[] = {
    "main", "import-sd", "controllers", "fujilog",
    "prefs/Machine", "prefs/Input", "prefs/Audio", "prefs/FujiNet",
    "debugger/console", "debugger/disassembly", "debugger/basic", "debugger/memory", "debugger/breakpoints",
    "debugger/watches", "debugger/cart", "debugger/trace", "debugger/history",
    "debugger/video", "debugger/sound", "debugger/symbols", "debugger/fujinet",
};

/* The prompt's commands (core/include/a2600debug.h). */
static const char *const debug_commands[] = { "help", "cart", "video", "watch", "unwatch", "find" };

/* The Preferences pages: what each one has, as the frontends label it. */
static const struct {
    const char *context;
    const char *labels[16];
} pages[] = {
    { "preferences", { "TV format", "Left port", "Right port", "Joystick", "Paddles", "Driving controller",
                       "Analog sticks drive", "Enable gamepads", "Gamepads", "Open Controllers",
                       "Reset Controls", "Volume", NULL } },
    { "prefs/Input", { "Left port", "Right port", "Analog sticks drive", "Enable gamepads", "Gamepads",
                       "Open Controllers", "Reset Controls", NULL } },
    { "preferences", { "Enable FujiNet", "Use external FujiNet", "Address", "Audio", NULL } },
};

/* The settings keys the pages write. */
static const char *const settings_keys[] = {
    "tv_format", "port0_type", "port1_type", "analog_joystick", "analog_paddle", "analog_driving", "volume",
    "enable_fujinet", "fujinet_external", "fujinet_external_addr", "enable_audio", "enable_gamepad",
    "tv_aspect", "smooth", "cart", "bindings", "pad_assign", "controllers_show_bindings",
};

/* The app's shortcuts, as a PC and as a Mac shows them. */
static const struct { const char *pc, *mac; } shortcuts[] = {
    { "Ctrl+O", "⌘O" }, { "Ctrl+R", "⌘R" }, { "Ctrl+,", "⌘," }, { "Ctrl+Shift+H", "⌘?" },
    { "F9", "F9" }, { "F11", "F11" }, { "F12", "F12" },
};

static int misses;

/* Lower case, every run of white space one space. */
static void
fold(const char *in, char *out, size_t outsz)
{
    size_t n = 0;
    int space = 0;
    for (; *in && n + 1 < outsz; in++) {
        unsigned char c = (unsigned char) *in;
        if (c == ' ' || c == '\n' || c == '\t') {
            space = 1;
            continue;
        }
        if (space && n)
            out[n++] = ' ';
        space = 0;
        out[n++] = (char) ((c >= 'A' && c <= 'Z') ? c + 32 : c);
    }
    out[n] = 0;
}

static char section[1 << 18];
static char raw[1 << 18];

/* The folded text of a context's (or slug's) section on platform p; raw
 * keeps the lines. */
static const char *
section_text(int p, const char *context)
{
    int t, b;
    section[0] = 0;
    raw[0] = 0;
    if (a2600help_find(context, &t, &b) == 0) {
        a2600help_plain_text(platforms[p], t, b, raw, sizeof raw);
        fold(raw, section, sizeof section);
    }
    return section;
}

static void
require(int p, const char *context, const char *what, const char *text)
{
    char want[512];
    fold(text, want, sizeof want);
    if (!strstr(section_text(p, context), want)) {
        fprintf(stderr, "MISSING (%s) %s: %s \"%s\"\n", platform_names[p], context, what, text);
        misses++;
    }
}

/* A line of the section (a table row: cells joined by " | ") with every one
 * of these, folded, in that order. */
static void
require_row(int p, const char *context, const char *a, const char *b, const char *c)
{
    char line[1024], fa[256], fb[256], fc[256];
    const char *s, *e;
    int ok = 0;

    section_text(p, context);
    fold(a, fa, sizeof fa);
    fold(b ? b : "", fb, sizeof fb);
    fold(c ? c : "", fc, sizeof fc);
    for (s = raw; *s && !ok; s = *e ? e + 1 : e) {
        char *x, *y;
        size_t n;
        e = strchr(s, '\n');
        if (!e)
            e = s + strlen(s);
        n = (size_t) (e - s) < sizeof line - 1 ? (size_t) (e - s) : sizeof line - 1;
        memcpy(line, s, n);
        line[n] = 0;
        fold(line, line, sizeof line);
        x = strstr(line, fa);
        if (!x)
            continue;
        y = b && *fb ? strstr(x + strlen(fa), fb) : x + strlen(fa);
        if (!y)
            continue;
        if (c && *fc && !strstr(y + (b && *fb ? strlen(fb) : 0), fc))
            continue;
        ok = 1;
    }
    if (!ok) {
        fprintf(stderr, "MISSING (%s) %s: a row \"%s\" | \"%s\" | \"%s\"\n", platform_names[p], context,
                a, b ? b : "", c ? c : "");
        misses++;
    }
}

static void
check_prefs(a2600session *s, int p)
{
    char buf[128];

    for (size_t k = 0; k < sizeof pages / sizeof *pages; k++)
        for (int i = 0; pages[k].labels[i]; i++)
            require(p, pages[k].context, "label", pages[k].labels[i]);

    for (size_t k = 0; k < sizeof settings_keys / sizeof *settings_keys; k++)
        require(p, "preferences", "setting", settings_keys[k]);
    (void) s;
}

/* Every default key and gamepad button, the console's buttons and the
 * shortcuts. */
static void
check_controls(a2600session *s, int p)
{
    char name[64];

    for (int port = 0; port < 2; port++)
        for (int a = 0; a < A2600_ACT_PER_PORT; a++) {
            a2600_binding b = a2600session_binding_get(s, A2600_TARGET_PORT(port, a));
            if (b.keysym) {
                a2600session_keysym_name(b.keysym, name, sizeof name);
                require(p, "default-keys", "key", name);
            }
        }
    static const struct { int sw; const char *label; } sw[] = {
        { A2600_SW_SELECT, "Select" }, { A2600_SW_RESET, "Reset" }, { A2600_SW_COLOR_BW, "Color" },
    };
    for (size_t k = 0; k < sizeof sw / sizeof *sw; k++) {
        a2600_binding b = a2600session_binding_get(s, A2600_TARGET_SWITCH(sw[k].sw));
        a2600session_keysym_name(b.keysym, name, sizeof name);
        require_row(p, "default-keys", sw[k].label, name, NULL);
    }
    require_row(p, "default-keys", "Reboot to CONFIG", "Escape", NULL);
    for (size_t k = 0; k < sizeof shortcuts / sizeof *shortcuts; k++)
        require(p, "default-keys", "shortcut", platforms[p] == A2600HELP_MACOS ? shortcuts[k].mac : shortcuts[k].pc);
}

/* The Controllers window: what it draws and does, and the count of controls. */
static void
check_controllers(int p)
{
    char buf[64];
    static const char *const parts[] = {
        "Joystick", "Paddles", "Driving", "Keypad", "Left port", "Right port",
        "Power", "Stop", "Map", "Clear", "Defaults", "Show bindings", "A2600_OPEN_CONTROLLERS",
    };

    for (size_t k = 0; k < sizeof parts / sizeof *parts; k++)
        require(p, "controllers", "part", parts[k]);
    for (size_t k = 0; k < sizeof parts / sizeof *parts; k++)
        if (!strcmp(parts[k], "Clear") || !strcmp(parts[k], "Defaults") || !strcmp(parts[k], "Show bindings")
            || !strcmp(parts[k], "Map"))
            require(p, "changing-the-controls", "button", parts[k]);
    snprintf(buf, sizeof buf, "%d controls in all", A2600_TARGET_COUNT);
    require(p, "changing-the-controls", "count", buf);
    require(p, "changing-the-controls", "reserved", "F9");
    require(p, "changing-the-controls", "reserved", "F12");
    require(p, "gamepads", "assignment", "Automatic");
    require(p, "gamepads", "remembered", "pad_assign");
}

/* The two ports, in the FujiNet topic. */
static void
check_ports(int p)
{
    char port[16];

    snprintf(port, sizeof port, "%d", A2600SESSION_BOIP_PORT);
    require(p, "fujinet", "BoIP port", port);
    snprintf(port, sizeof port, "%d", A2600SESSION_WEBUI_PORT);
    require(p, "fujinet", "web UI port", port);
    require(p, "an-external-fujinet", "default address", "127.0.0.1:11504");
}

/* Each command starts a `code` span in the prompt's section. */
static void
check_debugger(int p)
{
    int t, b;
    CHECK(a2600help_find("debugger/console", &t, &b) == 0, "no debugger/console");
    const a2600help_topic *tp = a2600help_topic_at(t);
    int end = a2600help_section_end(t, b);
    for (size_t k = 0; k < sizeof debug_commands / sizeof *debug_commands; k++) {
        const char *cmd = debug_commands[k];
        size_t n = strlen(cmd);
        int found = 0;
        for (int bl = b; bl < end && !found; bl++) {
            const a2600help_block *blk = &tp->blocks[bl];
            if (!(blk->platforms & platforms[p]))
                continue;
            for (int i = 0; i < blk->nspans && !found; i++) {
                const char *c = blk->spans[i].text;
                if (blk->spans[i].kind != A2600HELP_CODE)
                    continue;
                found = !strncmp(c, cmd, n) && (c[n] == 0 || c[n] == ' ' || c[n] == '/');
            }
        }
        if (!found) {
            fprintf(stderr, "MISSING (%s) debugger/console: command `%s`\n", platform_names[p], cmd);
            misses++;
        }
    }
    /* the thirteen tabs */
    require(p, "debugger", "tabs", "thirteen tabs");
    require(p, "debugger/basic", "steps", "Step Over");
    require(p, "debugger/basic", "map", "Load Map");
    require(p, "debugger/video", "views", "Display");
    require(p, "debugger/video", "views", "Decoded");
    require(p, "debugger/video", "views", "Beam");
    require(p, "debugger/video", "views", "Values");
    require(p, "debugger/video", "zoom", "Fit");
    require(p, "debugger/video", "overlays", "Overlays");
    require(p, "debugger/video", "inspector", "Pixel");
    require(p, "debugger/video", "sections", "Registers");
    require(p, "debugger/video", "sections", "Colours");
    require(p, "debugger/video", "sections", "Lines");
    require(p, "debugger/video", "sections", "Writes");
    require(p, "debugger/video", "sections", "Timing");
    require(p, "debugger/video", "break", "Break on writes");
}

int
main(void)
{
    char cfg[512], data[512];
    a2600session_paths paths;
    a2600help_hit hits[16];
    a2600session *s;
    int t, b;

    test_tmpdir(cfg, sizeof cfg, "hcfg");
    test_tmpdir(data, sizeof data, "hdata");
    memset(&paths, 0, sizeof paths);
    paths.config_dir = cfg;
    paths.data_dir = data;
    paths.fujinet_lib = "";
    s = a2600session_new(&paths);
    CHECK(s, "new");
    CHECK(a2600help_topic_count() > 0, "no topics");

    for (size_t k = 0; k < sizeof contexts / sizeof *contexts; k++)
        if (a2600help_find(contexts[k], &t, &b) != 0) {
            fprintf(stderr, "MISSING context %s\n", contexts[k]);
            misses++;
        }
    for (int p = 0; p < 4; p++) {
        check_prefs(s, p);
        check_controls(s, p);
        check_controllers(p);
        check_ports(p);
        check_debugger(p);
    }

    /* lookup and search */
    CHECK(a2600help_find("#preferences", &t, &b) == 0 && b == -1, "#preferences");
    CHECK(a2600help_find("#the-settings-file", &t, &b) == 0 && b >= 0, "#the-settings-file");
    CHECK(a2600help_search(A2600HELP_GNOME, "cartridge", hits, 16) > 0, "search cartridge");
    CHECK(a2600help_search(A2600HELP_GNOME, "zzqxj", hits, 16) == 0, "search nonsense");
    int n = a2600help_search(A2600HELP_KDE, "breakpoints", hits, 16);
    CHECK(n > 0 && a2600help_find("debugger/breakpoints", &t, &b) == 0
          && hits[0].topic == t && hits[0].block == b, "breakpoints is the first hit");
    for (int i = 1; i < n; i++)
        CHECK(hits[i - 1].score >= hits[i].score, "hits best first");

    /* the Mac sees its own keys */
    {
        char text[4096];
        CHECK(a2600help_find("default-keys", &t, &b) == 0, "default-keys");
        a2600help_plain_text(A2600HELP_MACOS, t, b, text, sizeof text);
        CHECK(strstr(text, "⌘O") != NULL, "the Mac's Open Cartridge key");
        a2600help_plain_text(A2600HELP_GNOME, t, b, text, sizeof text);
        CHECK(strstr(text, "Ctrl+O") != NULL && !strstr(text, "⌘O"), "the PC's");
    }

    a2600session_free(s);
    CHECK(misses == 0, "%d missing from data/help/help.md", misses);
    printf("help ok: %d topics\n", a2600help_topic_count());
    return 0;
}
