/* Scripted input and screenshots, for tests: the same commands as the reference harness
 * (harness/refrun.py), so the original and the reconstruction can be driven alike.
 *
 *   RECOL_SCRIPT=script.txt RECOL_SHOTS=outdir recol GAME
 *
 *   wait SECONDS      key NAME[+NAME...]  (X keysym names: Return, space, Left, F1, a ...)
 *   type TEXT         click X Y [right]   move X Y   shot NAME   quit
 *   press X Y         release X Y   (the left button held down, let go: a drag)
 *   screen WxH        (the resizable screen: the window resized to that game screen)
 *   window_mouse X Y  (the system's mouse at the window's pixel X, Y: beside a 320x200 picture
 *                     the game's pointer is taken out of it)
 *   pointer_cover X Y (the platform told that the game's pointer is drawn at X, Y, 16 x 16, colour
 *                     15 under it, as a program that ended with its pointer shown leaves it:
 *                     tests/video_test.py)
 *   pointer NAME      (the system's pointer as it shows the game's, logged on stderr: whether it
 *                     is in use and shown, its size, hot spot and pixels' hash; the image it was
 *                     made from saved as NAME.pointer.bmp)
 */
#include <ctype.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

#include "../platform/platform.h"
#include "cpu.h"
#include "machine.h"
#include "game/render_display.h"

/* (512 until tests/pack_combat.py's paths needed more: a longer script was cut short without a
 * word, and the game then waited for keys that never came) */
#define MAX_LINES 4096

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

static void frames_open(void);
static void sound_log_open(void);

void script_init(void)
{
    frames_open();
    sound_log_open();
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
    char rest[128];
    if (nlines == MAX_LINES && fgets(rest, sizeof rest, f))
        fprintf(stderr, "script: %s has more than %d lines: the rest is not read\n", path, MAX_LINES);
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
                const uint8_t *screen = render_pixels_of(mem + 0xA0000);
                for (int k = 0; k < 64000; k++) vram += screen[k] != 0;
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
        } else if (strcmp(cmd, "window_mouse") == 0) {
            /* the system's mouse at a pixel of the window (beside a 320x200 picture: outside it;
             * the game's pointer stays where the script's mouse is) */
            int x, y;
            if (sscanf(arg, "%d %d", &x, &y) == 2)
                plat_window_mouse(x, y);
            next_ms = now + 250;
        } else if (strcmp(cmd, "pointer_cover") == 0) {
            static uint8_t under[16 * 16];
            int x, y;
            memset(under, 15, sizeof under);
            if (sscanf(arg, "%d %d", &x, &y) == 2)
                plat_set_pointer_cover(x, y, 16, 16, under, 16);
        } else if (strcmp(cmd, "pointer") == 0) {
            /* the system's pointer as it shows the game's (normal play): logged */
            video_present();
            PlatPointerState p;
            plat_system_pointer_state(&p);
            fprintf(stderr, "pointer %s: active %d visible %d size %dx%d hot %d,%d game hot %d,%d n %d image %08x "
                            "pixels %08x\n", arg, p.active, p.visible, p.width, p.height, p.hot_x, p.hot_y,
                    p.game_hot_x, p.game_hot_y, p.n, (unsigned)p.image_hash, (unsigned)p.pixels_hash);
            char path[512];
            snprintf(path, sizeof path, "%s/%s.pointer.bmp", shot_dir, arg);
            plat_save_system_pointer(path);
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

/* ---- the screens of the opening and the closing, tick by tick (tests/verify_opening.py) ----
 *
 * RECOL_FRAMES=file records, each time the program reads its clock and finds a new value, that
 * value and a hash of the screen as it is then (the VGA's 64000 bytes and its palette): a line
 * "clock hash" per value. With RECOL_FRAMES_RAW=file the screens themselves too (the clock, 4
 * bytes, the palette's 768 bytes of 6 bits, the 64000 pixels), for looking at a difference.
 * The C of the programs (src/game/opening.c, closing.c) calls script_frame where it reads its
 * clock; the original's run (RECOL_DOS_PROGRAM, interpreted) at the call of the address
 * RECOL_FRAME_CALL=SEG:OFF (its clock's reading routine, SEG relative to the image) with the clock
 * read at RECOL_FRAME_CLOCK=SEG:OFF (a long, SEG relative to the image). */
uint16_t script_frame_call_seg, script_frame_call_off;
static uint32_t frame_clock_linear;
static FILE *frames_file, *frames_raw;
static int frames_started, frames_any;
static uint32_t frames_last;

static void frames_open(void)
{
    if (frames_started)
        return;
    frames_started = 1;
    const char *path = getenv("RECOL_FRAMES");
    if (!path || !*path)
        return;
    frames_file = fopen(path, "w");
    const char *raw = getenv("RECOL_FRAMES_RAW");
    if (raw && *raw)
        frames_raw = fopen(raw, "wb");
    unsigned seg, off;
    const char *call = getenv("RECOL_FRAME_CALL"), *clock = getenv("RECOL_FRAME_CLOCK");
    if (call && sscanf(call, "%x:%x", &seg, &off) == 2) {
        script_frame_call_seg = (uint16_t)(LOAD_SEG + seg);
        script_frame_call_off = (uint16_t)off;
    }
    if (clock && sscanf(clock, "%x:%x", &seg, &off) == 2)
        frame_clock_linear = (LOAD_SEG + seg) * 16u + off;
}

void script_frame(uint32_t clock)
{
    frames_open();
    if (!frames_file || (frames_any && clock == frames_last))
        return;
    frames_any = 1;
    frames_last = clock;
    uint32_t hash = 2166136261u;
    const uint8_t *screen = render_pixels_of(mem + 0xA0000);     /* (the renderer's picture) */
    for (int i = 0; i < 768; i++)
        hash = (hash ^ (vga_dac[i] & 63)) * 16777619u;
    for (int i = 0; i < 64000; i++)
        hash = (hash ^ screen[i]) * 16777619u;
    fprintf(frames_file, "%u %08x\n", (unsigned)clock, (unsigned)hash);
    fflush(frames_file);
    if (frames_raw) {
        uint8_t head[4] = {(uint8_t)clock, (uint8_t)(clock >> 8), (uint8_t)(clock >> 16), (uint8_t)(clock >> 24)};
        uint8_t dac[768];
        for (int i = 0; i < 768; i++)
            dac[i] = vga_dac[i] & 63;
        fwrite(head, 1, 4, frames_raw);
        fwrite(dac, 1, 768, frames_raw);
        fwrite(screen, 1, 64000, frames_raw);
        fflush(frames_raw);
    }
}

/* RECOL_SOUND_LOG=file: what the program asks of its sound driver (the driver's set-up, its
 * commands, its shutdown), a line each with the clock (as script_frame last had it) and the first
 * three arguments: the C of the programs calls script_sound_log; the original's run logs its calls
 * of the routines RECOL_SOUND_CALLS=init=SEG:OFF,command=SEG:OFF,shutdown=SEG:OFF (SEG relative
 * to the image), from the interpreter. */
int script_sound_calls;
static struct {
    char what[16];
    uint16_t seg, off;
} sound_calls[4];
static FILE *sound_log;
static int sound_log_started;

static void sound_log_open(void)
{
    if (sound_log_started)
        return;
    sound_log_started = 1;
    const char *path = getenv("RECOL_SOUND_LOG");
    if (path && *path)
        sound_log = fopen(path, "w");
    const char *calls = getenv("RECOL_SOUND_CALLS");
    while (sound_log && calls && *calls && script_sound_calls < 4) {
        unsigned seg, off;
        char what[16];
        if (sscanf(calls, "%15[^=]=%x:%x", what, &seg, &off) != 3)
            break;
        strcpy(sound_calls[script_sound_calls].what, what);
        sound_calls[script_sound_calls].seg = (uint16_t)(LOAD_SEG + seg);
        sound_calls[script_sound_calls].off = (uint16_t)off;
        script_sound_calls++;
        calls = strchr(calls, ',');
        if (calls)
            calls++;
    }
}

void script_sound_log(const char *what, uint16_t a, uint16_t b, uint16_t c)
{
    sound_log_open();
    if (!sound_log)
        return;
    fprintf(sound_log, "%u %s %04x %04x %04x\n", (unsigned)frames_last, what, a, b, c);
    fflush(sound_log);
}

/* The original's call of seg:off, after its return address was pushed (interp.c). */
void script_sound_call(uint16_t seg, uint16_t off)
{
    for (int i = 0; i < script_sound_calls; i++)
        if (sound_calls[i].seg == seg && sound_calls[i].off == off)
            script_sound_log(sound_calls[i].what, RW(SS, (uint16_t)(SP + 4)), RW(SS, (uint16_t)(SP + 6)),
                             RW(SS, (uint16_t)(SP + 8)));
}

/* The original's call of its clock's reading routine (interp.c). */
void script_frame_call(void)
{
    const uint8_t *at = mem + frame_clock_linear;
    script_frame(frame_clock_linear ? (uint32_t)at[0] | (uint32_t)at[1] << 8 | (uint32_t)at[2] << 16 |
                                          (uint32_t)at[3] << 24
                                    : 0);
}
