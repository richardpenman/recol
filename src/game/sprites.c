/* The sprite arena and the fonts (overlay 27): the sprite sheets used everywhere (PHYS0.SS,
 * ICONS.SS, BUILDING.SS) are loaded one after the other into a block of SPRITE_ARENA_SIZE bytes;
 * a font (*.FF) is read from its MADSPACK file into a block of its own. */
#include "game.h"
#include "lift.h"
#include "helpers.h"
#include "renderer.h"

enum {
    SPRITE_LOAD_DESTINATION = 0x23f6,   /* far pointer: where sprite_sheet_load puts the next sheet
                                           (0: a block of its own) */
    SPRITE_LOAD_ROOM = 0xa61e,          /* long: the bytes it may take there */
    SPRITE_LOAD_SIZE = 0xa61a,          /* long: the bytes the sheet loaded took */
    SPRITE_SHEET_EXTENSION = 0x23e6,    /* ".SS" */
    SPRITE_SHEET_MEMORY_PREFIX = 0x23ea,    /* "S$": its block's name, then 6 letters of the sheet's */
    SPRITE_SHEET_OPEN_MODE = 0x23ed,    /* "rb" */
    PHYS0_SHEET_NAME = 0x23d0,          /* "PHYS0", "ICONS", "BUILDING" */
    ICONS_SHEET_NAME = 0x23d6,
    BUILDING_SHEET_NAME = 0x23dc,
    PHYS0_SPRITES_FIRST = 0x178,        /* far pointer: PHYS0_SPRITES as first loaded */
    SPRITE_SHEET_FLAGS = 0x4000,        /* sprite_sheet_load's flags for the arena's sheets */
    SPRITE_ARENA_SHEETS = 3,
    ERROR_SPRITE_ARENA_FULL = 0xffae,   /* error_report's code */
    MEMORY_ALLOCATION_KIND = 0x2650,    /* word: font_load sets it to 15 before allocating */
    FONT_DEFAULT_EXTENSION = 0x2682,    /* ".FF" */
    FONT_OPEN_MODE = 0x2686,            /* madspack_open's mode */
    MADSPACK_RECORD_SIZE = 0xca,        /* the record madspack_open fills (on the stack) */
    MADSPACK_RECORD_OPEN = 0x00,        /* word: the file is open */
    MADSPACK_RECORD_ENTRY_SIZE = 0x2c,  /* long: the current entry's size */
};

/* The arena emptied (the sheets in it forgotten). */
/* (Returns the arena, as the original leaves it in DX:AX.) */
NATIVE_FAR FarPointer sprite_arena_reset_native(void)
{
    set_data_word(SPRITE_ARENA_COUNT, 0);
    set_data_long(SPRITE_ARENA_NEXT, data_unsigned_long(SPRITE_ARENA));
    set_data_long(SPRITE_ARENA_FREE, SPRITE_ARENA_SIZE);
    return data_far_pointer(SPRITE_ARENA);
}

/* Allocates the arena: 0, or 1 when there is no memory. */
NATIVE_FAR uint16_t sprite_arena_create_native(void)
{
    uint16_t failed = 1;
    FarPointer arena = c_memory_allocate((uint16_t)SPRITE_ARENA_SIZE, (uint16_t)(SPRITE_ARENA_SIZE >> 16));
    set_data_word(SPRITE_ARENA, arena.offset);
    set_data_word(SPRITE_ARENA + 2, arena.segment);
    if (!far_pointer_is_null(arena)) {
        c_sprite_arena_reset();
        failed = 0;
    }
    return failed;
}

/* Loads a sprite sheet (BX its name, AX sprite_sheet_load's flags) into the arena if it fits
 * (otherwise sprite_sheet_load gives it a block of its own): the sheet. */
NATIVE_FAR_REGISTERS(AX, BX) FarPointer sprite_arena_load_sheet_native(uint16_t flags, uint16_t name)
{
    set_data_long(SPRITE_LOAD_DESTINATION, data_unsigned_long(SPRITE_ARENA_NEXT));
    set_data_long(SPRITE_LOAD_ROOM, data_unsigned_long(SPRITE_ARENA_FREE));
    CX = data_word(SPRITE_ARENA_FREE);      /* (as the original leaves them for the loader) */
    DX = data_word(SPRITE_ARENA_FREE + 2);
    SP = (uint16_t)(SP - 8);    /* (the original's frame: the loader's DOS calls see stack addresses) */
    FarPointer sheet = c_sprite_sheet_load(flags, name);
    SP = (uint16_t)(SP + 8);
    if (!far_pointer_is_null(sheet)) {
        uint32_t size = data_unsigned_long(SPRITE_LOAD_SIZE), free = data_unsigned_long(SPRITE_ARENA_FREE);
        int16_t size_high = (int16_t)(size >> 16), free_high = (int16_t)(free >> 16);
        if (size_high < free_high || (size_high == free_high && (uint16_t)size <= (uint16_t)free)) {
            set_data_word(SPRITE_ARENA_COUNT, (uint16_t)(data_word(SPRITE_ARENA_COUNT) + 1));
            set_data_word(SPRITE_ARENA_NEXT, (uint16_t)(data_word(SPRITE_ARENA_NEXT) + (uint16_t)size));
            set_data_long(SPRITE_ARENA_FREE, free - size);
        }
    }
    set_data_long(SPRITE_LOAD_DESTINATION, 0);
    return sheet;
}

static int load_into_arena(uint16_t name, uint16_t at)
{
    SP = (uint16_t)(SP - 4);    /* (in sprite_arena_reload's frame) */
    FarPointer sheet = c_sprite_arena_load_sheet(SPRITE_SHEET_FLAGS, name);
    SP = (uint16_t)(SP + 4);
    set_data_word(at, sheet.offset);
    set_data_word((uint16_t)(at + 2), sheet.segment);
    return !far_pointer_is_null(sheet);
}

/* Empties the arena and loads PHYS0, ICONS and BUILDING into it: 0, or 1 when one could not be
 * loaded or did not fit (reported). */
NATIVE_FAR uint16_t sprite_arena_reload_native(void)
{
    uint16_t failed = 1;
    c_sprite_arena_reset();
    if (!load_into_arena(PHYS0_SHEET_NAME, PHYS0_SPRITES))
        goto done;
    if (!data_unsigned_long(PHYS0_SPRITES_FIRST))
        set_data_long(PHYS0_SPRITES_FIRST, data_unsigned_long(PHYS0_SPRITES));
    if (!load_into_arena(ICONS_SHEET_NAME, ICON_SPRITES) || !load_into_arena(BUILDING_SHEET_NAME, BUILDING_SPRITES))
        goto done;
    if ((int16_t)data_word(SPRITE_ARENA_COUNT) < SPRITE_ARENA_SHEETS) {
        c_error_report(ERROR_SPRITE_ARENA_FULL, 2, 0x2a, (int32_t)data_unsigned_long(SPRITE_LOAD_SIZE), (int32_t)data_unsigned_long(SPRITE_ARENA_FREE));
        goto done;
    }
    failed = 0;
done:
    return failed;
}

/* A font (BX its name; ".FF" added when it has no extension, a leading '*' dropped from the name
 * the block is allocated with) read into a block of its own: the block, or 0. */
NATIVE_FAR_REGISTERS(BX) FarPointer font_load_native(uint16_t name_argument)
{
    uint16_t entry = SP;
    SP = (uint16_t)(SP - 0x146);   /* (the original's frame) */
    uint16_t record = (uint16_t)(entry - 0x140), name = (uint16_t)(entry - 0x76), short_name = (uint16_t)(entry - 0x26);
    uint32_t block = 0, font = 0;
    set_data_word(MEMORY_ALLOCATION_KIND, 0xf);
    WW(SS, (uint16_t)(record + MADSPACK_RECORD_OPEN), 0);
    c_crt_strcpy(name, name_argument);  /* (the C library's, for the registers it leaves) */
    if (!c_crt_strchr(name, '.'))
        c_crt_strcat(name, FONT_DEFAULT_EXTENSION);
    uint16_t base = RB(SS, name) == '*' ? (uint16_t)(name + 1) : name;
    c_crt_strncpy(short_name, base, 8);
    if (!c_madspack_open(0xffff, FONT_OPEN_MODE, far_pointer(SS, name), far_pointer(SS, record))) {
        uint32_t size = RW(SS, (uint16_t)(record + MADSPACK_RECORD_ENTRY_SIZE)) |
                        (uint32_t)RW(SS, (uint16_t)(record + MADSPACK_RECORD_ENTRY_SIZE + 2)) << 16;
        FarPointer allocated = c_memory_allocate_named((uint16_t)size, (uint16_t)(size >> 16), far_pointer(SS, short_name));
        block = (uint32_t)allocated.segment << 16 | allocated.offset;
        if (block) {
            if (c_madspack_read(size, (uint16_t)(size >> 16), far_pointer(SS, record), 1, far_pointer((uint16_t)(block >> 16), (uint16_t)block)))
                font = block;
        }
    }
    if (block && !font)
        c_memory_free(far_pointer((uint16_t)(block >> 16), (uint16_t)block));
    if (RW(SS, (uint16_t)(record + MADSPACK_RECORD_OPEN)))
        c_madspack_close(far_pointer(SS, record));
    SP = entry;
    return far_pointer((uint16_t)(font >> 16), (uint16_t)font);
}

/* ---- loading a sprite sheet ---- */

/* A sprite sheet file (.SS): a MADSPACK file of 4 entries: the header (0x98 bytes: +0 the
 * compression of the pixels, +2, +4 the sheet's flags, +6 16 words, +0x26 the sprite count, +0x90
 * a long, +0x94 the pixels' size), the sprites' records (16 bytes: +4 the size of its pixels, +8
 * 4 words kept), a palette (0x300 bytes, read only into SPRITE_PALETTE_DESTINATION) and the
 * pixels. The sheet in memory: +0 whether drawn with its own flags, +2 the flags, +4 the count,
 * +8 the 16 words, +0x28 the long, +0x2c the compression, from +0x42 12 bytes per sprite (a far
 * pointer to its pixels, then the 4 words), then the pixels (unless kept packed). */
enum {
    SHEET_HEADER = 0x114, SHEET_HEADER_SIZE = 0x98,         /* the frame's locals (bp - offset) */
    SHEET_PACKED = 0x114, SHEET_DRAW_MODE = 0x112, SHEET_FLAGS_WORD = 0x110, SHEET_WORDS = 0x10e,
    SHEET_COUNT = 0xee, SHEET_LONG = 0x84, SHEET_PIXELS_SIZE = 0x80,
    SHEET_RECORD = 0x1e6, SHEET_RECORD_FILE = 0x1e0, SHEET_RECORD_NEXT = 0x1ce,
    SHEET_NAME = 0x52, SHEET_MEMORY_NAME = 0x1fc, SHEET_POSITION = 0x58, SHEET_LOAD_FLAGS = 0x210,
    SHEET_LOAD_KEEP_PACKED = 2,
    SHEET_SPRITE_RECORD = 16, SHEET_SPRITES = 0x42, SHEET_SPRITE_SIZE = 12,
};

/* madspack_read of `size` bytes from the sheet's file into the buffer: whether read. */
static int sheet_read(uint32_t size, FarPointer to)
{
    return c_madspack_read(size, (uint16_t)(size >> 16), far_pointer(SS, (uint16_t)(BP - SHEET_RECORD)), 1, to) != 0;
}

static FarPointer sprite_sheet_load_body(void)
{
    uint16_t load_flags = local_word(SHEET_LOAD_FLAGS), name_argument = local_word(SHEET_LOAD_FLAGS + 2);
    FarPointer index = far_pointer(0, 0), sheet = far_pointer(0, 0), result = far_pointer(0, 0);
    set_data_word(MEMORY_ALLOCATION_KIND, 0xd);
    WW(SS, (uint16_t)(BP - SHEET_RECORD), 0);
    uint16_t name = (uint16_t)(BP - SHEET_NAME), memory_name = (uint16_t)(BP - SHEET_MEMORY_NAME);
    c_crt_strcpy(name, name_argument);
    if (!c_crt_strchr(name, '.'))
        c_crt_strcat(name, SPRITE_SHEET_EXTENSION);
    c_crt_strcpy(memory_name, SPRITE_SHEET_MEMORY_PREFIX);
    uint16_t short_name = name;
    c_crt_strupr(name);
    if (RB(SS, name) == '*')
        short_name = (uint16_t)(name + 1);
    if (RB(SS, short_name) == 'R' && RB(SS, (uint16_t)(short_name + 1)) == 'M')
        short_name = (uint16_t)(short_name + 2);
    c_crt_strncat(memory_name, short_name, 6);
    if (c_madspack_open(1, SPRITE_SHEET_OPEN_MODE, far_pointer(SS, name), far_pointer(SS, (uint16_t)(BP - SHEET_RECORD)))) {
        set_data_word(SPRITE_LOAD_ERROR, 0xffff);
        goto done;
    }
    set_data_word(SPRITE_LOAD_ERROR, 0xfffe);
    if (!sheet_read(SHEET_HEADER_SIZE, far_pointer(SS, (uint16_t)(BP - SHEET_HEADER))))
        goto done;
    int16_t count = (int16_t)local_word(SHEET_COUNT);
    int16_t index_size = (int16_t)(count << 4);
    int32_t sheet_size = (int16_t)(count * 12 + SHEET_SPRITES);
    uint16_t sprites_size = (uint16_t)sheet_size;
    int pixels_too = !(load_flags & SHEET_LOAD_KEEP_PACKED) && RB(SS, (uint16_t)(BP - SHEET_PACKED)) == 0;
    int32_t total = sheet_size;
    if (pixels_too)
        total = (int32_t)((uint32_t)total + local_long(SHEET_PIXELS_SIZE));
    if ((data_word(SPRITE_LOAD_DESTINATION) | data_word(SPRITE_LOAD_DESTINATION + 2)) &&
        total <= (int32_t)data_unsigned_long(SPRITE_LOAD_ROOM))
        sheet = data_far_pointer(SPRITE_LOAD_DESTINATION);
    set_data_long(SPRITE_LOAD_SIZE, (uint32_t)total);
    if (far_pointer_is_null(sheet)) {
        sheet = c_memory_allocate_named((uint16_t)total, (uint16_t)((uint32_t)total >> 16), far_pointer(SS, memory_name));
    }
    if (far_pointer_is_null(sheet)) {
        set_data_word(SPRITE_LOAD_ERROR, 0xfffc);
        goto done;
    }
    index = c_memory_allocate((uint16_t)index_size, (uint16_t)(index_size >> 15));
    if (far_pointer_is_null(index)) {
        set_data_word(SPRITE_LOAD_ERROR, 0xfffc);
        goto done;
    }
    static const uint16_t cleared[] = {0x40, 0x3e, 0x38, 0x36, 0x30, 0x2e, 0x34, 0x32, 0x3c, 0x3a};
    for (unsigned i = 0; i < sizeof cleared / sizeof cleared[0]; i++)
        set_far_word(sheet, cleared[i], 0);
    if (!sheet_read((uint32_t)(int32_t)index_size, index)) {
        set_data_word(SPRITE_LOAD_ERROR, 0xfffe);
        goto done;
    }
    if (local_word(SHEET_HEADER - 0xc) == 0) {
        c_error_report(0xfff9, 2, 0xd, 0, 0);
        goto done;
    }
    uint16_t entry = local_word(SHEET_RECORD_NEXT);
    /* (the palette entry's size: kept in the frame) */
    WW(SS, (uint16_t)(BP - 0x204), RW(SS, (uint16_t)(BP + entry * 10 - 0x1ba)));
    WW(SS, (uint16_t)(BP - 0x202), RW(SS, (uint16_t)(BP + entry * 10 - 0x1b8)));
    if (data_word(SPRITE_PALETTE_DESTINATION) | data_word(SPRITE_PALETTE_DESTINATION + 2)) {
        if (!sheet_read(0x300, data_far_pointer(SPRITE_PALETTE_DESTINATION)))
            goto done;
    } else {
        uint16_t position = (uint16_t)(BP - SHEET_POSITION);
        c_crt_fgetpos(local_word(SHEET_RECORD_FILE), position);
        uint16_t skipped = local_word(SHEET_RECORD_NEXT);
        WW(SS, (uint16_t)(BP - SHEET_RECORD_NEXT), (uint16_t)(skipped + 1));
        uint32_t at = (RW(SS, (uint16_t)(BP + skipped * 10 - 0x1b6)) | (uint32_t)RW(SS, (uint16_t)(BP + skipped * 10 - 0x1b4)) << 16) +
                      (RW(SS, position) | (uint32_t)RW(SS, (uint16_t)(position + 2)) << 16);
        c_crt_fseek(local_word(SHEET_RECORD_FILE), at, 0);
    }
    set_far_byte(sheet, 0x2c, RB(SS, (uint16_t)(BP - SHEET_PACKED)));
    set_far_word(sheet, 0, local_word(SHEET_DRAW_MODE) != 0 && (int16_t)local_word(SHEET_FLAGS_WORD) < 4 ? 1 : 0);
    set_far_word(sheet, 2, local_word(SHEET_FLAGS_WORD));
    set_far_word(sheet, 4, local_word(SHEET_COUNT));
    set_far_word(sheet, 0x28, local_word(SHEET_LONG));
    set_far_word(sheet, 0x2a, local_word(SHEET_LONG - 2));
    for (int i = 0; i < 16; i++)
        set_far_word(sheet, (uint16_t)(8 + 2 * i), local_word((uint16_t)(SHEET_WORDS - 2 * i)));
    FarPointer pixels = c_far_pointer_normalize(far_pointer(sheet.segment, (uint16_t)(sprites_size + sheet.offset))), next = pixels;
    for (int16_t i = 0; (int16_t)far_word(sheet, 4) > i; i++) {
        FarPointer record = far_pointer_add(index, (uint16_t)(i * SHEET_SPRITE_RECORD));
        uint16_t sprite = (uint16_t)(SHEET_SPRITES + i * SHEET_SPRITE_SIZE);
        set_far_word(sheet, (uint16_t)(sprite + 4), far_word(record, 8));
        set_far_word(sheet, (uint16_t)(sprite + 6), far_word(record, 0xa));
        set_far_word(sheet, (uint16_t)(sprite + 8), far_word(record, 0xc));
        set_far_word(sheet, (uint16_t)(sprite + 10), far_word(record, 0xe));
        if (pixels_too) {
            set_far_word(sheet, sprite, next.offset);
            set_far_word(sheet, (uint16_t)(sprite + 2), next.segment);
            next = c_far_pointer_normalize(far_pointer(next.segment, (uint16_t)(next.offset + far_word(record, 4))));
        } else {
            set_far_word(sheet, sprite, 0);
            set_far_word(sheet, (uint16_t)(sprite + 2), 0);
        }
    }
    if (pixels_too && !sheet_read(local_long(SHEET_PIXELS_SIZE), pixels))
        goto done;
    result = sheet;
    render_sprite_set_loaded(sheet, (const char *)&mem[LIN(SS, short_name)]);
done:
    if (local_word(SHEET_RECORD))
        c_madspack_close(far_pointer(SS, (uint16_t)(BP - SHEET_RECORD)));
    if (!far_pointer_is_null(index))
        c_memory_free(index);
    if (!far_pointer_is_null(sheet) &&
        !(data_word(SPRITE_LOAD_DESTINATION) == sheet.offset && data_word(SPRITE_LOAD_DESTINATION + 2) == sheet.segment) &&
        far_pointer_is_null(result))
        c_memory_free(sheet);
    return result;
}

/* A sprite sheet loaded (its name in BX, ".SS" added if it has none): into SPRITE_LOAD_DESTINATION
 * when it fits in SPRITE_LOAD_ROOM, otherwise into a block of its own (named "S$" and the name);
 * the palette into SPRITE_PALETTE_DESTINATION if set; the pixels left packed with flag 2 or a
 * compressed sheet. The sheet, or null (SPRITE_LOAD_ERROR says why). */
NATIVE_FAR_REGISTERS(AX, BX) FarPointer sprite_sheet_load_native(uint16_t flags, uint16_t name)
{
    PUSH(BP);
    BP = SP;
    SP = (uint16_t)(SP - 0x20e);
    PUSH(flags);
    PUSH(name);
    PUSH(DI);
    PUSH(SI);
    FarPointer sheet = sprite_sheet_load_body();
    SI = POP();
    DI = POP();
    SP = BP;
    BP = POP();
    return sheet;
}

/* ---- full-screen pictures (as the originals; widescreen.c lifts them for the map mode and runs
 * these) ---- */

/* A picture (.PIK, a MADSPACK file): its size (height and width: the 8 bytes of its first
 * entry), its pixels, and for picture_load the palette (0x300 bytes); read into a surface passed
 * by value (arguments 1 to 4) at its top left, or with argument 5 at its bottom left; the palette
 * into the far pointer of arguments 6 and 7. 0 when read, 1 when not (the file left open when a
 * read fails, as the original leaves it). */
enum {
    PICTURE_EXTENSION = 0x23fa,         /* "PIK" (picture_load's own copy at 0x2402) */
    PICTURE_OPEN_MODE = 0x23fe,         /* "rb" (picture_load's own copy at 0x2406) */
    PICTURE_LOAD_EXTENSION = 0x2402,
    PICTURE_LOAD_OPEN_MODE = 0x2406,
    PICTURE_RECORD = 0x126,             /* the frame's locals (bp - offset): the MADSPACK record */
    PICTURE_NAME = 0x5c,                /* the name with its extension */
    PICTURE_HEIGHT = 0xc,               /* the picture's height and width, read first */
    PICTURE_WIDTH = 0xa,
    PICTURE_PALETTE_SIZE = 0x300,
};

/* The picture's pixels read from its file (the record in the frame), where the renderer puts them. */
typedef struct {
    int32_t pixels;
    uint16_t record;
} PictureReading;

static int read_picture_pixels(FarPointer to, void *context)
{
    const PictureReading *reading = context;
    return c_madspack_read((uint16_t)reading->pixels, (uint16_t)((uint32_t)reading->pixels >> 16),
                           far_pointer(SS, reading->record), 1, to) != 0;
}

static uint16_t picture_read(uint16_t extension, uint16_t mode, int with_palette)
{
    uint16_t record = (uint16_t)(BP - PICTURE_RECORD), name = (uint16_t)(BP - PICTURE_NAME);
    uint16_t size = (uint16_t)(BP - PICTURE_HEIGHT);
    SI = 1;
    c_crt_strcpy(name, RW(SS, (uint16_t)(BP + 6)));
    c_file_name_add_default_extension(far_pointer(DS, extension), far_pointer(SS, name));
    if (c_madspack_open(0, mode, far_pointer(SS, name), far_pointer(SS, record)))
        return SI;
    if (!c_madspack_read(8, 0, far_pointer(SS, record), 1, far_pointer(SS, size)))
        return SI;
    /* the surface's pixels, or its bottom left (in DI, as the original's) */
    DI = RW(SS, (uint16_t)(BP + 0xc));
    int16_t top = 0;
    if (RW(SS, (uint16_t)(BP + 0x10))) {
        top = (int16_t)(RW(SS, (uint16_t)(BP + 8)) - RW(SS, size));
        DI = c_surface_pixel_address(0, top, (uint16_t)(BP + 8)).offset;
    }
    /* read into the surface by the renderer (the 8-bit one: at that address, as the original) */
    PictureReading reading = {(int32_t)(int16_t)RW(SS, (uint16_t)(BP - PICTURE_WIDTH)) * (int16_t)RW(SS, size), record};
    Surface surface = surface_record(SS, (uint16_t)(BP + 8));
    if (!render_picture_read(&surface, 0, top, (int16_t)RW(SS, (uint16_t)(BP - PICTURE_WIDTH)), (int16_t)RW(SS, size),
                             (const char *)&mem[LIN(SS, name)], read_picture_pixels, &reading))
        return SI;
    if (with_palette) {
        if (!c_madspack_read(PICTURE_PALETTE_SIZE, 0, far_pointer(SS, record), 1, far_pointer(RW(SS, (uint16_t)(BP + 0x14)), RW(SS, (uint16_t)(BP + 0x12)))))
            return SI;
    }
    c_madspack_close(far_pointer(SS, record));
    SI = 0;
    return SI;
}

static void picture_body(uint16_t extension, uint16_t mode, int with_palette)
{
    PUSH(BP);
    BP = SP;
    SP = (uint16_t)(SP - PICTURE_RECORD);
    PUSH(DI);
    PUSH(SI);
    uint16_t result = picture_read(extension, mode, with_palette);
    SI = POP();
    DI = POP();
    SP = BP;
    BP = POP();
    AX = result;
}

void picture_load_into_surface_body(void) /* int (char *name, Surface, int at_bottom) */
{
    picture_body(PICTURE_EXTENSION, PICTURE_OPEN_MODE, 0);
}

void picture_load_body(void) /* int (char *name, Surface, int at_bottom, char far *palette) */
{
    picture_body(PICTURE_LOAD_EXTENSION, PICTURE_LOAD_OPEN_MODE, 1);
}
