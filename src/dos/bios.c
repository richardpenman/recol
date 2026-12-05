/* The BIOS, the mouse driver and the hardware interrupts for the recompiled program:
 * VGA mode 13h shown through the platform layer, the keyboard (int 9 and int 16h), the
 * mouse (int 33h, with the program's event handler), the timer (int 8 at the rate the program
 * sets the PIT to), and running the program. */
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <time.h>

#include "../platform/platform.h"
#include "cpu.h"
#include "machine.h"
#if defined(RECOL_INDEPENDENT) || defined(RECOL_STANDALONE)
#include "recomp.h"
#else
#include "recomp_layout.h"
#endif
#include "sound.h"
#include "game/render_display.h"
#include "game/system_pointer.h"
#include "game/video.h"

#define BDA 0x0040

static uint32_t next_present, next_check;
static double timer_due;          /* ms of the next timer interrupt */
static int video_mode = 3;
static int in_irq;
long machine_seed = -1;
static uint32_t trace_after;

/* mouse */
static struct {
    int x, y, buttons;          /* in the driver's coordinates */
    int min_x, max_x, min_y, max_y;
    uint16_t handler_mask, handler_seg, handler_off;
    int presses[3], releases[3];
    int press_x[3], press_y[3], release_x[3], release_y[3];
    int visible;
    int16_t mickey_x, mickey_y;
} mouse;

static void dump_calls(void);

void machine_fatal(void)
{
    fprintf(stderr, "recol: stopped (ax=%04x bx=%04x cx=%04x dx=%04x si=%04x di=%04x bp=%04x sp=%04x ds=%04x es=%04x ss=%04x)\n",
            AX, BX, CX, DX, SI, DI, BP, SP, DS, ES, SS);
    dump_calls();
    machine_exit(255);
}

static void dump_calls(void)
{
    fprintf(stderr, "calls in progress (return addresses, innermost first):\n");
    for (int k = ret_sp - 1; k >= 0 && k >= ret_sp - 40; k--)
        fprintf(stderr, "  %04x:%04x\n", ret_stack[k] >> 16, ret_stack[k] & 0xFFFF);
}

void machine_exit(int code)
{
    if (code && getenv("RECOL_TRACE_EXIT"))
        dump_calls();
    const char *dump = getenv("RECOL_DUMP_MEMORY");   /* development: the memory at exit */
    if (dump) {
        FILE *f = fopen(dump, "wb");
        if (f) {
            fwrite(mem, 1, 0x100000, f);
            fclose(f);
        }
    }
    /* the program's end, from however deep in its calls: no unwinding (ASYNCIFY on the web
     * cannot unwind through longjmp) */
    fflush(stdout);
    plat_shutdown();
    exit(code);
}

/* ---- video ---- */
static void present(int pointer_x, int pointer_y);

/* Rows top to bottom (none when top > bottom) and those of another such range. */
static void rows_union(int *top, int *bottom, int other_top, int other_bottom)
{
    if (other_top > other_bottom)
        return;
    if (*top > *bottom) {
        *top = other_top;
        *bottom = other_bottom;
        return;
    }
    if (other_top < *top)
        *top = other_top;
    if (other_bottom > *bottom)
        *bottom = other_bottom;
}

void video_present(void)
{
    uint64_t profile = plat_profile_start();
    present(mouse.x, mouse.y);
    plat_profile_stop("video_present", profile);
}

static void present_frame(int pointer_x, int pointer_y);

/* (the pointer, in the map mode, at pointer_x, pointer_y: the driver's coordinates) */
static void present(int pointer_x, int pointer_y)
{
    if (cine_video_present()) {     /* (a video playing: its frame instead, src/game/video.c) */
        system_pointer_present(0);
        return;
    }
    present_frame(pointer_x, pointer_y);
    /* (normal play: the system's pointer shows the game's, after the frame: at its place and scale) */
    system_pointer_present(video_mode == 0x13);
}

/* (the game's pointer drawn by the map mode's present, unless the system's shows it) */
static void present_frame(int pointer_x, int pointer_y)
{
    uint8_t *screen = plat_screen();
    if (video_mode == 0x13) {
        memcpy(screen, render_pixels_of(mem + 0xA0000), SCREEN_W * SCREEN_H);   /* (the renderer's picture) */
    } else {
        memset(screen, 0, SCREEN_W * SCREEN_H);
    }
    if (vga_dac_dirty) {
        uint8_t rgb[768];
        for (int i = 0; i < 768; i++)
            rgb[i] = (uint8_t)((vga_dac[i] & 63) << 2 | (vga_dac[i] & 63) >> 4); /* as DOSBox */
        plat_set_palette(rgb);
        vga_dac_dirty = 0;
    }
    if (render_presents()) {    /* the HD layer (src/game/hd.c), the renderer's */
        const uint8_t *pixels, *pointer = NULL;
        int width, height, top, bottom, left = 0, pointer_top = 0;
        if (video_mode != 0x13) {
            render_present(screen, SCREEN_W, SCREEN_H, SCREEN_W, NULL, 0, 0, vga_dac);
        } else if (plat_resizable() && wide_display(&pixels, &width, &height, &top, &bottom)) {
            int origin_x = 0, origin_y = 0, view_width, view_height;
            wide_mouse_origin(&origin_x, &origin_y, &view_width, &view_height);
            if (!system_pointer_on())
                pointer = wide_pointer_image((pointer_x >> 1) + origin_x, pointer_y + origin_y, &left, &pointer_top);
            render_present(pixels, width, height, width, pointer, left, pointer_top, vga_dac);
        } else {
            render_present(mem + 0xA0000, SCREEN_W, SCREEN_H, SCREEN_W, NULL, 0, 0, vga_dac);
        }
        return;
    }
    if (!plat_resizable()) {
        plat_present();
        return;
    }
    /* the resizable screen: the map mode's display (with the mouse pointer drawn over it), else
     * the VGA's 320x200 */
    const uint8_t *pixels;
    int width, height;
    int top, bottom;
    if (wide_display(&pixels, &width, &height, &top, &bottom)) {
        pixels = render_pixels_of(pixels);
        /* the display with the pointer drawn over it, kept between presents: only the rows
         * changed since (and those of the pointer, before and now) are copied and shown again */
        static uint8_t *frame;
        static int frame_width, frame_height, pointer_top, pointer_bottom = -1;
        if (width != frame_width || height != frame_height) {
            free(frame);
            frame = malloc((size_t)width * (size_t)height);
            frame_width = frame ? width : 0;
            frame_height = frame ? height : 0;
            top = 0;
            bottom = height - 1;
            pointer_bottom = -1;
        }
        if (frame) {
            rows_union(&top, &bottom, pointer_top, pointer_bottom);
            if (top < 0)
                top = 0;
            if (bottom > height - 1)
                bottom = height - 1;
            if (top <= bottom)
                memcpy(frame + (size_t)top * width, pixels + (size_t)top * width, (size_t)(bottom - top + 1) * width);
            int origin_x = 0, origin_y = 0, view_width, view_height;
            wide_mouse_origin(&origin_x, &origin_y, &view_width, &view_height);
            if (system_pointer_on())
                pointer_top = 0, pointer_bottom = -1;
            else
                wide_draw_pointer(frame, width, height, (pointer_x >> 1) + origin_x, pointer_y + origin_y,
                                  &pointer_top, &pointer_bottom);
            rows_union(&top, &bottom, pointer_top, pointer_bottom);
            plat_present_indexed_rows(frame, width, height, top, bottom);
            return;
        }
    }
    plat_present_indexed(screen, SCREEN_W, SCREEN_H);
}

static void int10(void)
{
    switch (AH) {
    case 0x00:
        video_mode = AL & 0x7F;
        if (video_mode == 0x13 && !(AL & 0x80)) {
            /* the video memory cleared: the picture and the pointer's save-under by the renderer,
             * the rest (where the game keeps palettes: plain memory) here */
            render_display_cleared();
            memset(mem + 0xA0000 + RENDER_DISPLAY_MEMORY, 0, 0x10000 - RENDER_DISPLAY_MEMORY);
        }
        WB(BDA, 0x49, (uint8_t)video_mode);
        break;
    case 0x0F:
        AL = (uint8_t)video_mode;
        AH = video_mode == 0x13 ? 40 : 80;
        BH = 0;
        break;
    case 0x10:
        switch (AL) {
        case 0x10:
            vga_dac[BX * 3 % 768] = DH; vga_dac[(BX * 3 + 1) % 768] = CH; vga_dac[(BX * 3 + 2) % 768] = CL;
            vga_dac_dirty = 1;
            break;
        case 0x12:
            for (int i = 0; i < CX * 3 && BX * 3 + i < 768; i++)
                vga_dac[BX * 3 + i] = RB(ES, (uint16_t)(DX + i)) & 63;
            vga_dac_dirty = 1;
            break;
        case 0x15:
            DH = vga_dac[BX * 3 % 768]; CH = vga_dac[(BX * 3 + 1) % 768]; CL = vga_dac[(BX * 3 + 2) % 768];
            break;
        case 0x17:
            for (int i = 0; i < CX * 3 && BX * 3 + i < 768; i++)
                WB(ES, (uint16_t)(DX + i), vga_dac[BX * 3 + i]);
            break;
        }
        break;
    case 0x12:
        if (BL == 0x10) { BH = 0; BL = 3; CX = 0; }
        break;
    case 0x1A:
        if (AL == 0) { AL = 0x1A; BX = 0x0008; }   /* VGA with colour display */
        break;
    case 0x0E:
        putchar(AL);
        break;
    default:
        break;
    }
}

/* ---- keyboard ---- */
static uint8_t kbd_queue[64];
static int kbd_head, kbd_tail;
static uint8_t port60;
static int shift_state;

void kbd_push_scancode(uint8_t code)
{
    int next = (kbd_tail + 1) % 64;
    if (next != kbd_head) {
        kbd_queue[kbd_tail] = code;
        kbd_tail = next;
    }
}
int kbd_pending(void) { return kbd_head != kbd_tail; }
uint8_t kbd_port60(void) { return port60; }

/* scan code -> ASCII (unshifted, shifted) for the BIOS buffer */
static const char ascii_lo[128] =
    "\0\x1b" "1234567890-=\b\tqwertyuiop[]\r\0asdfghjkl;'`\0\\zxcvbnm,./\0*\0 ";
static const char ascii_hi[128] =
    "\0\x1b" "!@#$%^&*()_+\b\tQWERTYUIOP{}\r\0ASDFGHJKL:\"~\0|ZXCVBNM<>?\0*\0 ";

static void bios_key_buffer_put(uint16_t v)
{
    uint16_t head = RW(BDA, 0x1A), tail = RW(BDA, 0x1C);
    uint16_t next = (uint16_t)(tail + 2);
    if (next >= 0x3E)
        next = 0x1E;
    if (next == head)
        return;
    WW(BDA, tail, v);
    WW(BDA, 0x1C, next);
}

/* The BIOS's int 9: scan code from port 60h into the key buffer. */
static void bios_int9(void)
{
    uint8_t code = port60;
    int release = code & 0x80;
    uint8_t sc = code & 0x7F;
    if (sc == 0x2A || sc == 0x36) {
        shift_state = release ? shift_state & ~(sc == 0x2A ? 2 : 1) : shift_state | (sc == 0x2A ? 2 : 1);
    } else if (sc == 0x1D) {
        shift_state = release ? shift_state & ~4 : shift_state | 4;
    } else if (sc == 0x38) {
        shift_state = release ? shift_state & ~8 : shift_state | 8;
    } else if (!release) {
        uint8_t ch = sc < 128 ? (uint8_t)((shift_state & 3) ? ascii_hi[sc] : ascii_lo[sc]) : 0;
        if ((shift_state & 4) && ch >= 'a' && ch <= 'z')
            ch = (uint8_t)(ch - 'a' + 1);
        if (shift_state & 8)
            ch = 0;
        uint8_t code = sc;
        /* F1-F10 with Alt, Ctrl or Shift have scan codes of their own (Shift-F1: 0x54 ...) */
        if (sc >= 0x3B && sc <= 0x44 && (shift_state & 0x0F))
            code = (uint8_t)(sc - 0x3B + ((shift_state & 8) ? 0x68 : (shift_state & 4) ? 0x5E : 0x54));
        bios_key_buffer_put((uint16_t)(code << 8 | ch));
    }
    WB(BDA, 0x17, (uint8_t)shift_state);
}

static void deliver_key(void)
{
    port60 = kbd_queue[kbd_head];
    kbd_head = (kbd_head + 1) % 64;
    cpu_int(9);
}

static void int16(void)
{
    switch (AH) {
    case 0x00:
    case 0x10:
        while (RW(BDA, 0x1A) == RW(BDA, 0x1C)) {
            cpu_irq_service();
            if (RW(BDA, 0x1A) == RW(BDA, 0x1C))
                machine_wait(5);
        }
        {
            uint16_t head = RW(BDA, 0x1A);
            AX = RW(BDA, head);
            head = (uint16_t)(head + 2);
            if (head >= 0x3E)
                head = 0x1E;
            WW(BDA, 0x1A, head);
        }
        break;
    case 0x01:
    case 0x11: {
        machine_idle_poll();
        cpu_irq_service();
        uint16_t head = RW(BDA, 0x1A);
        int empty = head == RW(BDA, 0x1C);
        if (!empty)
            AX = RW(BDA, head);
        uint16_t f = cpu_get_flags();
        cpu_set_flags((uint16_t)(empty ? f | 0x40 : f & ~0x40));
        break;
    }
    case 0x02:
    case 0x12:
        AL = (uint8_t)shift_state;
        break;
    }
}

/* ---- mouse ---- */
/* Where the mouse is, in the driver's coordinates, and its buttons. */
static void mouse_position(int *driver_x, int *driver_y, int *buttons)
{
    int x, y, b;
    if (!script_mouse(&x, &y, &b))
        plat_mouse(&x, &y, &b);
    int origin_x, origin_y, view_width, view_height;
    if (wide_mouse_origin(&origin_x, &origin_y, &view_width, &view_height)) {
        x -= origin_x;
        y -= origin_y;
        x = x < 0 ? 0 : x >= view_width ? view_width - 1 : x;
        y = y < 0 ? 0 : y >= view_height ? view_height - 1 : y;
    }
    /* the driver's coordinates: x over 0..639 in mode 13h, clipped to the program's range */
    *driver_x = mouse.min_x + x * (mouse.max_x - mouse.min_x + 1) / SCREEN_W;
    *driver_y = mouse.min_y + y * (mouse.max_y - mouse.min_y + 1) / SCREEN_H;
    *buttons = b;
}

static void mouse_update(void)
{
    int nx, ny, b;
    mouse_position(&nx, &ny, &b);
    uint16_t events = 0;
    if (nx != mouse.x || ny != mouse.y) {
        mouse.mickey_x = (int16_t)(mouse.mickey_x + (nx - mouse.x) * 8 / 2);
        mouse.mickey_y = (int16_t)(mouse.mickey_y + (ny - mouse.y) * 8);
        events |= 1;
    }
    mouse.x = nx;
    mouse.y = ny;
    for (int i = 0; i < 2; i++) {
        int was = (mouse.buttons >> i) & 1, is = (b >> i) & 1;
        if (is && !was) {
            mouse.presses[i]++;
            mouse.press_x[i] = nx; mouse.press_y[i] = ny;
            events |= (uint16_t)(i == 0 ? 2 : 8);
        }
        if (!is && was) {
            mouse.releases[i]++;
            mouse.release_x[i] = nx; mouse.release_y[i] = ny;
            events |= (uint16_t)(i == 0 ? 4 : 16);
        }
    }
    mouse.buttons = b & 3;
    if (events & mouse.handler_mask && (mouse.handler_seg || mouse.handler_off)) {
        Cpu saved = cpu;
        AX = events & mouse.handler_mask;
        BX = (uint16_t)mouse.buttons;
        CX = (uint16_t)mouse.x;
        DX = (uint16_t)mouse.y;
        if (plat_resizable()) {
            /* (the resizable screen's map mode: the game's handler, which draws the game's own
             * pointer, is given a place within the 320x200 screen, where drawing it is harmless;
             * the game reads the real position with int 33h function 3) */
            if (CX > 639) CX = 639;
            if (DX > 199) DX = 199;
        }
        SI = (uint16_t)mouse.mickey_x;
        DI = (uint16_t)mouse.mickey_y;
        PUSH(0xFFFF);
        PUSH(0xFFFF);
        cpu_call_far(mouse.handler_seg, mouse.handler_off);
        uint16_t sp = SP;
        (void)sp;
        cpu = saved;
    }
}

static void int33(void)
{
    switch (AX) {
    case 0x00:
    case 0x21:
        memset(&mouse, 0, sizeof mouse);
        mouse.max_x = 639;
        mouse.max_y = 199;
        mouse.x = 320;
        mouse.y = 100;
        AX = 0xFFFF;
        BX = 2;
        break;
    case 0x01: mouse.visible = 1; break;
    case 0x02: mouse.visible = 0; break;
    case 0x03:
        machine_idle_poll();
        BX = (uint16_t)mouse.buttons;
        CX = (uint16_t)mouse.x;
        DX = (uint16_t)mouse.y;
        break;
    case 0x04: mouse.x = (int16_t)CX; mouse.y = (int16_t)DX; break;
    case 0x05:
    case 0x06: {
        int i = BX & 1, press = AX == 5;
        AX = (uint16_t)mouse.buttons;
        BX = (uint16_t)(press ? mouse.presses[i] : mouse.releases[i]);
        CX = (uint16_t)(press ? mouse.press_x[i] : mouse.release_x[i]);
        DX = (uint16_t)(press ? mouse.press_y[i] : mouse.release_y[i]);
        if (press) mouse.presses[i] = 0; else mouse.releases[i] = 0;
        break;
    }
    case 0x07: mouse.min_x = (int16_t)CX; mouse.max_x = (int16_t)DX; break;
    case 0x08: mouse.min_y = (int16_t)CX; mouse.max_y = (int16_t)DX; break;
    case 0x0B:
        CX = (uint16_t)mouse.mickey_x;
        DX = (uint16_t)mouse.mickey_y;
        mouse.mickey_x = mouse.mickey_y = 0;
        break;
    case 0x0C:
        mouse.handler_mask = CX;
        mouse.handler_seg = ES;
        mouse.handler_off = DX;
        break;
    case 0x14: {
        uint16_t m = mouse.handler_mask, s = mouse.handler_seg, o = mouse.handler_off;
        mouse.handler_mask = CX; mouse.handler_seg = ES; mouse.handler_off = DX;
        CX = m; ES = s; DX = o;
        break;
    }
    case 0x15: BX = 64; break;
    case 0x16: case 0x17: break;
    case 0x24: BX = 0x0626; CX = 0x0400; break;
    default: break;
    }
}

/* ---- the timer and the poll ---- */
static double timer_period_ms(void)
{
    uint32_t div = pit_divisor ? pit_divisor : 65536;
    return div * 1000.0 / 1193182.0;
}

/* The BIOS's int 8: count the tick, call int 1Ch. */
static void bios_int8(void)
{
    uint32_t t = (uint32_t)RW(BDA, 0x6C) | (uint32_t)RW(BDA, 0x6E) << 16;
    t++;
    WW(BDA, 0x6C, (uint16_t)t);
    WW(BDA, 0x6E, (uint16_t)(t >> 16));
    /* the diskette motor time-out: programs set it and wait for the tick to count it down */
    if (RB(BDA, 0x40))
        WB(BDA, 0x40, (uint8_t)(RB(BDA, 0x40) - 1));
    cpu_int(0x1C);
}

int cpu_irq_hold;
const char *cpu_irq_hold_owner;
long cpu_irq_hold_polls;

static int vclock;            /* RECOL_VCLOCK */
static double vclock_ms;

uint32_t machine_ms(void) { return vclock ? (uint32_t)vclock_ms : plat_ticks(); }

static double kept_vclock_ms;
void machine_clock_keep(void) { kept_vclock_ms = vclock_ms; }
void machine_clock_restore(void) { vclock_ms = kept_vclock_ms; }

void machine_wait(uint32_t ms)
{
    if (vclock) {
        vclock_ms += ms;
        plat_poll();
    } else {
        plat_delay(ms);
    }
}

void cpu_irq_service(void)
{
    cpu.irq_countdown = 2000;
    if (cpu_irq_hold && !in_irq) {
        /* a checked replacement's call (the clock held) that loops this long waits for the clock
         * (a message timing out, an animation): it would never return */
        if (++cpu_irq_hold_polls > 2000000) {
            fprintf(stderr, "verify %s: waits for the clock while checked (at %04x:%04x): not checkable\n",
                    cpu_irq_hold_owner ? cpu_irq_hold_owner : "?", cpu_where >> 16, cpu_where & 0xFFFF);
            machine_exit(1);
        }
        return;
    }
    if (in_irq)
        return;
    if (vclock)
        vclock_ms += 0.2;   /* 2000 loop iterations of a 386 */
    uint32_t now = machine_ms();
    if (now == next_check)
        return;
    next_check = now;
    in_irq = 1;
    uint32_t host = plat_ticks();   /* the window is updated by the host's clock */
    if ((int32_t)(host - next_present) >= 0) {
        plat_poll();
        if (plat_quit_requested())
            machine_exit(0);
        int sc, down;
        while ((sc = plat_pc_scancode(&down)) >= 0)
            kbd_push_scancode((uint8_t)(down ? sc : sc | 0x80));
        video_present();
        /* the next one 15 ms after this one ended, or later when presenting takes longer (a
         * large window): the game keeps at least half of the time. Counted from the start, a
         * present slower than 15 ms would happen at every check, a few instructions apart, and
         * the game would all but stop (with RECOL_VCLOCK its clock too) */
        uint32_t presented = plat_ticks();
        uint32_t took = presented - host;
        next_present = presented + (took > 15 ? took : 15);
    }
    script_tick(now);
    if (trace_after && now >= trace_after) {
        cpu_trace = 1;
        trace_after = 0;
    }
    if (cpu.iflag) {
        int n = 0;
        while (timer_due <= now && n < 4) {
            timer_due += timer_period_ms();
            n++;
            cpu_int(8);
        }
        if (timer_due < now)
            timer_due = now;
        sound_tick(now);
        if (kbd_pending())
            deliver_key();
        mouse_update();
    }
    in_irq = 0;
}

/* The host's side of cpu_irq_service alone, when it is due: the window's events read (the keys
 * queued for the keyboard), the screen presented with the pointer where the mouse is, and the
 * browser given its turn. For the program's long stretches in C (src/game: the computer players'
 * turns), which do not pass through the interpreter's polls: the pointer moves and the window
 * (the browser's tab) answers meanwhile. Nothing the program sees changes: no interrupt, no
 * clock, no mouse driver state (the next cpu_irq_service passes all that on). */
void machine_host_poll(void)
{
    if (in_irq)
        return;
    uint32_t host = plat_ticks();
    if ((int32_t)(host - next_present) < 0)
        return;
    in_irq = 1;
    plat_poll();
    if (plat_quit_requested())
        machine_exit(0);
    int sc, down;
    while ((sc = plat_pc_scancode(&down)) >= 0)
        kbd_push_scancode((uint8_t)(down ? sc : sc | 0x80));
    int x, y, b;
    mouse_position(&x, &y, &b);
    uint64_t profile = plat_profile_start();
    present(x, y);
    plat_profile_stop("video_present (from C)", profile);
    uint32_t presented = plat_ticks();
    uint32_t took = presented - host;
    next_present = presented + (took > 15 ? took : 15);
    in_irq = 0;
}

void machine_idle_poll(void)
{
    static uint32_t last_ms;
    static int polls;
    if (vclock) {
        vclock_ms += 0.25;  /* a busy-waiting poll */
        return;
    }
    uint32_t now = plat_ticks();
    if (now != last_ms) {
        last_ms = now;
        polls = 0;
        return;
    }
    if (++polls > 20) {
        plat_delay(1);
        polls = 0;
    }
}

/* ---- dispatch ---- */
void machine_interrupt(uint8_t n)
{
    switch (n) {
    case 0x00:
        fprintf(stderr, "recol: divide error\n");
        machine_fatal();
        break;
    case 0x08: bios_int8(); break;
    case 0x09: bios_int9(); break;
    case 0x10: int10(); break;
    case 0x11: AX = 0x0026; break;
    case 0x12: AX = 640; break;
    case 0x15: cpu_set_cf(1); AH = 0x86; break;
    case 0x16: int16(); break;
    case 0x1A:
        if (AH == 0) {
            machine_idle_poll();
            cpu_irq_service();
            CX = RW(BDA, 0x6E);
            DX = RW(BDA, 0x6C);
            AL = 0;
        }
        break;
    case 0x1C: break;
    case 0x21: dos_int21(); break;
    case 0x23: break;
    case 0x24: AL = 3; break;
    case 0x2F: if (AH == 0x43) AL = 0; break;   /* no XMS */
    case 0x33: int33(); break;
    case 0x67: ems_int67(); break;
    default:
        fprintf(stderr, "recol: interrupt %02x (ax=%04x) ignored\n", n, AX);
        break;
    }
}

/* A far call or jump to an original vector (the program chaining to the old handler, with
 * the interrupt's flags pushed): run the built-in handler and return as iret would. */
void machine_builtin_vector(uint16_t n)
{
    machine_interrupt((uint8_t)n);
    RET_IRET();
}

/* A call to the sound driver's code: its C (src/game/sound_drivers.c). */
int machine_foreign_call(uint16_t seg, uint16_t off)
{
    return sound_c_driver_call(seg, off);
}

void bios_init(void)
{
    render_init();
    for (int n = 0; n < 256; n++) {
        WW(0, (uint16_t)(n * 4), (uint16_t)n);
        WW(0, (uint16_t)(n * 4 + 2), BIOS_SEG);
    }
    WW(BDA, 0x10, 0x0026);     /* equipment */
    WW(BDA, 0x13, 640);
    WW(BDA, 0x1A, 0x1E);
    WW(BDA, 0x1C, 0x1E);
    WW(BDA, 0x80, 0x1E);
    WW(BDA, 0x82, 0x3E);
    WB(BDA, 0x49, 3);
    WW(BDA, 0x63, 0x3D4);
    WB(BDA, 0x84, 24);
    memset(&mouse, 0, sizeof mouse);
    mouse.max_x = 639;
    mouse.max_y = 199;
    /* the tick count since midnight (18.2 Hz), as a BIOS starts it */
    {
        time_t t = time(NULL);
        struct tm *tm = localtime(&t);
        uint32_t ticks = (uint32_t)((tm->tm_hour * 3600 + tm->tm_min * 60 + tm->tm_sec) * 1193182.0 / 65536.0);
        if (getenv("RECOL_SEED"))
            ticks = 0;   /* reproducible runs */
        WW(BDA, 0x6C, (uint16_t)ticks);
        WW(BDA, 0x6E, (uint16_t)(ticks >> 16));
    }
    /* the machine id byte at F000:FFFE (an AT) */
    WB(0xF000, 0xFFFE, 0xFC);
}

int machine_run(void)
{
    {
        uint16_t probe = 1;
        if (*(uint8_t *)&probe != 1) {
            fprintf(stderr, "recol: this build needs a little-endian machine\n");
            return 1;
        }
    }
    /* (the all-AI trials, src/game/ai_trial.c, are reproducible: always the virtual clock) */
    vclock = getenv("RECOL_VCLOCK") != NULL || (getenv("RECOL_AI_TRIAL") && atoi(getenv("RECOL_AI_TRIAL")));
    bios_init();
    ports_init();
    sound_init();
    dos_init();
    ems_init();
    script_init();
    cpu_trace = getenv("RECOL_TRACE_CALLS") != NULL;
    if (getenv("RECOL_SEED"))
        machine_seed = atol(getenv("RECOL_SEED")) & 0x7FFF;
    if (getenv("RECOL_TRACE_AFTER"))   /* start the call trace after this many ms */
        trace_after = machine_ms() + (uint32_t)atoi(getenv("RECOL_TRACE_AFTER"));
    if (machine_plain_program)
        machine_enter_program();
    /* the opening (OPENING.EXE in C), then the game; or the game at once (src/dos/programs.c) */
    machine_programs_start();
    return 0;
}

/* The program machine_load loaded, from its entry point: the C run-time's start-up, then its
 * main. Does not return (the program ends with exit, or chains to another: programs.c). */
void machine_enter_program(void)
{
    memset(&cpu, 0, sizeof cpu);
    cpu.ds = cpu.es = PSP_SEG;
    uint16_t entry_seg, entry_off;
    machine_entry(&entry_seg, &entry_off, &cpu.ss, &cpu.sp);
    cpu.iflag = 1;
    cpu.fop = F_EXPL;
    cpu.fexpl = 0x0202;
    cpu.irq_countdown = 2000;
    timer_due = machine_ms();
#if defined(RECOL_STANDALONE)
    /* No VICEROY.EXE and no interpreter: the C run-time's start-up (crt_start), then the program,
     * all in the C of src/game (docs/STANDALONE.md). */
    standalone_resolve();
    cpu_call_far(entry_seg, entry_off);
#elif defined(RECOL_INDEPENDENT)
    /* No recompiled code: the program's own code in the interpreter, with the replacements of
     * src/game at their addresses (the entry, crt_start, among them); a program with no C (the
     * plain programs) runs in the interpreter alone. */
    if (machine_plain_program) {
        cpu_interpret_only = 1;
        interp_run(entry_seg, entry_off);
    } else {
        lift_table_resolve();
        cpu_call_far(entry_seg, entry_off);
    }
#else
    cpu_interpret_only = getenv("RECOL_INTERPRET") != NULL || machine_plain_program;
    if (cpu_interpret_only)   /* everything through the interpreter, the replacements too */
        interp_run(entry_seg, entry_off);
    else
        RECOMP_ENTRY();
#endif
    fprintf(stderr, "recol: the program returned from its entry point\n");
    machine_exit(0);
}
