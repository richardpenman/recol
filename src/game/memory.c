/* Memory, arenas and surfaces (overlay 31).
 *
 * Blocks come from the upper memory blocks XMS gives (segments from 0xa000) when one is big
 * enough, otherwise from DOS; the sizes are longs (DX:AX) and the blocks far pointers (offset 0).
 * Statistics of the free memory are kept for the debug screens.
 *
 * An arena is a block handed out piece by piece, never freed piecewise (the sprite sheets, the
 * string table, the messages): a record of 0x12 bytes (Arena below).
 *
 * The screen under a pull-down menu or a message is saved in a surface in memory
 * (PRESERVED_SURFACE) or, when there is not enough, in a temporary file. */
#include "game.h"
#include "lift.h"

enum {
    MEMORY_DEFAULT_NAME = 0x2674,       /* the name memory_allocate gives (unused but passed along) */
    MEMORY_FIRST_STATS_DOS = 0x264d,    /* byte: the first DOS free size was recorded */
    MEMORY_FIRST_STATS_UPPER = 0x264e,  /* byte: the first UMB free size was recorded */
    MEMORY_LAST_FAILED = 0x264f,        /* byte: the last allocation failed */
    MEMORY_LAST_REQUEST = 0x2652,       /* longs: the last size asked for, */
    MEMORY_LAST_DOS_FREE = 0x2656,      /*   the largest DOS block then, */
    MEMORY_LAST_UPPER_FREE = 0x265a,    /*   the largest UMB then, */
    MEMORY_FIRST_DOS_FREE = 0x265e,     /*   the largest DOS block at the first allocation, */
    MEMORY_LEAST_DOS_FREE = 0x2662,     /*   the least it has been after an allocation, */
    MEMORY_FIRST_UPPER_FREE = 0x2666,   /*   the same for the UMBs */
    MEMORY_LEAST_UPPER_FREE = 0x266a,
    MEMORY_FREE_HOOK = 0x266e,          /* far pointer: called after a block is freed (0: none) */
    MEMORY_IN_HOOK = 0x2672,            /* word: 1 while the hook runs */
    UPPER_MEMORY_SEGMENT = 0xa000,      /* blocks from here are XMS upper memory blocks */
    PRESERVED_SURFACE_NAME = 0x2618,    /* "$preserv" */
    PRESERVED_SURFACE_KEPT = 0x2622,    /* word: surface_restore_area keeps the surface (and passes
                                           it to surface_area_read_temp_file) */
    ERROR_NO_MEMORY_FOR_ARENA = 0xffc4, /* error_report's codes */
    ERROR_ARENA_FULL = 0xffc3,
};

/* An arena record (far). */
enum {
    ARENA_ID = 0x00,        /* byte: reported in the errors */
    ARENA_OWNS_BLOCK = 0x01,/* byte: arena_create allocated the block (arena_free frees it) */
    ARENA_BLOCK = 0x02,     /* far pointer */
    ARENA_NEXT = 0x06,      /* far pointer: the next piece (only its offset advances) */
    ARENA_SIZE = 0x0a,      /* long: the block's size (arena_shrink: what is used) */
    ARENA_FREE = 0x0e,      /* long: what is left */
};

/* Surface records (near): +0 the height, +2 the width, +4 the pixels (far). */
enum { SURFACE_HEIGHT = 0, SURFACE_WIDTH = 2, SURFACE_PIXELS = 4 };

static uint32_t data_long(uint16_t at) { return data_word(at) | (uint32_t)data_word((uint16_t)(at + 2)) << 16; }
static void set_data_long(uint16_t at, uint32_t v)
{
    set_data_word(at, (uint16_t)v);
    set_data_word((uint16_t)(at + 2), (uint16_t)(v >> 16));
}
static uint32_t result_long(void) { return AX | (uint32_t)DX << 16; }
static uint32_t arg_long(int n) { return arg_far(n) | (uint32_t)arg_far(n + 1) << 16; }

/* A size in paragraphs as the originals work it out: (size >> 4) + 1. */
static uint16_t paragraphs(uint32_t size) { return (uint16_t)(((int32_t)size >> 4) + 1); }

/* INT 21h function 4Ah (resize the block at segment): AX -1 on failure, else 0 (as the
 * originals turn the carry flag into AX). */
static uint16_t dos_resize(uint16_t segment, uint16_t size_in_paragraphs)
{
    ES = segment;
    BX = size_in_paragraphs;
    AX = (uint16_t)(0x4a00 | (size_in_paragraphs & 0xff));
    cpu_int(0x21);
    return CF() ? 0xffff : 0;
}

/* The largest block DOS could give (asking for 1 MB, which fails and says it). */
static uint32_t largest_dos_block(void)
{
    AX = (uint16_t)(0x4800 | (AX & 0xff));
    BX = 0xffff;
    cpu_int(0x21);
    return (uint32_t)BX << 4;
}

static uint32_t largest_upper_block(void)
{
    call_far_function(xms_largest_upper_block, 0);
    return result_long();
}

/* ---- memory ---- */

static void call_hook(uint16_t offset, uint16_t segment)
{
    if (!(offset | segment))
        return;
    set_data_word(MEMORY_IN_HOOK, 1);
    /* (called as the original does, with its BP saved below the far pointer) */
    PUSH(BP);
    PUSH(0);
    PUSH(0);
    cpu_call_far(segment, offset);
    SP = (uint16_t)(SP + 2);
    set_data_word(MEMORY_IN_HOOK, 0);
}

static void memory_call_hook_body(void) { call_hook(arg_far(0), arg_far(1)); }
LIFTED_FAR(memory_call_hook) /* void (void (far *hook)(void)) */ { memory_call_hook_body(); }
LIFTED_FAR(memory_call_hook_alias) { memory_call_hook_body(); }

/* A block of `size` bytes (DX:AX; the name is not used): from the upper memory blocks if the
 * largest is big enough, else from DOS. 0 when there is no memory (MEMORY_LAST_FAILED). The DOS
 * calls get the registers the original's have. */
static void memory_allocate_named_body(void)
{
    uint32_t size = result_long();
    uint32_t block = 0;
    CX = 0;
    if ((int32_t)size > 0) {
        uint32_t dos_free = largest_dos_block();
        uint32_t upper_free = largest_upper_block();
        set_data_long(MEMORY_LAST_REQUEST, size);
        set_data_long(MEMORY_LAST_DOS_FREE, dos_free);
        set_data_long(MEMORY_LAST_UPPER_FREE, upper_free);
        CX = (uint16_t)upper_free;
        BX = (uint16_t)(upper_free >> 16);
        if (!data_byte(MEMORY_FIRST_STATS_DOS)) {
            set_data_long(MEMORY_FIRST_DOS_FREE, dos_free);
            set_data_long(MEMORY_LEAST_DOS_FREE, dos_free);
            set_data_byte(MEMORY_FIRST_STATS_DOS, 1);
        }
        if (!data_byte(MEMORY_FIRST_STATS_UPPER)) {
            set_data_long(MEMORY_FIRST_UPPER_FREE, upper_free);
            set_data_long(MEMORY_LEAST_UPPER_FREE, upper_free);
            set_data_byte(MEMORY_FIRST_STATS_UPPER, 1);
        }
        AX = (uint16_t)size;
        DX = (uint16_t)(size >> 16);
        if ((int32_t)upper_free >= (int32_t)size) {
            call_far_function(xms_allocate_upper_block, 2, AX, DX);
            block = result_long();
            DX = (uint16_t)(DX | AX);
            if (block) {
                uint32_t left = largest_upper_block();
                if ((int32_t)left < (int32_t)data_long(MEMORY_LEAST_UPPER_FREE))
                    set_data_long(MEMORY_LEAST_UPPER_FREE, left);
                goto done;
            }
        }
        BX = paragraphs(size);
        AX = (uint16_t)(0x4800 | (AX & 0xff));
        cpu_int(0x21);
        if (!CF())
            block = (uint32_t)AX << 16;
        uint32_t left = largest_dos_block();
        if ((int32_t)left < (int32_t)data_long(MEMORY_LEAST_DOS_FREE))
            set_data_long(MEMORY_LEAST_DOS_FREE, left);
    }
done:
    set_data_byte(MEMORY_LAST_FAILED, block == 0);
    return_long(block);
}
LIFTED_FAR_POPPING(memory_allocate_named, 4) /* void far *(long size in DX:AX, char far *name) */
{
    memory_allocate_named_body();
}
LIFTED_FAR_POPPING(memory_allocate_named_alias, 4) { memory_allocate_named_body(); }

LIFTED_FAR(memory_allocate) /* void far *(long size in DX:AX) */
{
    call_far_function_popping(memory_allocate_named, 2, MEMORY_DEFAULT_NAME, DS);
    lift_result_long = 1;
}

/* Frees a block: 0, or -1 when DOS refuses (the free hook is called either way). */
static void memory_free_body(void)
{
    uint16_t offset = arg_far(0), segment = arg_far(1);
    uint16_t result;
    if (segment >= UPPER_MEMORY_SEGMENT) {
        result = call_far_function(xms_free_upper_block, 2, offset, segment);
    } else {
        ES = segment;
        AX = (uint16_t)(0x4900 | (offset & 0xff));
        cpu_int(0x21);
        result = CF() ? 0xffff : 0;
    }
    call_far_function(memory_call_hook, 2, data_word(MEMORY_FREE_HOOK), data_word((uint16_t)(MEMORY_FREE_HOOK + 2)));
    AX = result;
}
LIFTED_FAR_POPPING(memory_free, 4) /* int (void far *block) */ { memory_free_body(); }
LIFTED_FAR_POPPING(memory_free_alias, 4) { memory_free_body(); }

/* Resizes a DOS block: 0, or -1. */
LIFTED_FAR_POPPING(memory_resize, 4) /* int (long size in DX:AX, void far *block) */
{
    uint32_t shifted = (uint32_t)((int32_t)result_long() >> 4);
    DX = (uint16_t)(shifted >> 16);     /* (as the original's DOS call has it) */
    AX = dos_resize(arg_far(1), (uint16_t)(shifted + 1));
}

LIFTED_FAR(memory_largest_dos_block) /* long (void) */
{
    return_long(largest_dos_block());
}

/* The largest block memory_allocate_named could give. */
static void memory_largest_free_body(void)
{
    uint32_t dos_free = largest_dos_block();
    uint32_t upper_free = largest_upper_block();
    return_long((int32_t)upper_free >= (int32_t)dos_free ? upper_free : dos_free);
}
LIFTED_FAR(memory_largest_free) /* long (void) */ { memory_largest_free_body(); }
LIFTED_FAR(memory_largest_free_alias) { memory_largest_free_body(); }

/* ---- arenas ---- */

/* A new arena of `size` bytes, its block allocated: 0, or 1 (reported) when there is no memory. */
LIFTED_FAR_POPPING(arena_create, 12) /* int (char id in AL, char far *name, long size, Arena far *arena) */
{
    uint16_t id = AX;   /* (all of AX goes to the error report) */
    FarPointer arena = arg_far_pointer(4);
    uint32_t size = arg_long(2);
    uint16_t failed = 1;
    set_far_byte(arena, ARENA_ID, (uint8_t)id);
    AX = (uint16_t)size;
    DX = (uint16_t)(size >> 16);
    call_far_function_popping(memory_allocate_named, 2, arg_far(0), arg_far(1));
    uint32_t block = result_long();
    set_far_long(arena, ARENA_BLOCK, block);
    if (!block) {
        call_far_function(memory_largest_free, 0);
        uint32_t largest = result_long();
        AX = ERROR_NO_MEMORY_FOR_ARENA;
        DX = 2;
        BX = id;
        call_far_function_popping(error_report, 4, (uint16_t)largest, (uint16_t)(largest >> 16), (uint16_t)size,
                                  (uint16_t)(size >> 16));
    } else {
        set_far_byte(arena, ARENA_OWNS_BLOCK, 1);
        set_far_long(arena, ARENA_NEXT, block);
        set_far_long(arena, ARENA_FREE, size);
        set_far_long(arena, ARENA_SIZE, size);
        failed = 0;
    }
    AX = failed;
}

/* An arena over a block the caller has. */
static void arena_init_body(void)
{
    FarPointer arena = arg_far_pointer(4);
    uint32_t size = arg_long(0), block = arg_long(2);
    set_far_byte(arena, ARENA_OWNS_BLOCK, 0);
    set_far_byte(arena, ARENA_ID, (uint8_t)AX);
    set_far_long(arena, ARENA_NEXT, block);
    set_far_long(arena, ARENA_BLOCK, block);
    set_far_long(arena, ARENA_FREE, size);
    set_far_long(arena, ARENA_SIZE, size);
    return_long(size);  /* (what the original leaves in DX:AX) */
}
LIFTED_FAR_POPPING(arena_init, 12) /* void (char id in AL, long size, void far *block, Arena far *arena) */
{
    arena_init_body();
}
LIFTED_FAR_POPPING(arena_init_alias, 12) { arena_init_body(); }

/* The next `size` bytes of the arena; 0 (reported) when it has not that much left. */
static void arena_allocate_body(void)
{
    uint32_t size = result_long();
    FarPointer arena = arg_far_pointer(0);
    uint32_t piece = 0;
    uint32_t left = far_long(arena, ARENA_FREE);
    if ((int32_t)left < (int32_t)size) {
        AX = ERROR_ARENA_FULL;
        DX = 2;
        BX = far_byte(arena, ARENA_ID);
        call_far_function_popping(error_report, 4, (uint16_t)left, (uint16_t)(left >> 16), (uint16_t)size,
                                  (uint16_t)(size >> 16));
    } else {
        piece = far_long(arena, ARENA_NEXT);
        set_far_word(arena, ARENA_NEXT, (uint16_t)(piece + size));
        set_far_long(arena, ARENA_FREE, left - size);
    }
    return_long(piece);
}
LIFTED_FAR_POPPING(arena_allocate, 4) /* void far *(long size in DX:AX, Arena far *arena) */
{
    arena_allocate_body();
}
LIFTED_FAR_POPPING(arena_allocate_alias, 4) { arena_allocate_body(); }

/* Gives back to DOS what the arena has not used (when it is 16 bytes or more): its size. */
static void arena_shrink_body(void)
{
    FarPointer arena = arg_far_pointer(0);
    uint32_t left = far_long(arena, ARENA_FREE);
    if ((int32_t)left >= 0x10) {
        uint32_t used = far_long(arena, ARENA_SIZE) - left;
        uint32_t size_in_paragraphs = (uint32_t)((int32_t)(used + 15) >> 4);
        CX = far_word(arena, ARENA_BLOCK);  /* (the registers of the original's DOS call) */
        DX = (uint16_t)(size_in_paragraphs >> 16);
        dos_resize(far_word(arena, ARENA_BLOCK + 2), (uint16_t)size_in_paragraphs);
        set_far_long(arena, ARENA_SIZE, used);
        set_far_long(arena, ARENA_FREE, 0);
    }
    return_long(far_long(arena, ARENA_SIZE));
}
LIFTED_FAR_POPPING(arena_shrink, 4) /* long (Arena far *arena) */ { arena_shrink_body(); }
LIFTED_FAR_POPPING(arena_shrink_alias, 4) { arena_shrink_body(); }

/* Frees the arena's block if it allocated it, and empties the record. */
LIFTED_FAR_POPPING(arena_free, 4) /* void (Arena far *arena) */
{
    FarPointer arena = arg_far_pointer(0);
    if (far_byte(arena, ARENA_OWNS_BLOCK))
        call_far_function_popping(memory_free, 2, RW(arena.segment, (uint16_t)(arena.offset + ARENA_BLOCK)),
                                  RW(arena.segment, (uint16_t)(arena.offset + ARENA_BLOCK + 2)));
    set_far_long(arena, ARENA_BLOCK, 0);
    set_far_long(arena, ARENA_FREE, 0);
    set_far_long(arena, ARENA_SIZE, 0);
    AX = 0;
}

/* ---- surfaces ---- */

/* A surface of width x height pixels (AX, DX) into the record at BX: -1, or 0 when there is no
 * memory (the size then not set). */
static void surface_allocate_common(int named)
{
    uint16_t width = AX, height = DX, record = BX;
    uint32_t size = (uint32_t)width * height;
    AX = (uint16_t)size;
    DX = (uint16_t)(size >> 16);
    if (named)
        call_far_function_popping(memory_allocate_named, 2, arg_far(0), DS);
    else
        call_far_function(memory_allocate, 0);
    set_data_word((uint16_t)(record + SURFACE_PIXELS), AX);
    set_data_word((uint16_t)(record + SURFACE_PIXELS + 2), DX);
    if (!(AX | DX)) {
        AX = 0;
        return;
    }
    set_data_word((uint16_t)(record + SURFACE_WIDTH), width);
    set_data_word((uint16_t)(record + SURFACE_HEIGHT), height);
    BX = record;
    AX = 0xffff;
}
LIFTED_FAR(surface_allocate) /* int (int width in AX, int height in DX, Surface *record in BX) */
{
    surface_allocate_common(0);
}
LIFTED_FAR(surface_allocate_alias) { surface_allocate_common(0); }
LIFTED_FAR_POPPING(surface_allocate_named, 2) /* int (int width in AX, int height in DX, Surface *record in BX,
                                                 char *name) */
{
    surface_allocate_common(1);
}
LIFTED_FAR_POPPING(surface_allocate_named_alias, 2) { surface_allocate_common(1); }

/* Frees the surface's pixels (if any) and empties its record: -1 if there were pixels, else 0. */
static void surface_free_body(void)
{
    uint16_t record = BX, result = 0;
    uint16_t offset = data_word((uint16_t)(record + SURFACE_PIXELS));
    uint16_t segment = data_word((uint16_t)(record + SURFACE_PIXELS + 2));
    if (offset | segment) {
        call_far_function_popping(memory_free, 2, offset, segment);
        result = 0xffff;
    }
    for (int i = 0; i < 8; i += 2)
        set_data_word((uint16_t)(record + i), 0);
    BX = record;
    AX = result;
}
LIFTED_FAR(surface_free) /* int (Surface *record in BX) */ { surface_free_body(); }
LIFTED_FAR(surface_free_alias) { surface_free_body(); }

/* The stack arguments of surface_save_area and surface_restore_area, clipped in place. */
enum { AREA_HEIGHT, AREA_WIDTH, AREA_Y, AREA_X };
static uint16_t area_argument_at(uint16_t entry_sp, int n) { return (uint16_t)(entry_sp + 4 + 2 * n); }
static uint16_t area_argument(uint16_t entry_sp, int n) { return RW(SS, area_argument_at(entry_sp, n)); }
static uint16_t clip_area(uint16_t entry_sp, uint16_t surface)
{
    AX = area_argument_at(entry_sp, AREA_X);
    DX = area_argument_at(entry_sp, AREA_Y);
    BX = surface;
    return call_far_function_popping(surface_clip_rectangle, 2, area_argument_at(entry_sp, AREA_HEIGHT),
                                     area_argument_at(entry_sp, AREA_WIDTH));
}

/* Saves a rectangle of the surface at BX (clipped) to be put back by surface_restore_area: with
 * AX -8 in a new PRESERVED_SURFACE (result -1) if there is memory for it, otherwise (unless AX is
 * -2) in a temporary file (result -10 - its number). -3 when nothing was saved. */
LIFTED_FAR_POPPING(surface_save_area, 8) /* int (int how in AX, Surface *surface in BX, int height, int width,
                                            int y, int x) */
{
    int16_t how = (int16_t)AX;
    uint16_t surface = BX, entry = SP;
    uint16_t result = 0xfffd;
    if (clip_area(entry, surface))
        goto done;
    if (how == -8) {
        AX = area_argument(entry, AREA_WIDTH);
        DX = area_argument(entry, AREA_HEIGHT);
        BX = PRESERVED_SURFACE;
        call_far_function_popping(surface_allocate_named, 1, PRESERVED_SURFACE_NAME);
        if (data_word(PRESERVED_SURFACE + SURFACE_PIXELS) | data_word(PRESERVED_SURFACE + SURFACE_PIXELS + 2)) {
            AX = area_argument(entry, AREA_X);
            DX = area_argument(entry, AREA_Y);
            BX = 0;
            call_far_function_popping(surface_blit, 11, area_argument(entry, AREA_HEIGHT),
                                      area_argument(entry, AREA_WIDTH), 0, data_word(PRESERVED_SURFACE),
                                      data_word(PRESERVED_SURFACE + 2), data_word(PRESERVED_SURFACE + 4),
                                      data_word(PRESERVED_SURFACE + 6), data_word(surface),
                                      data_word((uint16_t)(surface + 2)), data_word((uint16_t)(surface + 4)),
                                      data_word((uint16_t)(surface + 6)));
            result = 0xffff;
            goto done;
        }
    }
    if (how != -2) {
        AX = area_argument(entry, AREA_X);
        DX = area_argument(entry, AREA_Y);
        BX = surface;
        int16_t slot = (int16_t)call_far_function_popping(surface_area_write_temp_file, 2,
                                                          area_argument(entry, AREA_HEIGHT),
                                                          area_argument(entry, AREA_WIDTH));
        if (slot >= 0)
            result = (uint16_t)(-10 - slot);
    }
done:
    SP = entry;
    AX = result;
}

/* Puts back what surface_save_area saved (AX its result) on the surface at BX, clipped the same
 * way; frees PRESERVED_SURFACE unless PRESERVED_SURFACE_KEPT. */
LIFTED_FAR_POPPING(surface_restore_area, 8) /* int (int how in AX, Surface *surface in BX, int height,
                                               int width, int y, int x) */
{
    int16_t how = (int16_t)AX;
    uint16_t surface = BX, entry = SP;
    uint16_t result = clip_area(entry, surface);
    if (result)
        goto done;
    if (how < -19) {
        result = (uint16_t)(how + 19);      /* (what the original leaves in AX) */
    } else if (how <= -10) {
        AX = (uint16_t)-(how + 10);
        DX = data_word(PRESERVED_SURFACE_KEPT);
        BX = surface;
        result = call_far_function_popping(surface_area_read_temp_file, 4, area_argument(entry, AREA_HEIGHT),
                                           area_argument(entry, AREA_WIDTH), area_argument(entry, AREA_Y),
                                           area_argument(entry, AREA_X));
    } else if (how != -1) {
        result = (uint16_t)(how + 1);
    } else {
        AX = 0;
        DX = 0;
        BX = area_argument(entry, AREA_X);
        result = call_far_function_popping(surface_blit, 11, area_argument(entry, AREA_HEIGHT),
                                           area_argument(entry, AREA_WIDTH), area_argument(entry, AREA_Y),
                                           data_word(surface), data_word((uint16_t)(surface + 2)),
                                           data_word((uint16_t)(surface + 4)), data_word((uint16_t)(surface + 6)),
                                           data_word(PRESERVED_SURFACE), data_word(PRESERVED_SURFACE + 2),
                                           data_word(PRESERVED_SURFACE + 4), data_word(PRESERVED_SURFACE + 6));
        if (!data_word(PRESERVED_SURFACE_KEPT)) {
            BX = PRESERVED_SURFACE;
            result = call_far_function(surface_free, 0);
        }
    }
done:
    SP = entry;
    AX = result;
}
