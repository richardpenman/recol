/* The mouse and its pointer (the resident segment 0a58): the pointer shown, hidden and held while
 * the game draws, the driver's position read, the hot spot, and the rectangle screen_show copies
 * to the screen (its source, clip and origin), with the pointer merged into it.
 *
 * In mode 0x13 the game draws the pointer itself (MOUSE_POINTER_DRAWN): a 16 x 16 image composed
 * over what is under it in the VGA memory past the screen (0xfa00 the background saved, 0xfb00 the
 * pointer composed). Otherwise the mouse driver shows it (int 33h). The driver calls
 * mouse_driver_callback when the mouse moves; the pointer's procedures (tables at DS:07da: erase,
 * draw, merge, show, redraw) are reached by jumps. */
#include "frame.h"
#include "hd.h"
#include "platform/platform.h"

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
        for (uint8_t i = 0; i < bytes; i++) {
            hd_copy(&mem[LIN(ES, DI + i)], &mem[LIN(DS, SI + i)], 1);
            WB(ES, (uint16_t)(DI + i), RB(DS, (uint16_t)(SI + i)));
        }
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
        if (hd_n) {     /* (the HD layer: the image's HD pixels over what is under it) */
            uint8_t *composed = &mem[LIN(segment, POINTER_IMAGE_COMPOSED + i)];
            hd_copy(composed, &mem[LIN(segment, POINTER_IMAGE_SAVED + i)], 1);
            hd_overlay(composed, &mem[LIN(DS, MOUSE_POINTER_IMAGE + i)], 0xff);
        }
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

/* ---- the driver's callback and the pointer drawn by the game (mode 0x13) ----
 *
 * mouse_driver_callback and mouse_event_handler run on a stack of their own (DS:06cc): their
 * pushes and the near calls' return addresses there are the original's. */

enum {
    MOUSE_HANDLER_BUSY = 0x06d2,        /* word: the callback or the handler is running */
    MOUSE_HANDLER_SAVED_SS = 0x06ce,    /* words: the interrupted stack */
    MOUSE_HANDLER_SAVED_SP = 0x06d0,
    MOUSE_HANDLER_STACK_TOP = 0x06cc,
    POINTER_OFFSET = 0x0588,            /* word: vga_pixel_address of the pointer's top left */
    POINTER_COLUMN = 0x058c,            /* word: its CX */
    POINTER_LEFT = 0x0594,              /* words: the top left drawn (the hot spot taken off, at least 0) */
    POINTER_TOP = 0x0596,
    POINTER_ROWS = 0x05a0,              /* words (their low bytes used): the rows and columns drawn */
    POINTER_COLUMNS = 0x05a2,
    POINTER_CLIP_LEFT = 0x05a4,         /* words: the columns and rows cut off at the left and top */
    POINTER_CLIP_TOP = 0x05a6,
    POINTER_IMAGE_START = 0x05a8,       /* word: POINTER_CLIP_TOP * 16 + POINTER_CLIP_LEFT */
    MERGE_ROWS_COLUMNS = 0x05c6,        /* words: what screen_show_merge_pointer saved: the rows and */
    MERGE_SAVED = 0x05c8,               /* columns, the offset of the saved pixels and where they */
    MERGE_SOURCE = 0x05ca,              /* came from in the source */
    MOUSE_POINTER_MERGE_PROC = 0x07de,
    MOUSE_POINTER_SHOW_PROC = 0x07e0,
    MOUSE_POINTER_REDRAW_PROC = 0x07e2,
    MOUSE_POINTER_REDRAW_VGA = 0x03fa,  /* mode 0x13's redraw (within mouse_pointer_redraw) */
    SCREEN_WIDTH = 0x140,
    SCREEN_HEIGHT = 0xc8,
};

/* A routine of this segment called with the original's return address. */
static void near_call_at(RecompFn routine, uint16_t return_offset)
{
    PUSH(return_offset);
    routine();
}
static void far_call_at(RecompFn routine, uint16_t return_offset)
{
    PUSH(MOUSE_SEGMENT);
    PUSH(return_offset);
    routine();
}

/* The pointer moved to (AX: x shifted, DX): erased, drawn there. */
static void handler_move_pointer(void)
{
    PUSH(AX);
    PUSH(DX);
    near_call_at(mouse_pointer_erase, 0x02a7);
    DX = POP();
    CX = POP();
    set_data_word(MOUSE_POINTER_X, CX);
    set_data_word(MOUSE_POINTER_Y, DX);
    near_call_at(mouse_pointer_draw, 0x02b4);
}

/* Entered (AX, DS pushed): 0 when already running (returned), else on the handler's stack with
 * the registers and the flags pushed. */
static int handler_enter(void)
{
    PUSH(AX);
    PUSH(DS);
    AX = DATA_SEGMENT;
    DS = AX;
    uint16_t busy = data_word(MOUSE_HANDLER_BUSY);
    FLAGS(F_SUB16, busy, 0, busy);
    if (busy) {
        DS = POP();
        AX = POP();
        return 0;
    }
    set_data_word(MOUSE_HANDLER_BUSY, 1);
    set_data_word(MOUSE_HANDLER_SAVED_SS, SS);
    set_data_word(MOUSE_HANDLER_SAVED_SP, SP);
    SS = AX;
    SP = MOUSE_HANDLER_STACK_TOP;
    PUSH(BX); PUSH(CX); PUSH(DX); PUSH(ES); PUSH(SI); PUSH(DI); PUSH(BP); PUSH(DS);
    PUSH(cpu_get_flags());
    cpu.df = 0;
    return 1;
}

static void handler_leave(void)
{
    cpu_set_flags(POP());
    DS = POP(); BP = POP(); DI = POP(); SI = POP(); ES = POP(); DX = POP(); CX = POP(); BX = POP();
    SS = data_word(MOUSE_HANDLER_SAVED_SS);
    SP = data_word(MOUSE_HANDLER_SAVED_SP);
    set_data_word(MOUSE_HANDLER_BUSY, 0);
    DS = POP();
    AX = POP();
}

/* The driver's call (CX, DX the position): kept while the pointer is held; else the pointer moved
 * (drawn there if shown, its position kept if hidden). */
LIFTED_FAR(mouse_driver_callback) /* void (int x in CX, int y in DX) */
{
    if (!handler_enter())
        return;
    if (data_byte(MOUSE_POINTER_HELD)) {
        set_data_byte(MOUSE_HELD_EVENT, 0xff);
        set_data_word(MOUSE_HELD_X, CX);
        set_data_word(MOUSE_HELD_Y, DX);
    } else {
        AX = CX;
        CL = data_byte(MOUSE_SHIFT_X);
        AX = (uint16_t)(AX >> (CL & 0x1f));
        uint8_t level = data_byte(MOUSE_POINTER_LEVEL);
        if (level == 0)
            handler_move_pointer();
        else if (level != 0x80) {
            set_data_word(MOUSE_POINTER_X, AX);
            set_data_word(MOUSE_POINTER_Y, DX);
        }
    }
    handler_leave();
}

/* The pointer moved to (CX, DX) (mouse_pointer_release: the move made while it was held). */
LIFTED_FAR(mouse_event_handler) /* void (int x in CX, int y in DX) */
{
    if (!handler_enter())
        return;
    AX = CX;
    CL = data_byte(MOUSE_SHIFT_X);
    AX = (uint16_t)(AX >> (CL & 0x1f));
    handler_move_pointer();
    handler_leave();
}

/* Mode 0x13's redraw: the pointer composed again over what was saved under it and copied to the
 * screen, then released. */
LIFTED_FAR(mouse_pointer_redraw) /* void (void) */
{
    PUSH(ES);
    PUSH(DI);
    PUSH(SI);
    if (!pointer_drawn() || data_byte(MOUSE_POINTER_LEVEL) != 0) {
        SI = POP();
        DI = POP();
        ES = POP();
        return;
    }
    uint16_t procedure = data_word(MOUSE_POINTER_REDRAW_PROC);
    if (procedure != MOUSE_POINTER_REDRAW_VGA) {
        /* (another mode's procedure: jumped to, it returns for this function) */
        cpu_call_near(MOUSE_SEGMENT, procedure);
        SP = (uint16_t)(SP - 4);
        return;
    }
    near_call_at(mouse_pointer_compose, 0x03fd);
    AX = data_word(POINTER_SEGMENT);
    ES = AX;
    DI = data_word(POINTER_OFFSET);
    SI = (uint16_t)(POINTER_IMAGE_COMPOSED + data_word(POINTER_IMAGE_START));
    AH = data_byte(POINTER_ROWS);
    AL = data_byte(POINTER_COLUMNS);
    BX = 0x10;
    DX = SCREEN_WIDTH;
    PUSH(DS);
    DS = ES;
    near_call_at(vga_copy_rows, 0x0420);
    DS = POP();
    far_call_at(mouse_pointer_release, 0x0429);
    SI = POP();
    DI = POP();
    ES = POP();
}

/* The pointer erased (by the mode's procedure, jumped to). */
LIFTED_NEAR(mouse_pointer_erase) /* void (void) */
{
    AX = data_word(POINTER_SEGMENT);
    ES = AX;
    DI = data_word(POINTER_OFFSET);
    cpu_call_near(MOUSE_SEGMENT, data_word(MOUSE_POINTER_ERASE_PROC));
    SP = (uint16_t)(SP - 2);    /* (the procedure returned for this function) */
}

/* Mode 0x13: what was under the pointer put back on the screen (ES:DI). */
LIFTED_NEAR(mouse_pointer_erase_vga) /* void (ES:DI the pointer's top left) */
{
    SI = (uint16_t)(POINTER_IMAGE_SAVED + data_word(POINTER_IMAGE_START));
    AH = data_byte(POINTER_ROWS);
    AL = data_byte(POINTER_COLUMNS);
    BX = 0x10;
    DX = SCREEN_WIDTH;
    PUSH(DS);
    DS = ES;
    near_call_at(vga_copy_rows, 0x0454);
    DS = POP();
    plat_set_pointer_cover(0, 0, 0, 0, NULL, 0);
    hd_pointer_cover(0, 0, 0, 0, NULL, 0);
}

/* The pointer placed with its hot spot at MOUSE_POINTER_X, Y, clipped to the screen, then drawn by
 * the mode's procedure (jumped to). */
LIFTED_NEAR(mouse_pointer_draw) /* void (void) */
{
    CX = 0;
    set_data_word(POINTER_CLIP_LEFT, 0);
    set_data_word(POINTER_CLIP_TOP, 0);
    CX = (uint16_t)(data_word(MOUSE_POINTER_X) - data_word(MOUSE_HOT_SPOT_X));
    DX = (uint16_t)(data_word(MOUSE_POINTER_Y) - data_word(MOUSE_HOT_SPOT_Y));
    if (CX & 0x8000) {
        CX = (uint16_t)-CX;
        set_data_word(POINTER_CLIP_LEFT, CX);
        CX = 0;
    }
    set_data_word(POINTER_LEFT, CX);
    if (DX & 0x8000) {
        DX = (uint16_t)-DX;
        set_data_word(POINTER_CLIP_TOP, DX);
        DX = 0;
    }
    set_data_word(POINTER_TOP, DX);
    AX = 0x10;
    if ((int16_t)DX > SCREEN_HEIGHT - 0x10)
        AX = (uint16_t)(SCREEN_HEIGHT - DX);
    AX = (uint16_t)(AX - data_word(POINTER_CLIP_TOP));
    set_data_word(POINTER_ROWS, AX);
    AX = 0x10;
    if ((int16_t)CX > SCREEN_WIDTH - 0x10)
        AX = (uint16_t)(SCREEN_WIDTH - CX);
    AX = (uint16_t)(AX - data_word(POINTER_CLIP_LEFT));
    set_data_word(POINTER_COLUMNS, AX);
    far_call_at(vga_pixel_address, 0x04bb);
    AX = ES;
    set_data_word(POINTER_SEGMENT, AX);
    set_data_word(POINTER_OFFSET, DI);
    set_data_word(POINTER_COLUMN, CX);
    cpu_call_near(MOUSE_SEGMENT, data_word(MOUSE_POINTER_DRAW_PROC));
    SP = (uint16_t)(SP - 2);
}

/* Mode 0x13: what is under the pointer (ES:DI) saved, the pointer composed over it and copied to
 * the screen. */
LIFTED_NEAR(mouse_pointer_draw_vga) /* void (ES:DI the pointer's top left) */
{
    SI = DI;
    DI = POINTER_IMAGE_SAVED;
    AX = 0x10;
    MUL16(data_word(POINTER_CLIP_TOP));
    AX = (uint16_t)(AX + data_word(POINTER_CLIP_LEFT));
    set_data_word(POINTER_IMAGE_START, AX);
    DI = (uint16_t)(DI + AX);
    AH = data_byte(POINTER_ROWS);
    AL = data_byte(POINTER_COLUMNS);
    BX = SCREEN_WIDTH;
    DX = 0x10;
    PUSH(DS);
    DS = ES;
    near_call_at(vga_copy_rows, 0x04f4);
    DS = POP();
    near_call_at(mouse_pointer_compose, 0x04f8);
    DI = data_word(POINTER_OFFSET);
    SI = (uint16_t)(POINTER_IMAGE_COMPOSED + data_word(POINTER_IMAGE_START));
    AH = data_byte(POINTER_ROWS);
    AL = data_byte(POINTER_COLUMNS);
    DX = SCREEN_WIDTH;
    BX = 0x10;
    PUSH(DS);
    DS = ES;
    near_call_at(vga_copy_rows, 0x0516);
    DS = POP();
    /* (for the screen's edges in a wide window: where the pointer is and what is under it) */
    uint16_t segment = data_word(POINTER_SEGMENT);
    plat_set_pointer_cover(data_word(POINTER_LEFT), data_word(POINTER_TOP), data_byte(POINTER_COLUMNS),
                           data_byte(POINTER_ROWS),
                           &mem[(uint32_t)segment * 16 + POINTER_IMAGE_SAVED + data_word(POINTER_IMAGE_START)], 16);
    hd_pointer_cover(data_word(POINTER_LEFT), data_word(POINTER_TOP), data_byte(POINTER_COLUMNS),
                     data_byte(POINTER_ROWS),
                     &mem[(uint32_t)segment * 16 + POINTER_IMAGE_SAVED + data_word(POINTER_IMAGE_START)], 16);
}

/* Before screen_show copies its rectangle: if the pointer (drawn and shown) overlaps it, the part
 * inside worked out (in the frame) and merged into the source by the mode's procedure (jumped to),
 * which returns -1; else 0. */
LIFTED_FAR(mouse_pointer_hide_if_in_area) /* int (void) */
{
    enum { ROWS = 6, COLUMNS = 8, SOURCE_ROW = 0xa, SOURCE_COLUMN = 0xc, IMAGE_ROW = 2, IMAGE_COLUMN = 4 };
    frame_enter(0x12);
    PUSH(ES);
    PUSH(DI);
    PUSH(SI);
    AX = 0;
    if (pointer_drawn() && data_byte(MOUSE_POINTER_LEVEL) == 0) {
        SI = (uint16_t)(0x10 - data_word(POINTER_CLIP_LEFT));
        DI = (uint16_t)(0x10 - data_word(POINTER_CLIP_TOP));
        CX = data_word(POINTER_LEFT);
        int16_t left = (int16_t)data_word(SHOW_CLIP_LEFT), right = (int16_t)data_word(SHOW_CLIP_RIGHT);
        int16_t top = (int16_t)data_word(SHOW_CLIP_TOP), bottom = (int16_t)data_word(SHOW_CLIP_BOTTOM);
        int inside = 0;
        if ((int16_t)CX <= right) {
            DX = (uint16_t)(CX + SI - 1);
            if ((int16_t)DX >= left) {
                AX = data_word(POINTER_TOP);
                if ((int16_t)AX <= bottom) {
                    BX = (uint16_t)(AX + DI - 1);
                    if ((int16_t)BX >= top)
                        inside = 1;
                }
            }
        }
        if (inside) {
            if ((int16_t)AX < top) {
                AX = (uint16_t)(AX - top);
                BX = AX;
                AX = (uint16_t)-AX;
                set_local_word(IMAGE_ROW, AX);
                BX = (uint16_t)(BX + DI);
                set_local_byte(ROWS, BL);
                set_local_word(SOURCE_ROW, 0);
            } else {
                AX = (uint16_t)(AX - top);
                set_local_word(SOURCE_ROW, AX);
                set_local_word(IMAGE_ROW, 0);
                if ((int16_t)BX > bottom) {
                    BX = (uint16_t)(BX - bottom);
                    AX = (uint16_t)(DI - BX);
                } else {
                    BX = (uint16_t)(BX - bottom);
                    AX = DI;
                }
                set_local_byte(ROWS, AL);
            }
            if ((int16_t)CX < left) {
                CX = (uint16_t)(CX - left);
                DX = CX;
                CX = (uint16_t)-CX;
                set_local_word(IMAGE_COLUMN, CX);
                DX = (uint16_t)(DX + SI);
                set_local_byte(COLUMNS, DL);
                set_local_word(SOURCE_COLUMN, 0);
            } else {
                CX = (uint16_t)(CX - left);
                set_local_word(SOURCE_COLUMN, CX);
                set_local_word(IMAGE_COLUMN, 0);
                if ((int16_t)DX > right) {
                    DX = (uint16_t)(DX - right);
                    CX = (uint16_t)(SI - DX);
                } else {
                    DX = (uint16_t)(DX - right);
                    CX = SI;
                }
                set_local_byte(COLUMNS, CL);
            }
            /* (the procedure ends this function: its pops, leave and return) */
            cpu_call_far(MOUSE_SEGMENT, data_word(MOUSE_POINTER_MERGE_PROC));
            SP = (uint16_t)(SP - 4);
            return;
        }
        AX = 0;
    }
    SI = POP();
    DI = POP();
    ES = POP();
    frame_leave();
}

/* Mode 0x13, jumped to by mouse_pointer_hide_if_in_area (in its frame): the source's pixels under
 * the pointer saved (POINTER_IMAGE_SAVED), the pointer composed over them and copied into the
 * source; -1. */
LIFTED_FAR(screen_show_merge_pointer) /* int (mouse_pointer_hide_if_in_area's frame) */
{
    AX = local_word(0xa);
    MUL16(data_word(SHOW_SOURCE_WIDTH));
    SI = (uint16_t)(local_word(0xc) + AX + data_word(SHOW_ORIGIN_ADDRESS));
    AX = local_word(2);
    MUL16(0x10);
    DI = (uint16_t)(POINTER_IMAGE_SAVED + data_word(POINTER_IMAGE_START) + AX + local_word(4));
    BX = data_word(SHOW_SOURCE_WIDTH);
    DX = 0x10;
    AH = (uint8_t)local_signed_byte(6);
    AL = (uint8_t)local_signed_byte(8);
    PUSH(SI);
    PUSH(DI);
    PUSH(AX);
    CX = data_word(POINTER_SEGMENT);
    ES = CX;
    CX = data_word(SHOW_SOURCE_SEGMENT);
    PUSH(CX);
    PUSH(DS);
    DS = CX;
    near_call_at(vga_copy_rows, 0x06c9);
    DS = POP();
    near_call_at(mouse_pointer_compose, 0x06cd);
    ES = POP();
    AX = POP();
    SI = POP();
    DI = POP();
    set_data_word(MERGE_ROWS_COLUMNS, AX);
    set_data_word(MERGE_SAVED, SI);
    set_data_word(MERGE_SOURCE, DI);
    SI = (uint16_t)(SI + 0x100);
    BX = 0x10;
    DX = data_word(SHOW_SOURCE_WIDTH);
    PUSH(DS);
    CX = data_word(POINTER_SEGMENT);
    DS = CX;
    near_call_at(vga_copy_rows, 0x06f1);
    DS = POP();
    AX = 0xffff;
    SI = POP();
    DI = POP();
    ES = POP();
    frame_leave();
}

/* After screen_show: the source's pixels the pointer was merged into put back (the mode's
 * procedure, jumped to). */
LIFTED_FAR(mouse_pointer_show) /* void (void) */
{
    PUSH(ES);
    PUSH(DI);
    PUSH(SI);
    AX = data_word(MERGE_ROWS_COLUMNS);
    SI = data_word(MERGE_SAVED);
    DI = data_word(MERGE_SOURCE);
    cpu_call_near(MOUSE_SEGMENT, data_word(MOUSE_POINTER_SHOW_PROC));
    SP = (uint16_t)(SP - 4);
}

/* Mode 0x13, jumped to by mouse_pointer_show: the saved rows copied back into the source. */
LIFTED_FAR(screen_show_copy_rows) /* void (rows and columns in AX, saved at SI, source at DI) */
{
    CX = data_word(SHOW_SOURCE_SEGMENT);
    ES = CX;
    BX = 0x10;
    DX = data_word(SHOW_SOURCE_WIDTH);
    PUSH(DS);
    CX = data_word(POINTER_SEGMENT);
    DS = CX;
    near_call_at(vga_copy_rows, 0x0726);
    DS = POP();
    SI = POP();
    DI = POP();
    ES = POP();
}

/* Whether the mouse (MOUSE_X, MOUSE_Y) is in the rectangle. */
LIFTED_FAR_POPPING(mouse_within_bounds, 2) /* int (int left in AX, int top in DX, int right in BX, int bottom) */
{
    PUSH(BP);
    BP = SP;
    CX = data_word(MOUSE_X);
    uint16_t inside = 0;
    if ((int16_t)AX <= (int16_t)CX && (int16_t)BX >= (int16_t)CX) {
        BX = data_word(MOUSE_Y);
        if ((int16_t)DX <= (int16_t)BX && (int16_t)frame_arg(0) >= (int16_t)BX)
            inside = 1;
    }
    AX = inside;
    BP = POP();
}

/* ---- the pointer's image: a sprite drawn into a 16 x 16 surface ---- */

enum {
    POINTER_HOT_SPOT_X = 0x262c,        /* words: the hot spot of the image set last */
    POINTER_HOT_SPOT_Y = 0x262e,
};

/* The new image (the frame's surface record at `image`, its hot spot hot_x, hot_y, also in the
 * frame at hot_x_local, hot_y_local) copied to the pointer's: just redrawn if the hot spot is the
 * same, else the pointer hidden, the hot spot set, and shown again. */
static void pointer_set_image(uint16_t image, int16_t hot_x, int16_t hot_y, uint16_t hot_x_local,
                              uint16_t hot_y_local)
{
    int same = hot_x == (int16_t)data_word(POINTER_HOT_SPOT_X) && hot_y == (int16_t)data_word(POINTER_HOT_SPOT_Y);
    if (same) {
        call_far_function(mouse_pointer_hold_if_drawn, 0);
    } else {
        set_data_word(POINTER_HOT_SPOT_X, U16(hot_x));
        set_data_word(POINTER_HOT_SPOT_Y, U16(hot_y));
        call_far_function(mouse_pointer_hide, 0);
        call_far_function(mouse_pointer_set_hot_spot, 2, local_word(hot_x_local), local_word(hot_y_local));
    }
    AX = 0;
    DX = 0;
    BX = 0x10;
    call_far_function_popping(surface_copy_rectangle, 9, 0x10, data_word(MOUSE_POINTER_SURFACE),
                              data_word(MOUSE_POINTER_SURFACE + 2), data_word(MOUSE_POINTER_SURFACE + 4),
                              data_word(MOUSE_POINTER_SURFACE + 6), local_word(image), local_word((uint16_t)(image - 2)),
                              local_word((uint16_t)(image - 4)), local_word((uint16_t)(image - 6)));
    call_far_function(same ? mouse_pointer_redraw : mouse_pointer_unhide, 0);
}

/* A surface record in the frame (at `record`: height, width, pixels) over the pixels at `pixels`,
 * filled with 0xff (transparent). */
static void frame_surface(uint16_t record, uint16_t size, uint16_t pixels)
{
    set_local_word(record, size);
    set_local_word((uint16_t)(record - 2), size);
    for (uint16_t i = 0; i < 4; i++)
        set_local_byte((uint16_t)(record - 4 - i), 0);
    DI = local_address((uint16_t)(record - 8));
    ES = SS;
    CX = 0;
}

static void frame_surface_fill(uint16_t record, uint16_t pixels)
{
    AX = local_address(pixels);
    set_local_word((uint16_t)(record - 4), AX);
    set_local_word((uint16_t)(record - 6), SS);
    AL = 0xff;
    call_far_function_popping(surface_fill, 4, local_word(record), local_word((uint16_t)(record - 2)), local_address(pixels), SS);
}

/* The pointer's image: sprite `index` of the sheet, drawn into a 17 x 17 surface whose last row and
 * column mark the hot spot (the last row whose column 16 is drawn, the last column whose row 16
 * is). */
LIFTED_FAR_POPPING(mouse_pointer_set_image, 4) /* void (int index in AX, SpriteSet far *sheet) */
{
    enum { INDEX = 0x134, PIXELS = 0x132, SURFACE = 0x10, HOT_Y = 8, HOT_X = 6 };
    frame_enter(PIXELS);
    PUSH(AX);
    PUSH(DI);
    PUSH(SI);
    frame_surface(SURFACE, 0x11, PIXELS);
    frame_surface_fill(SURFACE, PIXELS);
    DX = 0;
    set_local_word(HOT_X, 0);
    set_local_word(HOT_Y, 0);
    AX = local_word(INDEX);
    BX = local_address(SURFACE);
    call_far_function_popping(sprite_draw, 3, 0, frame_arg(0), frame_arg(1));
    set_local_word(2, 0);
    set_local_word(4, local_address(PIXELS) + 0x10);
    uint16_t hot_y = 0, hot_x = 0;
    for (uint16_t i = 0; i < 0x10; i++) {
        if (data_byte((uint16_t)(local_address(PIXELS) + 0x10 + 0x11 * i)) != 0xff)
            hot_y = i;
        if (RB(SS, (uint16_t)(local_address(PIXELS) + 0x110 + i)) != 0xff)
            hot_x = i;
    }
    set_local_word(HOT_Y, hot_y);
    set_local_word(HOT_X, hot_x);
    pointer_set_image(SURFACE, (int16_t)hot_x, (int16_t)hot_y, HOT_X, HOT_Y);
    SI = POP();
    DI = POP();
    frame_leave();
}

/* The pointer's image: sprite `index` of the sheet in a 16 x 16 surface, its hot spot at its
 * middle; with `shadow`, over its silhouette in colour 0 (the sprite drawn 2 pixels to the
 * right). */
LIFTED_FAR_POPPING(mouse_pointer_set_image_centred, 4) /* void (int index in AX, int shadow in DX,
                                                          SpriteSet far *sheet) */
{
    enum { SHADOW = 0x110, INDEX = 0x112, PIXELS = 0x10e, SURFACE = 0xe, SPRITE_X = 4, HOT_X = 6, HOT_Y = 2 };
    frame_enter(PIXELS);
    PUSH(DX);
    PUSH(AX);
    PUSH(DI);
    PUSH(SI);
    frame_surface(SURFACE, 0x10, PIXELS);
    set_local_word(SPRITE_X, 0);
    frame_surface_fill(SURFACE, PIXELS);
    SI = frame_arg(0);
    if (local_word(SHADOW)) {
        AX = local_word(INDEX);
        BX = local_address(SURFACE);
        DX = 0;
        call_far_function_popping(sprite_draw_silhouette, 4, 0, 0, SI, frame_arg(1));
        set_local_word(SPRITE_X, 2);
    }
    AX = frame_arg(1);
    DI = AX;
    AX = local_word(INDEX);
    BX = local_address(SURFACE);
    DX = local_word(SPRITE_X);
    call_far_function_popping(sprite_draw, 3, 0, SI, DI);
    AX = (uint16_t)(local_word(INDEX) * 12);
    ES = DI;
    SI = (uint16_t)(SI + AX);
    AX = (uint16_t)((int16_t)RW(ES, (uint16_t)(SI + 0x3e)) >> 1);
    set_local_word(HOT_X, AX);
    CX = (uint16_t)((int16_t)RW(ES, (uint16_t)(SI + 0x40)) >> 1);
    set_local_word(HOT_Y, CX);
    pointer_set_image(SURFACE, (int16_t)AX, (int16_t)CX, HOT_X, HOT_Y);
    SI = POP();
    DI = POP();
    frame_leave();
}

/* The screen_show settings for the whole screen surface (SCREEN_SURFACE). */
LIFTED_FAR(screen_show_init) /* void (void) */
{
    call_far_function(screen_show_set_source, 3, data_word(SCREEN_SURFACE + 4), data_word(SCREEN_SURFACE + 6),
                      data_word(SCREEN_SURFACE + 2));
    call_far_function(screen_show_set_clip, 4, 0, 0, (uint16_t)(data_word(SCREEN_SURFACE + 2) - 1),
                      (uint16_t)(data_word(SCREEN_SURFACE) - 1));
    call_far_function(screen_show_set_origin, 2, 0, 0);
}
