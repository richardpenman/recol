/* Scripted input and screenshots, for tests: the same commands as the reference harness
 * (harness/refrun.py), so the original and the reconstruction can be driven alike.
 *
 *   RECOL_SCRIPT=script.txt RECOL_SHOTS=outdir recol GAME
 *
 *   wait SECONDS      key NAME[+NAME...]  (X keysym names: Return, space, Left, F1, a ...)
 *   type TEXT         click X Y [right]   move X Y   shot NAME   quit
 *   press X Y         release X Y   (the left button held down, let go: a drag)
 *   screen WxH        (the resizable screen: the window resized to that game screen)
 */
#include <ctype.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

#include "../platform/platform.h"
#include "cpu.h"
#include "machine.h"

#define MAX_LINES 512

static char lines[MAX_LINES][128];
static int nlines, pos, active;
static uint32_t next_ms;
static const char *shot_dir = ".";
static int mouse_x = 160, mouse_y = 100, mouse_b, release_at = -1;

static const struct { const char *name; int sc; } keys[] = {
    {"Return", 0x1C}, {"KP_Enter", 0x1C}, {"Escape", 0x01}, {"space", 0x39}, {"BackSpace", 0x0E},
    {"Tab", 0x0F}, {"Left", 0x4B}, {"Right", 0x4D}, {"Up", 0x48}, {"Down", 0x50}, {"Home", 0x47},
    {"End", 0x4F}, {"Prior", 0x49}, {"Next", 0x51}, {"Insert", 0x52}, {"Delete", 0x53},
    {"Shift_L", 0x2A}, {"Shift_R", 0x36}, {"Control_L", 0x1D}, {"Alt_L", 0x38},
    {"KP_1", 0x4F}, {"KP_2", 0x50}, {"KP_3", 0x51}, {"KP_4", 0x4B}, {"KP_5", 0x4C}, {"KP_6", 0x4D},
    {"KP_7", 0x47}, {"KP_8", 0x48}, {"KP_9", 0x49}, {"minus", 0x0C}, {"equal", 0x0D}, {"comma", 0x33},
    {"period", 0x34}, {"slash", 0x35}, {"semicolon", 0x27},
    {"F1", 0x3B}, {"F2", 0x3C}, {"F3", 0x3D}, {"F4", 0x3E}, {"F5", 0x3F}, {"F6", 0x40}, {"F7", 0x41},
    {"F8", 0x42}, {"F9", 0x43}, {"F10", 0x44}, {"F11", 0x57}, {"F12", 0x58},
};
static const char letters[] = "qwertyuiop\0\0\0\0asdfghjkl\0\0\0\0\0zxcvbnm";

static int char_scancode(int c, int *shift)
{
    static const char digits[] = "1234567890-=";
    static const char sdigits[] = "!@#$%^&*()_+";
    *shift = 0;
    if (isupper(c)) { *shift = 1; c = tolower(c); }
    for (int i = 0; letters + i < letters + sizeof letters - 1; i++)
        if (letters[i] == c && c) return 0x10 + i;
    for (int i = 0; digits[i]; i++) {
        if (digits[i] == c) return 0x02 + i;
        if (sdigits[i] == c) { *shift = 1; return 0x02 + i; }
    }
    switch (c) {
    case ' ': return 0x39;
    case '.': return 0x34;
    case ',': return 0x33;
    case '\'': return 0x28;
    case '/': return 0x35;
    }
    return -1;
}

static int key_scancode(const char *name)
{
    for (size_t i = 0; i < sizeof keys / sizeof *keys; i++)
        if (strcmp(keys[i].name, name) == 0)
            return keys[i].sc;
    if (strlen(name) == 1) {
        int shift;
        return char_scancode((unsigned char)name[0], &shift);
    }
    return -1;
}

void script_init(void)
{
    const char *path = getenv("RECOL_SCRIPT");
    if (getenv("RECOL_SHOTS"))
        shot_dir = getenv("RECOL_SHOTS");
    if (!path)
        return;
    FILE *f = fopen(path, "r");
    if (!f) {
        fprintf(stderr, "recol: cannot read %s\n", path);
        return;
    }
    while (nlines < MAX_LINES && fgets(lines[nlines], sizeof lines[0], f)) {
        char *s = lines[nlines];
        s[strcspn(s, "\r\n#")] = 0;
        if (*s)
            nlines++;
    }
    fclose(f);
    active = 1;
    next_ms = 0;
}

int script_mouse(int *x, int *y, int *b)
{
    if (!active)
        return 0;
    *x = mouse_x;
    *y = mouse_y;
    *b = mouse_b;
    return 1;
}

/* Called from the interrupt poll with the time in ms. */
void script_tick(uint32_t now)
{
    if (!active)
        return;
    if (release_at >= 0 && (int32_t)(now - (uint32_t)release_at) >= 0) {
        mouse_b = 0;
        release_at = -1;
    }
    if (next_ms == 0)
        next_ms = now;
    while (pos < nlines && (int32_t)(now - next_ms) >= 0) {
        char cmd[16] = "", arg[112] = "";
        sscanf(lines[pos], "%15s %111[^\n]", cmd, arg);
        pos++;
        if (strcmp(cmd, "wait") == 0) {
            next_ms = now + (uint32_t)(atof(arg) * 1000);
        } else if (strcmp(cmd, "key") == 0) {
            char *names[8];
            int n = 0;
            for (char *t = strtok(arg, " +"); t && n < 8; t = strtok(NULL, " +"))
                names[n++] = t;
            for (int i = 0; i < n; i++) {
                int sc = key_scancode(names[i]);
                if (sc < 0) fprintf(stderr, "script: unknown key %s\n", names[i]);
                else kbd_push_scancode((uint8_t)sc);
            }
            for (int i = n - 1; i >= 0; i--) {
                int sc = key_scancode(names[i]);
                if (sc >= 0) kbd_push_scancode((uint8_t)(sc | 0x80));
            }
            next_ms = now + 150;
        } else if (strcmp(cmd, "down") == 0 || strcmp(cmd, "up") == 0) {
            /* a key held down (a modifier the game reads when it takes the next key), let go */
            int sc = key_scancode(arg);
            if (sc < 0) fprintf(stderr, "script: unknown key %s\n", arg);
            else kbd_push_scancode((uint8_t)(cmd[0] == 'd' ? sc : sc | 0x80));
            next_ms = now + 150;
        } else if (strcmp(cmd, "type") == 0) {
            for (char *c = arg; *c; c++) {
                int shift, sc = char_scancode((unsigned char)*c, &shift);
                if (sc < 0) continue;
                if (shift) kbd_push_scancode(0x2A);
                kbd_push_scancode((uint8_t)sc);
                kbd_push_scancode((uint8_t)(sc | 0x80));
                if (shift) kbd_push_scancode(0xAA);
            }
            next_ms = now + 150;
        } else if (strcmp(cmd, "click") == 0 || strcmp(cmd, "move") == 0) {
            char which[16] = "";
            sscanf(arg, "%d %d %15s", &mouse_x, &mouse_y, which);
            if (cmd[0] == 'c') {
                mouse_b = strcmp(which, "right") == 0 ? 2 : 1;
                release_at = (int)(now + 120);
            }
            next_ms = now + 250;
        } else if (strcmp(cmd, "shot") == 0) {
            char path[512];
            video_present();
            snprintf(path, sizeof path, "%s/%s.bmp", shot_dir, arg);
            if (getenv("RECOL_SHOT_INFO")) {
                long dac = 0, vram = 0;
                for (int k = 0; k < 768; k++) dac += vga_dac[k];
                for (int k = 0; k < 64000; k++) vram += mem[0xA0000 + k] != 0;
                fprintf(stderr, "shot %s: DAC sum %ld, %ld non-zero pixels\n", arg, dac, vram);
            }
            if (plat_save_screenshot(path) != 0)
                fprintf(stderr, "script: cannot write %s\n", path);
        } else if (strcmp(cmd, "press") == 0) {
            sscanf(arg, "%d %d", &mouse_x, &mouse_y);
            mouse_b = 1;
            release_at = -1;
            next_ms = now + 250;
        } else if (strcmp(cmd, "release") == 0) {
            sscanf(arg, "%d %d", &mouse_x, &mouse_y);
            mouse_b = 0;
            next_ms = now + 250;
        } else if (strcmp(cmd, "screen") == 0) {
            int width, height;
            if (sscanf(arg, "%dx%d", &width, &height) == 2)
                plat_set_screen_size(width, height);
        } else if (strcmp(cmd, "quit") == 0) {
            machine_exit(0);
        } else {
            fprintf(stderr, "script: unknown command %s\n", cmd);
        }
    }
    if (pos >= nlines && (int32_t)(now - next_ms) >= 0 && getenv("RECOL_SCRIPT_QUIT"))
        machine_exit(0);
}
