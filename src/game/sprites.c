/* The sprite arena and the fonts (overlay 27): the sprite sheets used everywhere (PHYS0.SS,
 * ICONS.SS, BUILDING.SS) are loaded one after the other into a block of SPRITE_ARENA_SIZE bytes;
 * a font (*.FF) is read from its MADSPACK file into a block of its own. */
#include "game.h"
#include "lift.h"

enum {
    SPRITE_LOAD_DESTINATION = 0x23f6,   /* far pointer: where sprite_sheet_load puts the next sheet
                                           (0: a block of its own) */
    SPRITE_LOAD_ROOM = 0xa61e,          /* long: the bytes it may take there */
    SPRITE_LOAD_SIZE = 0xa61a,          /* long: the bytes the sheet loaded took */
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
