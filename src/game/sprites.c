/* The sprite arena and the fonts (overlay 27): the sprite sheets used everywhere (PHYS0.SS,
 * ICONS.SS, BUILDING.SS) are loaded one after the other into a block of SPRITE_ARENA_SIZE bytes;
 * a font (*.FF) is read from its MADSPACK file into a block of its own. */
#include "game.h"
#include "hd.h"
#include "lift.h"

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

static uint32_t data_long(uint16_t at) { return data_word(at) | (uint32_t)data_word((uint16_t)(at + 2)) << 16; }
static void set_data_long(uint16_t at, uint32_t v)
{
    set_data_word(at, (uint16_t)v);
    set_data_word((uint16_t)(at + 2), (uint16_t)(v >> 16));
}

/* The arena emptied (the sheets in it forgotten). */
LIFTED_FAR(sprite_arena_reset) /* void (void) */
{
    set_data_word(SPRITE_ARENA_COUNT, 0);
    set_data_long(SPRITE_ARENA_NEXT, data_long(SPRITE_ARENA));
    set_data_long(SPRITE_ARENA_FREE, SPRITE_ARENA_SIZE);
    return_long(data_long(SPRITE_ARENA));   /* (left in DX:AX) */
}

/* Allocates the arena: 0, or 1 when there is no memory. */
LIFTED_FAR(sprite_arena_create) /* int (void) */
{
    uint16_t failed = 1;
    AX = (uint16_t)SPRITE_ARENA_SIZE;
    DX = (uint16_t)(SPRITE_ARENA_SIZE >> 16);
    call_far_function(memory_allocate, 0);
    set_data_word(SPRITE_ARENA, AX);
    set_data_word(SPRITE_ARENA + 2, DX);
    if (AX | DX) {
        call_far_function(sprite_arena_reset, 0);
        failed = 0;
    }
    AX = failed;
}

/* Loads a sprite sheet (BX its name, AX sprite_sheet_load's flags) into the arena if it fits
 * (otherwise sprite_sheet_load gives it a block of its own): the sheet. */
LIFTED_FAR(sprite_arena_load_sheet) /* SpriteSheet far *(int flags in AX, char *name in BX) */
{
    set_data_long(SPRITE_LOAD_DESTINATION, data_long(SPRITE_ARENA_NEXT));
    set_data_long(SPRITE_LOAD_ROOM, data_long(SPRITE_ARENA_FREE));
    CX = data_word(SPRITE_ARENA_FREE);      /* (as the original leaves them for the loader) */
    DX = data_word(SPRITE_ARENA_FREE + 2);
    SP = (uint16_t)(SP - 8);    /* (the original's frame: the loader's DOS calls see stack addresses) */
    call_far_function(sprite_sheet_load, 0);
    SP = (uint16_t)(SP + 8);
    uint32_t sheet = AX | (uint32_t)DX << 16;
    if (sheet) {
        uint32_t size = data_long(SPRITE_LOAD_SIZE), free = data_long(SPRITE_ARENA_FREE);
        int16_t size_high = (int16_t)(size >> 16), free_high = (int16_t)(free >> 16);
        if (size_high < free_high || (size_high == free_high && (uint16_t)size <= (uint16_t)free)) {
            set_data_word(SPRITE_ARENA_COUNT, (uint16_t)(data_word(SPRITE_ARENA_COUNT) + 1));
            set_data_word(SPRITE_ARENA_NEXT, (uint16_t)(data_word(SPRITE_ARENA_NEXT) + (uint16_t)size));
            set_data_long(SPRITE_ARENA_FREE, free - size);
        }
    }
    set_data_long(SPRITE_LOAD_DESTINATION, 0);
    return_long(sheet);
}

static uint32_t load_into_arena(uint16_t name, uint16_t at)
{
    AX = SPRITE_SHEET_FLAGS;
    BX = name;
    SP = (uint16_t)(SP - 4);    /* (in sprite_arena_reload's frame) */
    call_far_function(sprite_arena_load_sheet, 0);
    SP = (uint16_t)(SP + 4);
    set_data_word(at, AX);
    set_data_word((uint16_t)(at + 2), DX);
    return AX | (uint32_t)DX << 16;
}

/* Empties the arena and loads PHYS0, ICONS and BUILDING into it: 0, or 1 when one could not be
 * loaded or did not fit (reported). */
LIFTED_FAR(sprite_arena_reload) /* int (void) */
{
    uint16_t failed = 1;
    call_far_function(sprite_arena_reset, 0);
    if (!load_into_arena(PHYS0_SHEET_NAME, PHYS0_SPRITES))
        goto done;
    if (!data_long(PHYS0_SPRITES_FIRST))
        set_data_long(PHYS0_SPRITES_FIRST, data_long(PHYS0_SPRITES));
    if (!load_into_arena(ICONS_SHEET_NAME, ICON_SPRITES) || !load_into_arena(BUILDING_SHEET_NAME, BUILDING_SPRITES))
        goto done;
    if ((int16_t)data_word(SPRITE_ARENA_COUNT) < SPRITE_ARENA_SHEETS) {
        AX = ERROR_SPRITE_ARENA_FULL;
        DX = 2;
        BX = 0x2a;
        call_far_function_popping(error_report, 4, data_word(SPRITE_LOAD_SIZE), data_word(SPRITE_LOAD_SIZE + 2),
                                  data_word(SPRITE_ARENA_FREE), data_word(SPRITE_ARENA_FREE + 2));
        goto done;
    }
    failed = 0;
done:
    AX = failed;
}

/* A font (BX its name; ".FF" added when it has no extension, a leading '*' dropped from the name
 * the block is allocated with) read into a block of its own: the block, or 0. */
LIFTED_FAR(font_load) /* Font far *(char *name in BX) */
{
    uint16_t name_argument = BX;
    uint16_t entry = SP;
    SP = (uint16_t)(SP - 0x146);   /* (the original's frame) */
    uint16_t record = (uint16_t)(entry - 0x140), name = (uint16_t)(entry - 0x76), short_name = (uint16_t)(entry - 0x26);
    uint32_t block = 0, font = 0;
    set_data_word(MEMORY_ALLOCATION_KIND, 0xf);
    WW(SS, (uint16_t)(record + MADSPACK_RECORD_OPEN), 0);
    call_far_function(crt_strcpy, 2, name, name_argument);  /* (the C library's, for the registers it leaves) */
    if (!call_far_function(crt_strchr, 2, name, '.'))
        call_far_function(crt_strcat, 2, name, FONT_DEFAULT_EXTENSION);
    uint16_t base = RB(SS, name) == '*' ? (uint16_t)(name + 1) : name;
    call_far_function(crt_strncpy, 3, short_name, base, 8);
    AX = 0xffff;
    BX = FONT_OPEN_MODE;
    if (!call_far_function_popping(madspack_open, 4, name, SS, record, SS)) {
        uint32_t size = RW(SS, (uint16_t)(record + MADSPACK_RECORD_ENTRY_SIZE)) |
                        (uint32_t)RW(SS, (uint16_t)(record + MADSPACK_RECORD_ENTRY_SIZE + 2)) << 16;
        AX = (uint16_t)size;
        DX = (uint16_t)(size >> 16);
        call_far_function_popping(memory_allocate_named, 2, short_name, SS);
        block = AX | (uint32_t)DX << 16;
        if (block) {
            AX = (uint16_t)size;
            DX = (uint16_t)(size >> 16);
            call_far_function_popping(madspack_read, 6, record, SS, 1, 0, (uint16_t)block, (uint16_t)(block >> 16));
            if (AX | DX)
                font = block;
        }
    }
    if (block && !font)
        call_far_function_popping(memory_free, 2, (uint16_t)block, (uint16_t)(block >> 16));
    if (RW(SS, (uint16_t)(record + MADSPACK_RECORD_OPEN)))
        call_far_function_popping(madspack_close, 2, record, SS);
    SP = entry;
    return_long(font);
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

static uint16_t sheet_local(uint16_t offset) { return RW(SS, (uint16_t)(BP - offset)); }
static uint32_t sheet_local_long(uint16_t offset)
{
    return sheet_local(offset) | (uint32_t)sheet_local((uint16_t)(offset - 2)) << 16;
}
/* madspack_read of `size` bytes from the sheet's file into the buffer: whether read. */
static int sheet_read(uint32_t size, FarPointer to)
{
    AX = (uint16_t)size;
    DX = (uint16_t)(size >> 16);
    call_far_function_popping(madspack_read, 6, (uint16_t)(BP - SHEET_RECORD), SS, 1, 0, to.offset, to.segment);
    return (AX | DX) != 0;
}

static void sprite_sheet_load_body(void)
{
    uint16_t load_flags = sheet_local(SHEET_LOAD_FLAGS), name_argument = sheet_local(SHEET_LOAD_FLAGS + 2);
    FarPointer index = far_pointer(0, 0), sheet = far_pointer(0, 0), result = far_pointer(0, 0);
    set_data_word(MEMORY_ALLOCATION_KIND, 0xd);
    WW(SS, (uint16_t)(BP - SHEET_RECORD), 0);
    uint16_t name = (uint16_t)(BP - SHEET_NAME), memory_name = (uint16_t)(BP - SHEET_MEMORY_NAME);
    call_far_function(crt_strcpy, 2, name, name_argument);
    if (!call_far_function(crt_strchr, 2, name, '.'))
        call_far_function(crt_strcat, 2, name, SPRITE_SHEET_EXTENSION);
    call_far_function(crt_strcpy, 2, memory_name, SPRITE_SHEET_MEMORY_PREFIX);
    uint16_t short_name = name;
    call_far_function(crt_strupr, 1, name);
    if (RB(SS, name) == '*')
        short_name = (uint16_t)(name + 1);
    if (RB(SS, short_name) == 'R' && RB(SS, (uint16_t)(short_name + 1)) == 'M')
        short_name = (uint16_t)(short_name + 2);
    call_far_function(crt_strncat, 3, memory_name, short_name, 6);
    AX = 1;
    BX = SPRITE_SHEET_OPEN_MODE;
    if (call_far_function_popping(madspack_open, 4, name, SS, (uint16_t)(BP - SHEET_RECORD), SS)) {
        set_data_word(SPRITE_LOAD_ERROR, 0xffff);
        goto done;
    }
    set_data_word(SPRITE_LOAD_ERROR, 0xfffe);
    if (!sheet_read(SHEET_HEADER_SIZE, far_pointer(SS, (uint16_t)(BP - SHEET_HEADER))))
        goto done;
    int16_t count = (int16_t)sheet_local(SHEET_COUNT);
    int16_t index_size = (int16_t)(count << 4);
    int32_t sheet_size = (int16_t)(count * 12 + SHEET_SPRITES);
    uint16_t sprites_size = (uint16_t)sheet_size;
    int pixels_too = !(load_flags & SHEET_LOAD_KEEP_PACKED) && RB(SS, (uint16_t)(BP - SHEET_PACKED)) == 0;
    int32_t total = sheet_size;
    if (pixels_too)
        total = (int32_t)((uint32_t)total + sheet_local_long(SHEET_PIXELS_SIZE));
    if ((data_word(SPRITE_LOAD_DESTINATION) | data_word(SPRITE_LOAD_DESTINATION + 2)) &&
        total <= (int32_t)data_long(SPRITE_LOAD_ROOM))
        sheet = data_far_pointer(SPRITE_LOAD_DESTINATION);
    set_data_long(SPRITE_LOAD_SIZE, (uint32_t)total);
    if (far_pointer_is_null(sheet)) {
        AX = (uint16_t)total;
        DX = (uint16_t)((uint32_t)total >> 16);
        call_far_function_popping(memory_allocate_named, 2, memory_name, SS);
        sheet = far_pointer_result();
    }
    if (far_pointer_is_null(sheet)) {
        set_data_word(SPRITE_LOAD_ERROR, 0xfffc);
        goto done;
    }
    AX = (uint16_t)index_size;
    DX = (uint16_t)(index_size >> 15);
    call_far_function(memory_allocate, 0);
    index = far_pointer_result();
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
    if (sheet_local(SHEET_HEADER - 0xc) == 0) {
        AX = 0xfff9;
        DX = 2;
        BX = 0xd;
        call_far_function_popping(error_report, 4, 0, 0, 0, 0);
        goto done;
    }
    uint16_t entry = sheet_local(SHEET_RECORD_NEXT);
    /* (the palette entry's size: kept in the frame) */
    WW(SS, (uint16_t)(BP - 0x204), RW(SS, (uint16_t)(BP + entry * 10 - 0x1ba)));
    WW(SS, (uint16_t)(BP - 0x202), RW(SS, (uint16_t)(BP + entry * 10 - 0x1b8)));
    if (data_word(SPRITE_PALETTE_DESTINATION) | data_word(SPRITE_PALETTE_DESTINATION + 2)) {
        if (!sheet_read(0x300, data_far_pointer(SPRITE_PALETTE_DESTINATION)))
            goto done;
    } else {
        uint16_t position = (uint16_t)(BP - SHEET_POSITION);
        call_far_function(crt_fgetpos, 2, sheet_local(SHEET_RECORD_FILE), position);
        uint16_t skipped = sheet_local(SHEET_RECORD_NEXT);
        WW(SS, (uint16_t)(BP - SHEET_RECORD_NEXT), (uint16_t)(skipped + 1));
        uint32_t at = (RW(SS, (uint16_t)(BP + skipped * 10 - 0x1b6)) | (uint32_t)RW(SS, (uint16_t)(BP + skipped * 10 - 0x1b4)) << 16) +
                      (RW(SS, position) | (uint32_t)RW(SS, (uint16_t)(position + 2)) << 16);
        call_far_function(crt_fseek, 4, sheet_local(SHEET_RECORD_FILE), (uint16_t)at, (uint16_t)(at >> 16), 0);
    }
    set_far_byte(sheet, 0x2c, RB(SS, (uint16_t)(BP - SHEET_PACKED)));
    set_far_word(sheet, 0, sheet_local(SHEET_DRAW_MODE) != 0 && (int16_t)sheet_local(SHEET_FLAGS_WORD) < 4 ? 1 : 0);
    set_far_word(sheet, 2, sheet_local(SHEET_FLAGS_WORD));
    set_far_word(sheet, 4, sheet_local(SHEET_COUNT));
    set_far_word(sheet, 0x28, sheet_local(SHEET_LONG));
    set_far_word(sheet, 0x2a, sheet_local(SHEET_LONG - 2));
    for (int i = 0; i < 16; i++)
        set_far_word(sheet, (uint16_t)(8 + 2 * i), sheet_local((uint16_t)(SHEET_WORDS - 2 * i)));
    call_far_function_popping(far_pointer_normalize, 2, (uint16_t)(sprites_size + sheet.offset), sheet.segment);
    FarPointer pixels = far_pointer_result(), next = pixels;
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
            call_far_function_popping(far_pointer_normalize, 2, (uint16_t)(next.offset + far_word(record, 4)), next.segment);
            next = far_pointer_result();
        } else {
            set_far_word(sheet, sprite, 0);
            set_far_word(sheet, (uint16_t)(sprite + 2), 0);
        }
    }
    if (pixels_too && !sheet_read(sheet_local_long(SHEET_PIXELS_SIZE), pixels))
        goto done;
    result = sheet;
    hd_sheet_loaded(LIN(sheet.segment, sheet.offset), (const char *)&mem[LIN(SS, short_name)]);
done:
    if (sheet_local(SHEET_RECORD))
        call_far_function_popping(madspack_close, 2, (uint16_t)(BP - SHEET_RECORD), SS);
    if (!far_pointer_is_null(index))
        call_far_function_popping(memory_free, 2, index.offset, index.segment);
    if (!far_pointer_is_null(sheet) &&
        !(data_word(SPRITE_LOAD_DESTINATION) == sheet.offset && data_word(SPRITE_LOAD_DESTINATION + 2) == sheet.segment) &&
        far_pointer_is_null(result))
        call_far_function_popping(memory_free, 2, sheet.offset, sheet.segment);
    return_far(result);
}

/* A sprite sheet loaded (its name in BX, ".SS" added if it has none): into SPRITE_LOAD_DESTINATION
 * when it fits in SPRITE_LOAD_ROOM, otherwise into a block of its own (named "S$" and the name);
 * the palette into SPRITE_PALETTE_DESTINATION if set; the pixels left packed with flag 2 or a
 * compressed sheet. The sheet, or null (SPRITE_LOAD_ERROR says why). */
LIFTED_FAR(sprite_sheet_load) /* void far *(int flags in AX, char *name in BX) */
{
    PUSH(BP);
    BP = SP;
    SP = (uint16_t)(SP - 0x20e);
    PUSH(AX);
    PUSH(BX);
    PUSH(DI);
    PUSH(SI);
    sprite_sheet_load_body();
    SI = POP();
    DI = POP();
    SP = BP;
    BP = POP();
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

static uint16_t picture_read(uint16_t extension, uint16_t mode, int with_palette)
{
    uint16_t record = (uint16_t)(BP - PICTURE_RECORD), name = (uint16_t)(BP - PICTURE_NAME);
    uint16_t size = (uint16_t)(BP - PICTURE_HEIGHT);
    SI = 1;
    call_far_function(crt_strcpy, 2, name, RW(SS, (uint16_t)(BP + 6)));
    call_far_function_popping(file_name_add_default_extension, 4, extension, DS, name, SS);
    AX = 0;
    BX = mode;
    if (call_far_function_popping(madspack_open, 4, name, SS, record, SS))
        return SI;
    AX = 8;
    DX = 0;
    call_far_function_popping(madspack_read, 6, record, SS, 1, 0, size, SS);
    if (!(AX | DX))
        return SI;
    /* the surface's pixels, or its bottom left */
    DI = RW(SS, (uint16_t)(BP + 0xc));
    uint16_t segment = RW(SS, (uint16_t)(BP + 0xe));
    if (RW(SS, (uint16_t)(BP + 0x10))) {
        DX = (uint16_t)(RW(SS, (uint16_t)(BP + 8)) - RW(SS, size));
        BX = (uint16_t)(BP + 8);
        AX = 0;
        call_far_function(surface_pixel_address, 0);
        DI = AX;
        segment = DX;
    }
    int32_t pixels = (int32_t)(int16_t)RW(SS, (uint16_t)(BP - PICTURE_WIDTH)) * (int16_t)RW(SS, size);
    AX = (uint16_t)pixels;
    DX = (uint16_t)((uint32_t)pixels >> 16);
    uint16_t pixels_offset = DI;
    call_far_function_popping(madspack_read, 6, record, SS, 1, 0, DI, segment);
    if (!(AX | DX))
        return SI;
    /* (the HD layer: the picture's pixels, and its HD art if it has some) */
    hd_picture_loaded((const char *)&mem[LIN(SS, name)], &mem[LIN(segment, pixels_offset)],
                      (int16_t)RW(SS, (uint16_t)(BP - PICTURE_WIDTH)), (int16_t)RW(SS, size));
    if (with_palette) {
        AX = PICTURE_PALETTE_SIZE;
        DX = 0;
        call_far_function_popping(madspack_read, 6, record, SS, 1, 0, RW(SS, (uint16_t)(BP + 0x12)),
                                  RW(SS, (uint16_t)(BP + 0x14)));
        if (!(AX | DX))
            return SI;
    }
    call_far_function_popping(madspack_close, 2, record, SS);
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
