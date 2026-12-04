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
#include "helpers.h"
#include "renderer.h"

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

static uint32_t pointer_long(FarPointer pointer) { return (uint32_t)pointer.segment << 16 | pointer.offset; }
static FarPointer long_pointer(uint32_t value) { return far_pointer((uint16_t)(value >> 16), (uint16_t)value); }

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
    return c_xms_largest_upper_block();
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

NATIVE_FAR void memory_call_hook_native(FarPointer hook)
{
    call_hook(hook.offset, hook.segment);
}

/* A block of `size` bytes (DX:AX; the name is not used): from the upper memory blocks if the
 * largest is big enough, else from DOS. 0 when there is no memory (MEMORY_LAST_FAILED). The DOS
 * calls get the registers the original's have. */
NATIVE_FAR_POPPING(AX, DX) FarPointer memory_allocate_named_native(uint16_t size_low, uint16_t size_high, FarPointer name)
{
    uint32_t size = (uint32_t)size_high << 16 | size_low;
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
            FarPointer upper = c_xms_allocate_upper_block(size);
            block = (uint32_t)upper.segment << 16 | upper.offset;
            DX = (uint16_t)(DX | AX);
            if (block) {
                uint32_t left = largest_upper_block();
                if ((int32_t)left < (int32_t)data_unsigned_long(MEMORY_LEAST_UPPER_FREE))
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
        if ((int32_t)left < (int32_t)data_unsigned_long(MEMORY_LEAST_DOS_FREE))
            set_data_long(MEMORY_LEAST_DOS_FREE, left);
    }
done:
    set_data_byte(MEMORY_LAST_FAILED, block == 0);
    return long_pointer(block);
}

NATIVE_FAR_REGISTERS(AX, DX) FarPointer memory_allocate_native(uint16_t size_low, uint16_t size_high)
{
    return c_memory_allocate_named(size_low, size_high, far_pointer(DS, MEMORY_DEFAULT_NAME));
}

/* Frees a block: 0, or -1 when DOS refuses (the free hook is called either way). */
NATIVE_FAR_POPPING() uint16_t memory_free_native(FarPointer block)
{
    uint16_t offset = block.offset, segment = block.segment;
    uint16_t result;
    if (segment >= UPPER_MEMORY_SEGMENT) {
        result = c_xms_free_upper_block(far_pointer(segment, offset));
    } else {
        ES = segment;
        AX = (uint16_t)(0x4900 | (offset & 0xff));
        cpu_int(0x21);
        result = CF() ? 0xffff : 0;
    }
    c_memory_call_hook(data_far_pointer(MEMORY_FREE_HOOK));
    return result;
}

/* Resizes a DOS block: 0, or -1. */
NATIVE_FAR_POPPING(AX, DX) uint16_t memory_resize_native(uint16_t size_low, uint16_t size_high, FarPointer block)
{
    uint32_t shifted = (uint32_t)((int32_t)((uint32_t)size_high << 16 | size_low) >> 4);
    DX = (uint16_t)(shifted >> 16);     /* (as the original's DOS call has it) */
    return dos_resize(block.segment, (uint16_t)(shifted + 1));
}

NATIVE_FAR uint32_t memory_largest_dos_block_native(void)
{
    return largest_dos_block();
}

/* The largest block memory_allocate_named could give. */
NATIVE_FAR uint32_t memory_largest_free_native(void)
{
    uint32_t dos_free = largest_dos_block();
    uint32_t upper_free = largest_upper_block();
    return (int32_t)upper_free >= (int32_t)dos_free ? upper_free : dos_free;
}

/* ---- arenas ---- */

/* A new arena of `size` bytes, its block allocated: 0, or 1 (reported) when there is no memory. */
/* (`id` is a char, but all of AX goes to the error report.) */
NATIVE_FAR_POPPING(AX) uint16_t arena_create_native(uint16_t id, FarPointer name, uint32_t size, FarPointer arena)
{
    uint16_t failed = 1;
    set_far_byte(arena, ARENA_ID, (uint8_t)id);
    uint32_t block = pointer_long(c_memory_allocate_named((uint16_t)size, (uint16_t)(size >> 16), name));
    set_far_long(arena, ARENA_BLOCK, block);
    if (!block) {
        uint32_t largest = c_memory_largest_free();
        c_error_report(ERROR_NO_MEMORY_FOR_ARENA, 2, (int16_t)id, (int32_t)largest, (int32_t)size);
    } else {
        set_far_byte(arena, ARENA_OWNS_BLOCK, 1);
        set_far_long(arena, ARENA_NEXT, block);
        set_far_long(arena, ARENA_FREE, size);
        set_far_long(arena, ARENA_SIZE, size);
        failed = 0;
    }
    return failed;
}

/* An arena over a block the caller has. */
/* (Its result: what the original leaves in DX:AX.) */
NATIVE_FAR_POPPING(AX) uint32_t arena_init_native(uint16_t id, uint32_t size, FarPointer block_pointer, FarPointer arena)
{
    uint32_t block = pointer_long(block_pointer);
    set_far_byte(arena, ARENA_OWNS_BLOCK, 0);
    set_far_byte(arena, ARENA_ID, (uint8_t)id);
    set_far_long(arena, ARENA_NEXT, block);
    set_far_long(arena, ARENA_BLOCK, block);
    set_far_long(arena, ARENA_FREE, size);
    set_far_long(arena, ARENA_SIZE, size);
    return size;
}

/* The next `size` bytes of the arena; 0 (reported) when it has not that much left. */
NATIVE_FAR_POPPING(AX, DX) FarPointer arena_allocate_native(uint16_t size_low, uint16_t size_high, FarPointer arena)
{
    uint32_t size = (uint32_t)size_high << 16 | size_low;
    uint32_t piece = 0;
    uint32_t left = far_long(arena, ARENA_FREE);
    if ((int32_t)left < (int32_t)size) {
        c_error_report(ERROR_ARENA_FULL, 2, far_byte(arena, ARENA_ID), (int32_t)left, (int32_t)size);
    } else {
        piece = far_long(arena, ARENA_NEXT);
        set_far_word(arena, ARENA_NEXT, (uint16_t)(piece + size));
        set_far_long(arena, ARENA_FREE, left - size);
    }
    return long_pointer(piece);
}

/* Gives back to DOS what the arena has not used (when it is 16 bytes or more): its size. */
NATIVE_FAR_POPPING() uint32_t arena_shrink_native(FarPointer arena)
{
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
    return far_long(arena, ARENA_SIZE);
}

/* Frees the arena's block if it allocated it, and empties the record. */
/* (0 in AX, as the original leaves it.) */
NATIVE_FAR_POPPING() uint16_t arena_free_native(FarPointer arena)
{
    if (far_byte(arena, ARENA_OWNS_BLOCK))
        c_memory_free(far_pointer(RW(arena.segment, (uint16_t)(arena.offset + ARENA_BLOCK + 2)),
                                  RW(arena.segment, (uint16_t)(arena.offset + ARENA_BLOCK))));
    set_far_long(arena, ARENA_BLOCK, 0);
    set_far_long(arena, ARENA_FREE, 0);
    set_far_long(arena, ARENA_SIZE, 0);
    return 0;
}

/* ---- surfaces ---- */

/* A surface of width x height pixels into the record: -1, or 0 when there is no memory (the size
 * then not set). (Leaves BX the record when allocated, as the original.) */
static uint16_t surface_allocate_common(uint16_t width, uint16_t height, uint16_t record, int named, uint16_t name)
{
    uint32_t size = (uint32_t)width * height;
    FarPointer pixels = named ? c_memory_allocate_named((uint16_t)size, (uint16_t)(size >> 16), far_pointer(DS, name))
                              : c_memory_allocate((uint16_t)size, (uint16_t)(size >> 16));
    set_data_word((uint16_t)(record + SURFACE_PIXELS), pixels.offset);
    set_data_word((uint16_t)(record + SURFACE_PIXELS + 2), pixels.segment);
    if (far_pointer_is_null(pixels))
        return 0;
    set_data_word((uint16_t)(record + SURFACE_WIDTH), width);
    set_data_word((uint16_t)(record + SURFACE_HEIGHT), height);
    Surface target = {.height = (int16_t)height, .width = (int16_t)width, .segment = pixels.segment,
                      .offset = pixels.offset};
    render_target_created(&target);
    BX = record;
    return 0xffff;
}
NATIVE_FAR_REGISTERS(AX, DX, BX) uint16_t surface_allocate_native(uint16_t width, uint16_t height, uint16_t record)
{
    return surface_allocate_common(width, height, record, 0, 0);
}
NATIVE_FAR_POPPING(AX, DX, BX) uint16_t surface_allocate_named_native(uint16_t width, uint16_t height, uint16_t record, uint16_t name)
{
    return surface_allocate_common(width, height, record, 1, name);
}

/* Frees the surface's pixels (if any) and empties its record: -1 if there were pixels, else 0. */
/* (Leaves BX the record, as the original.) */
NATIVE_FAR_REGISTERS(BX) uint16_t surface_free_native(uint16_t record)
{
    uint16_t result = 0;
    uint16_t offset = data_word((uint16_t)(record + SURFACE_PIXELS));
    uint16_t segment = data_word((uint16_t)(record + SURFACE_PIXELS + 2));
    if (offset | segment) {
        Surface target = {.height = (int16_t)data_word((uint16_t)(record + SURFACE_HEIGHT)),
                          .width = (int16_t)data_word((uint16_t)(record + SURFACE_WIDTH)), .segment = segment,
                          .offset = offset};
        render_target_freed(&target);
        c_memory_free(far_pointer(segment, offset));
        result = 0xffff;
    }
    for (int i = 0; i < 8; i += 2)
        set_data_word((uint16_t)(record + i), 0);
    BX = record;
    return result;
}

/* The stack arguments of surface_save_area and surface_restore_area, clipped in place in the
 * call's frame (entry_sp: SP at the function's start, its far return address on top), where the
 * functions read them after the clipping, as the originals do. */
enum { AREA_HEIGHT, AREA_WIDTH, AREA_Y, AREA_X };
static uint16_t area_argument_at(uint16_t entry_sp, int n) { return (uint16_t)(entry_sp + 4 + 2 * n); }
static uint16_t area_argument(uint16_t entry_sp, int n) { return RW(SS, area_argument_at(entry_sp, n)); }
static uint16_t clip_area(uint16_t entry_sp, uint16_t surface)
{
    return c_surface_clip_rectangle(area_argument_at(entry_sp, AREA_X), area_argument_at(entry_sp, AREA_Y), surface, area_argument_at(entry_sp, AREA_HEIGHT), area_argument_at(entry_sp, AREA_WIDTH));
}

/* Saves a rectangle of the surface at BX (clipped) to be put back by surface_restore_area: with
 * AX -8 in a new PRESERVED_SURFACE (result -1) if there is memory for it, otherwise (unless AX is
 * -2) in a temporary file (result -10 - its number). -3 when nothing was saved. */
NATIVE_FAR_POPPING(AX, BX) uint16_t surface_save_area_native(int16_t how, uint16_t surface, int16_t height, int16_t width, int16_t y, int16_t x)
{
    uint16_t entry = SP;
    uint16_t result = 0xfffd;
    if (clip_area(entry, surface))
        goto done;
    if (how == -8) {
        c_surface_allocate_named(area_argument(entry, AREA_WIDTH), area_argument(entry, AREA_HEIGHT), PRESERVED_SURFACE,
                                 PRESERVED_SURFACE_NAME);
        if (data_word(PRESERVED_SURFACE + SURFACE_PIXELS) | data_word(PRESERVED_SURFACE + SURFACE_PIXELS + 2)) {
            c_surface_blit(area_argument(entry, AREA_X), area_argument(entry, AREA_Y), 0, area_argument(entry, AREA_HEIGHT), area_argument(entry, AREA_WIDTH), 0, surface_record(DS, PRESERVED_SURFACE), surface_record(DS, surface));
            result = 0xffff;
            goto done;
        }
    }
    if (how != -2) {
        int16_t slot = (int16_t)c_surface_area_write_temp_file(area_argument(entry, AREA_X), area_argument(entry, AREA_Y), surface,
                                                              area_argument(entry, AREA_HEIGHT), area_argument(entry, AREA_WIDTH));
        if (slot >= 0)
            result = (uint16_t)(-10 - slot);
    }
done:
    SP = entry;
    return result;
}

/* Puts back what surface_save_area saved (AX its result) on the surface at BX, clipped the same
 * way; frees PRESERVED_SURFACE unless PRESERVED_SURFACE_KEPT. */
NATIVE_FAR_POPPING(AX, BX) uint16_t surface_restore_area_native(int16_t how, uint16_t surface, int16_t height, int16_t width, int16_t y, int16_t x)
{
    uint16_t entry = SP;
    uint16_t result = clip_area(entry, surface);
    if (result)
        goto done;
    if (how < -19) {
        result = (uint16_t)(how + 19);      /* (what the original leaves in AX) */
    } else if (how <= -10) {
        result = c_surface_area_read_temp_file((uint16_t)-(how + 10), data_word(PRESERVED_SURFACE_KEPT), surface, area_argument(entry, AREA_HEIGHT), area_argument(entry, AREA_WIDTH), area_argument(entry, AREA_Y), area_argument(entry, AREA_X));
    } else if (how != -1) {
        result = (uint16_t)(how + 1);
    } else {
        result = c_surface_blit(0, 0, area_argument(entry, AREA_X), area_argument(entry, AREA_HEIGHT), area_argument(entry, AREA_WIDTH), area_argument(entry, AREA_Y), surface_record(DS, surface), surface_record(DS, PRESERVED_SURFACE));
        if (!data_word(PRESERVED_SURFACE_KEPT)) {
            result = c_surface_free(PRESERVED_SURFACE);
        }
    }
done:
    SP = entry;
    return result;
}
