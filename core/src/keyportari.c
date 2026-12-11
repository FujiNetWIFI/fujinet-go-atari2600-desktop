/*
 * keyportari -- the host keyboard as Al-Nafuur's KeyPortari
 * (github.com/Al-Nafuur/KeyPortari, MIT) in its 7-bit ASCII mode.
 *
 * The adapter turns PS/2 scan codes into one byte with its own US keymap
 * (PS2Keymaps.cpp, firmware v1.2.1), and so does this: by physical key, the
 * keysyms every frontend already sends, with Shift tracked here. What the
 * firmware does is kept, quirks included, so a 2600 program tested here
 * works on the real adapter:
 *   - every key goes down as its code, Ctrl, Alt, CapsLock, Insert, F7-F9,
 *     F12 and ScrollLock as $00; Shift and AltGr send nothing;
 *   - any key going up floats the bus, even while another is held;
 *   - the keyboard repeats the last key pressed while it is held, which
 *     Stella's KeyPortari models in machine time from the event below.
 *
 * One Stella event carries it (KeyPortari.hxx): bits 0-7 the repeating
 * key's code + 1 (0 = none), bit 8 set for a key going down, bits 9-30 a
 * count of every change.
 *
 * Copyright (C) 2026 Thomas Cherryhomes
 * SPDX-License-Identifier: GPL-3.0-or-later
 */
#include <string.h>

#include "session_internal.h"

/* The firmware's special keys (PS2Keymaps.h); 0 is a key it sends as NUL */
enum {
    KP_TAB = 9, KP_ENTER = 13, KP_BACKSPACE = 8, KP_ESC = 27,
    KP_DELETE = 127, KP_HOME = 2, KP_END = 3, KP_PAGEUP = 25,
    KP_PAGEDOWN = 26, KP_UP = 11, KP_LEFT = 4, KP_DOWN = 10, KP_RIGHT = 21,
};

/* The US layout's shifted punctuation and digits, as PS2Keymaps.cpp */
static int shifted(uint32_t k)
{
    static const char plain[] = "1234567890-=[]\\;'`,./";
    static const char shift[] = "!@#$%^&*()_+{}|:\"~<>?";
    const char *p;

    if (k >= 'a' && k <= 'z') return (int)(k - 'a' + 'A');
    p = (k > 0 && k < 0x80) ? strchr(plain, (int)k) : NULL;
    return p ? shift[p - plain] : (int)k;
}

/* The byte the adapter sends for a key, or -1 for one it ignores (Shift,
 * AltGr, and keys a PS/2 keyboard doesn't have) */
static int code_for(uint32_t k, int shift)
{
    if ((k >= 'a' && k <= 'z') || (k >= '0' && k <= '9') ||
        (k > 0 && k < 0x80 && strchr("-=[]\\;'`,./", (int)k)))
        return shift ? shifted(k) : (int)k;
    if (k == '#') return shift ? '|' : '\\';  /* ISO #~: the backslash key */
    if (k == '<') return 0;                   /* ISO \|: not in the keymap */

    switch (k) {
    case A2600_KEYSYM_SPACE:     return ' ';
    case A2600_KEYSYM_TAB:       return KP_TAB;
    case A2600_KEYSYM_RETURN:
    case A2600_KEYSYM_KP_ENTER:  return KP_ENTER;
    case A2600_KEYSYM_BACKSPACE: return KP_BACKSPACE;
    case A2600_KEYSYM_ESCAPE:    return KP_ESC;
    case 0xffff:                 return KP_DELETE;
    case 0xff50:                 return KP_HOME;
    case 0xff57:                 return KP_END;
    case 0xff55:                 return KP_PAGEUP;
    case 0xff56:                 return KP_PAGEDOWN;
    case A2600_KEYSYM_UP:        return KP_UP;
    case A2600_KEYSYM_DOWN:      return KP_DOWN;
    case A2600_KEYSYM_LEFT:      return KP_LEFT;
    case A2600_KEYSYM_RIGHT:     return KP_RIGHT;
    case A2600_KEYSYM_F1: case A2600_KEYSYM_F2: case A2600_KEYSYM_F3:
    case A2600_KEYSYM_F4: case A2600_KEYSYM_F5: case A2600_KEYSYM_F6:
        return 14 + (int)(k - A2600_KEYSYM_F1);
    case A2600_KEYSYM_F10:       return 20;
    case A2600_KEYSYM_F11:       return 22;
    case A2600_KEYSYM_F7: case A2600_KEYSYM_F8: case A2600_KEYSYM_F9:
    case A2600_KEYSYM_F12:
    case A2600_KEYSYM_LCTRL: case A2600_KEYSYM_RCTRL: case A2600_KEYSYM_LALT:
    case 0xffe5 /* Caps_Lock */: case 0xff7f /* Num_Lock */:
    case 0xff14 /* Scroll_Lock */: case 0xff63 /* Insert */:
        return 0;
    /* the keypad's own keys, whatever Num Lock says */
    case A2600_KEYSYM_KP_MULTIPLY: return '*';
    case A2600_KEYSYM_KP_DIVIDE:   return '/';
    case A2600_KEYSYM_KP_PERIOD:   return '.';
    case 0xffad /* KP_Subtract */: return '-';
    case 0xffab /* KP_Add */:      return '+';
    default:
        if (k >= A2600_KEYSYM_KP_0 && k <= A2600_KEYSYM_KP_9)
            return '0' + (int)(k - A2600_KEYSYM_KP_0);
        return -1;
    }
}

int a2600session_keyportari_code(uint32_t keysym, int shift)
{
    return code_for(keysym, shift);
}

static void send(a2600session *s, int make)
{
    int32_t v;
    s->kp_seq = (s->kp_seq + 1) & 0x3FFFFF;
    v = (int32_t)(s->kp_seq << 9) | (make ? 0x100 : 0) |
        (s->kp_repeat ? s->kp_repeat_code + 1 : 0);
    session_keyportari_value(s, v);
}

static int key_locked(a2600session *s, uint32_t keysym, int down)
{
    int i, code;

    if (keysym == A2600_KEYSYM_LSHIFT || keysym == A2600_KEYSYM_RSHIFT) {
        unsigned bit = keysym == A2600_KEYSYM_LSHIFT ? 1u : 2u;
        s->kp_shift = down ? (s->kp_shift | bit) : (s->kp_shift & ~bit);
        return 1;
    }
    if (keysym == A2600_KEYSYM_RALT)   /* AltGr: the US keymap has no layer */
        return 1;

    code = code_for(keysym, s->kp_shift != 0);
    if (code < 0)
        return 0;

    for (i = 0; i < s->kp_nheld && s->kp_held[i] != keysym; i++)
        ;
    if (down) {
        if (i < s->kp_nheld)           /* the host's auto-repeat */
            return 1;
        if (s->kp_nheld < (int)(sizeof s->kp_held / sizeof s->kp_held[0]))
            s->kp_held[s->kp_nheld++] = keysym;
        s->kp_repeat = keysym;
        s->kp_repeat_code = code;
        send(s, 1);
        return 1;
    }
    if (i == s->kp_nheld)              /* went down before it was attached */
        return 1;
    memmove(&s->kp_held[i], &s->kp_held[i + 1],
            (size_t)(s->kp_nheld - i - 1) * sizeof s->kp_held[0]);
    s->kp_nheld--;
    /* the keyboard stops repeating when its repeating key goes up */
    if (s->kp_repeat == keysym)
        s->kp_repeat = 0;
    send(s, 0);
    return 1;
}

int keyportari_key(a2600session *s, uint32_t keysym, int down)
{
    int taken;
    pthread_mutex_lock(&s->kp_mtx);
    taken = key_locked(s, keysym, down);
    pthread_mutex_unlock(&s->kp_mtx);
    return taken;
}

void keyportari_release_all(a2600session *s)
{
    int was;
    pthread_mutex_lock(&s->kp_mtx);
    was = s->kp_nheld || s->kp_repeat;
    s->kp_nheld = 0;
    s->kp_repeat = 0;
    s->kp_shift = 0;
    if (was)
        send(s, 0);
    pthread_mutex_unlock(&s->kp_mtx);
}

int a2600session_image_wants_keyportari(const uint8_t *image, size_t len)
{
    /* the claim, then the tag, in the image's top 2K: "FUJI" at $1F10 and
     * "KP" at $1F1A (fuji_mailbox.h FN_R_CLAIM, FN_IMG_KEYPORTARI) */
    const uint8_t *top;
    if (!image || len < 0x800 || (len & 0x7FF))
        return 0;
    top = image + len - 0x800;
    return memcmp(top + 0x710, "FUJI", 4) == 0 && memcmp(top + 0x71A, "KP", 2) == 0;
}
