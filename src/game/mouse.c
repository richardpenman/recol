/* The mouse and its pointer (the resident segment 0a58): the pointer shown, hidden and held while
 * the game draws, the driver's position read, the hot spot, and the rectangle screen_show copies
 * to the screen (its source, clip and origin), with the pointer merged into it.
 *
 * In mode 0x13 the game draws the pointer itself (MOUSE_POINTER_DRAWN): a 16 x 16 image composed
 * over what is under it in the VGA memory past the screen (0xfa00 the background saved, 0xfb00 the
 * pointer composed). Otherwise the mouse driver shows it (int 33h). The routines the driver's
 * callback and the tables at DS:07da jump to (drawing, erasing, merging) stay recompiled. */
#include "game.h"
#include "lift.h"

enum {
    MOUSE_DRIVER_PRESENT = 0x83ac,      /* word: -1 when a mouse driver answered */
    MOUSE_HELD_EVENT = 0x058b,          /* byte: the driver called back while held */
    MOUSE_HELD_X = 0x059c,              /* words: the position it gave then */
    MOUSE_HELD_Y = 0x059e,
    MOUSE_SHIFT_X = 0x0598,             /* bytes: the driver's coordinates shifted right by these */
    MOUSE_SHIFT_Y = 0x0599,
    MOUSE_BUTTONS_PRESSED = 0x92fa,     /* word: or-ed into mouse_state's result */
    MOUSE_HOT_SPOT_Y = 0x0592,
    POINTER_SEGMENT = 0x0586,           /* word: the VGA memory's segment (vga_pixel_address) */
    POINTER_IMAGE_SAVED = 0xfa00,       /* offsets in it: what is under the pointer, */
    POINTER_IMAGE_COMPOSED = 0xfb00,    /* the pointer over it */
    SHOW_SOURCE_SEGMENT = 0x05ac,       /* screen_show's source: segment, offset, row length */
    SHOW_SOURCE_OFFSET = 0x05ae,
    SHOW_SOURCE_WIDTH = 0x05b0,
    SHOW_CLIP_LEFT = 0x05b2,            /* words: the rectangle shown */
    SHOW_CLIP_RIGHT = 0x05b4,
    SHOW_CLIP_TOP = 0x05b6,
    SHOW_CLIP_BOTTOM = 0x05b8,
    SHOW_ORIGIN_X = 0x05ba,             /* words: where in the source it starts */
    SHOW_ORIGIN_Y = 0x05bc,
    SHOW_ORIGIN_OFFSET = 0x05be,        /* y * width + x, and that + the source's offset */
    SHOW_ORIGIN_ADDRESS = 0x05c0,
    SHOW_SCREEN_ADDRESS = 0x05c2,       /* words: vga_pixel_address of the clip's top left (DI, CX) */
    SHOW_SCREEN_COLUMN = 0x05c4,
};

static int pointer_drawn(void) { return data_word(MOUSE_POINTER_DRAWN) != 0; }

/* A near routine of the segment called with every register kept (as the original's pushes). */
static void call_keeping_registers(RecompFn routine)
{
    uint16_t ax = AX, bx = BX, cx = CX, dx = DX, si = SI, di = DI, ds = DS, es = ES;
    call_near_function(routine, 0);
    AX = ax;
    BX = bx;
    CX = cx;
    DX = dx;
    SI = si;
    DI = di;
    DS = ds;
    ES = es;
}

/* One hide undone (the pointer drawn when the count comes back to 0). */
LIFTED_FAR(mouse_pointer_unhide) /* void (void) */
{
    if (pointer_drawn()) {
        uint8_t level = data_byte(MOUSE_POINTER_LEVEL);
        if (level != 0) {
            level++;
            if (level == 0)
                call_keeping_registers(mouse_pointer_draw);
        }
        set_data_byte(MOUSE_POINTER_LEVEL, level);
    } else if (data_word(MOUSE_DRIVER_PRESENT)) {
        AX = 1;
        cpu_int(0x33);
        uint8_t level = data_byte(MOUSE_POINTER_LEVEL);
        AX = (uint16_t)((AX & 0xff00) | level);
        if (level != 0)
            set_data_byte(MOUSE_POINTER_LEVEL, (uint8_t)(level + 1));
    } else
        set_data_byte(MOUSE_POINTER_LEVEL, (uint8_t)AX);
    return_nothing();
}

/* The pointer hidden (erased at the first hide). */
LIFTED_FAR(mouse_pointer_hide) /* void (void) */
{
    if (pointer_drawn()) {
        uint8_t level = data_byte(MOUSE_POINTER_LEVEL);
        set_data_byte(MOUSE_POINTER_LEVEL, (uint8_t)(level - 1));
        if (level == 0)
            call_keeping_registers(mouse_pointer_erase);
    } else if (data_word(MOUSE_DRIVER_PRESENT)) {
        AX = 2;
        cpu_int(0x33);
        set_data_byte(MOUSE_POINTER_LEVEL, (uint8_t)(data_byte(MOUSE_POINTER_LEVEL) - 1));
    }
    return_nothing();
}

LIFTED_FAR(mouse_pointer_set_hot_spot) /* void (int x, int y) */
{
    PUSH(BP);
    BP = SP;
    AX = RW(SS, (uint16_t)(BP + 6)) & 0xf;
    BX = RW(SS, (uint16_t)(BP + 8)) & 0xf;
    set_data_word(MOUSE_HOT_SPOT_X, AX);
    set_data_word(MOUSE_HOT_SPOT_Y, BX);
    BP = POP();
    return_nothing();
}

/* The pointer left where it is while the game draws (the driver's moves kept for the release). */
LIFTED_FAR(mouse_pointer_hold) /* void (void) */
{
    if (pointer_drawn()) {
        set_data_byte(MOUSE_HELD_EVENT, 0);
        set_data_byte(MOUSE_POINTER_HELD, 0xff);
    }
    return_nothing();
}

/* Released: a move made meanwhile is handled now (the pointer drawn there, unless hidden). */
LIFTED_FAR(mouse_pointer_release) /* void (void) */
{
    if (pointer_drawn()) {
        uint8_t level = data_byte(MOUSE_POINTER_LEVEL);
        set_data_byte(MOUSE_POINTER_LEVEL, 0x80);
        BX = (uint16_t)((BX & 0xff00) | level);
        CX = data_word(MOUSE_HELD_X);
        DX = data_word(MOUSE_HELD_Y);
        set_data_byte(MOUSE_POINTER_HELD, 0);
        if (data_byte(MOUSE_HELD_EVENT) && level == 0)
            call_far_function(mouse_event_handler, 0);
        set_data_byte(MOUSE_POINTER_LEVEL, (uint8_t)BX);
    }
    return_nothing();
}

/* The driver's position (CX, DX) shifted to the screen's; kept unless the game draws the pointer. */
LIFTED_NEAR(mouse_store_position) /* void (int x in CX, int y in DX) */
{
    uint16_t x = (uint16_t)(CX >> (data_byte(MOUSE_SHIFT_X) & 0x1f));
    DX = (uint16_t)(DX >> (data_byte(MOUSE_SHIFT_Y) & 0x1f));
    CX = x;
    if (!pointer_drawn()) {
        set_data_word(MOUSE_POINTER_X, CX);
        set_data_word(MOUSE_POINTER_Y, DX);
    }
    return_nothing();
}

/* The pointer's position into *x, *y; the buttons down. */
LIFTED_FAR(mouse_state) /* int (int *x, int *y) */
{
    PUSH(BP);
    BP = SP;
    BX = 0;
    uint16_t x = CX, y = DX;
    if (pointer_drawn()) {
        x = data_word(MOUSE_POINTER_X);
        y = data_word(MOUSE_POINTER_Y);
        CX = x;
        DX = y;
    }
    if (data_word(MOUSE_DRIVER_PRESENT)) {
        AX = 3;
        cpu_int(0x33);
        call_near_function(mouse_store_position, 0);
    }
    if (!pointer_drawn()) {
        x = CX;
        y = DX;
    }
    CX = x;
    DX = y;
    set_data_word(RW(SS, (uint16_t)(BP + 6)), x);
    set_data_word(RW(SS, (uint16_t)(BP + 8)), y);
    AX = (uint16_t)(BX | data_word(MOUSE_BUTTONS_PRESSED));
    BP = POP();
}

LIFTED_FAR(mouse_pointer_hold_if_drawn) /* void (void) */
{
    if (pointer_drawn() && data_byte(MOUSE_POINTER_LEVEL) == 0)
        call_far_function(mouse_pointer_hold, 0);
    return_nothing();
}

/* Rows copied: AH rows of AL bytes from DS:SI to ES:DI, the rows BX and DX apart. */
LIFTED_NEAR(vga_copy_rows) /* void (rows in AH, bytes in AL, DS:SI, ES:DI, strides BX, DX) */
{
    uint8_t rows = AH, bytes = AL;
    do {
        for (uint8_t i = 0; i < bytes; i++)
            WB(ES, (uint16_t)(DI + i), RB(DS, (uint16_t)(SI + i)));
        SI = (uint16_t)(SI + BX);
        DI = (uint16_t)(DI + DX);
    } while (--rows != 0);
    AX = bytes;
    CX = bytes;
}

/* The pointer's image (MOUSE_POINTER_IMAGE, 0xff transparent) over what is under it. */
LIFTED_NEAR(mouse_pointer_compose) /* void (void) */
{
    uint16_t segment = data_word(POINTER_SEGMENT);
    uint8_t value = 0;
    for (uint16_t i = 0; i < 0x100; i++) {
        value = data_byte((uint16_t)(MOUSE_POINTER_IMAGE + i));
        if (value == 0xff)
            value = RB(segment, (uint16_t)(POINTER_IMAGE_SAVED + i));
        WB(segment, (uint16_t)(POINTER_IMAGE_COMPOSED + i), value);
    }
    SI = (uint16_t)(MOUSE_POINTER_IMAGE + 0x100);
    DI = (uint16_t)(POINTER_IMAGE_COMPOSED + 0x100);
    CX = 0;
    AX = (uint16_t)((AX & 0xff00) | value);
}

LIFTED_FAR(screen_show_set_source) /* void (char far *source, int width) */
{
    PUSH(BP);
    BP = SP;
    set_data_word(SHOW_SOURCE_OFFSET, RW(SS, (uint16_t)(BP + 6)));
    set_data_word(SHOW_SOURCE_SEGMENT, RW(SS, (uint16_t)(BP + 8)));
    AX = RW(SS, (uint16_t)(BP + 0xa));
    set_data_word(SHOW_SOURCE_WIDTH, AX);
    BP = POP();
    return_nothing();
}

LIFTED_FAR(screen_show_set_clip) /* void (int left, int top, int right, int bottom) */
{
    PUSH(BP);
    BP = SP;
    uint16_t es = ES, di = DI;
    CX = RW(SS, (uint16_t)(BP + 6));
    set_data_word(SHOW_CLIP_LEFT, CX);
    DX = RW(SS, (uint16_t)(BP + 8));
    set_data_word(SHOW_CLIP_TOP, DX);
    set_data_word(SHOW_CLIP_RIGHT, RW(SS, (uint16_t)(BP + 0xa)));
    AX = RW(SS, (uint16_t)(BP + 0xc));
    set_data_word(SHOW_CLIP_BOTTOM, AX);
    call_far_function(vga_pixel_address, 0);
    set_data_word(SHOW_SCREEN_ADDRESS, DI);
    set_data_word(SHOW_SCREEN_COLUMN, CX);
    DI = di;
    ES = es;
    BP = POP();
    return_nothing();
}

LIFTED_FAR(screen_show_set_origin) /* void (int x, int y) */
{
    PUSH(BP);
    BP = SP;
    BX = RW(SS, (uint16_t)(BP + 6));
    set_data_word(SHOW_ORIGIN_X, BX);
    uint16_t y = RW(SS, (uint16_t)(BP + 8));
    set_data_word(SHOW_ORIGIN_Y, y);
    uint32_t product = (uint32_t)y * data_word(SHOW_SOURCE_WIDTH);
    DX = (uint16_t)(product >> 16);
    AX = (uint16_t)((uint16_t)product + BX);
    set_data_word(SHOW_ORIGIN_OFFSET, AX);
    AX = (uint16_t)(AX + data_word(SHOW_SOURCE_OFFSET));
    set_data_word(SHOW_ORIGIN_ADDRESS, AX);
    BP = POP();
    return_nothing();
}

/* The video mode set, the pointer's surface record (16 x 16 at MOUSE_POINTER_IMAGE), the mouse
 * driver looked for (int 33h's vector set and not an iret; reset; its sensitivity; the buttons
 * waited up), and with `install` the pointer's state reset and its procedures chosen for the mode
 * (in mode 0x13 the game draws it, the driver calling mouse_driver_callback). Whether a driver
 * answered. */
enum {
    MOUSE_POINTER_SURFACE_MODE = MOUSE_POINTER_SURFACE + 8,  /* word: the video mode */
    MOUSE_SEGMENT = 0x0b68,             /* this segment (the driver's callback is in it) */
    MOUSE_DRIVER_CALLBACK_OFFSET = 0x0207,
    MOUSE_SHIFT_FIXED = 0x059a,         /* word: keep the x shift (else 1 in mode 0x13) */
    MOUSE_UNKNOWN_5AB = 0x05ab,         /* byte: 1 when installed */
    MOUSE_PROCEDURES = 0x07da,          /* 5 words: erase, draw, merge, show, redraw (mode 0x13's) */
};

LIFTED_FAR(mouse_initialize) /* int (int install, int video_mode) */
{
    PUSH(BP);
    BP = SP;
    SP = (uint16_t)(SP - 2);
    uint16_t bx = BX, cx = CX, dx = DX, es = ES;
    uint16_t install = RW(SS, (uint16_t)(BP + 6)), mode = RW(SS, (uint16_t)(BP + 8));
    call_far_function(video_set_mode, 2, mode, 0);
    set_data_word(MOUSE_POINTER_SURFACE, 0x10);
    set_data_word(MOUSE_POINTER_SURFACE + 2, 0x10);
    set_data_word(MOUSE_POINTER_SURFACE + 4, MOUSE_POINTER_IMAGE);
    set_data_word(MOUSE_POINTER_SURFACE + 6, DS);
    set_data_word(MOUSE_POINTER_SURFACE_MODE, mode);
    set_data_word(MOUSE_DRIVER_PRESENT, 0);
    set_data_word(MOUSE_POINTER_DRAWN, 0);
    uint16_t present = 0;
    AX = 0x3533;
    cpu_int(0x21);
    if ((ES | BX) && RB(ES, BX) != 0xcf) {
        AX = 0;
        cpu_int(0x33);
        if (AX == 0xffff) {
            AX = 0xf;
            CX = 8;
            DX = 0x18;
            cpu_int(0x33);
            CX = 0xffff;
            do {
                uint16_t count = CX;
                AX = 3;
                cpu_int(0x33);
                CX = (uint16_t)(count - 1);
            } while (CX != 0 && BX != 0);
            present = 0xffff;
        }
    }
    WW(SS, (uint16_t)(BP - 2), present);
    if (install) {
        set_data_word(MOUSE_DRIVER_PRESENT, present);
        set_data_byte(MOUSE_POINTER_LEVEL, 0xff);
        set_data_byte(MOUSE_POINTER_HELD, 0);
        set_data_word(MOUSE_POINTER_X, 0xa0);
        set_data_word(MOUSE_POINTER_Y, 0x64);
        set_data_word(MOUSE_BUTTONS_PRESSED, 0);
        set_data_byte(MOUSE_UNKNOWN_5AB, 1);
        set_data_byte(MOUSE_SHIFT_X, 0);
        set_data_byte(MOUSE_SHIFT_Y, 0);
        uint16_t video = data_word(MOUSE_POINTER_SURFACE_MODE);
        int callback = 1;
        set_data_word(MOUSE_POINTER_DRAWN, 0xffff);
        if (video == 0x13) {
            if (data_word(MOUSE_SHIFT_FIXED) == 0)
                set_data_byte(MOUSE_SHIFT_X, 1);
            static const uint16_t procedures[5] = {0x43a, 0x4cc, 0x682, 0x70f, 0x3fa};
            for (int i = 0; i < 5; i++)
                set_data_word((uint16_t)(MOUSE_PROCEDURES + 2 * i), procedures[i]);
        } else {
            set_data_word(MOUSE_POINTER_DRAWN, 0);
            if (video == 4) {
                set_data_byte(MOUSE_SHIFT_X, 1);
                callback = 0;
            } else if (video <= 3 || video == 7) {
                set_data_byte(MOUSE_SHIFT_X, 3);
                set_data_byte(MOUSE_SHIFT_Y, 3);
            }
        }
        if (callback && present && data_word(MOUSE_POINTER_DRAWN)) {
            ES = MOUSE_SEGMENT;
            DX = MOUSE_DRIVER_CALLBACK_OFFSET;
            CX = 1;
            AX = 0x14;
            cpu_int(0x33);
        }
    }
    AX = data_word(MOUSE_DRIVER_PRESENT);
    ES = es;
    DX = dx;
    CX = cx;
    BX = bx;
    SP = BP;
    BP = POP();
}
