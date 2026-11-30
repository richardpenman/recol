/* The player's orders and the map's input (overlay 01, orders*.c, map_input.c ...): helpers and
 * the GAME.TXT sections of the data segment. */
#ifndef RECOL_ORDERS_H
#define RECOL_ORDERS_H

#include "ai.h"

/* The unit the player gives orders to (HEADER_UNIT_INDEX: -1 when none). */
static inline int16_t selected_unit(void) { return (int16_t)data_word(HEADER_UNIT_INDEX); }
static inline void set_unit_orders(int16_t unit, uint8_t orders) { set_unit_byte(unit, UNIT_ORDERS, orders); }
static inline int unit_is_ship_type(int16_t unit) { return is_ship_type(unit_type_of(unit)); }
static inline int independence_declared(void) { return data_byte(HEADER_FLAGS) & HEADER_FLAG_INDEPENDENCE; }
static inline int cheat_mode(void) { return data_byte(HEADER_FLAGS_HIGH) & HEADER_FLAG_CHEAT_MODE; }
/* The tutorial's hints are on: selecting a unit may show one (and wait for the player). */
static inline int tutorial_on(void) { return data_byte(HEADER_FLAGS) & HEADER_FLAG_TUTORIAL; }

/* The result (none, a word), and no 32-bit or byte result left claimed by a callee replacement. */
static inline void orders_return_void(void)
{
    return_nothing();
    lift_result_long = 0;
    lift_result_byte = 0;
}
static inline void orders_return_word(uint16_t value)
{
    AX = value;
    lift_result_long = 0;
    lift_result_byte = 0;
}

/* The original's stack frame (enter locals, 0 and the registers it saves), so that the calls
 * made from the replacement find the stack where the original's do; its arguments and locals
 * (bp - offset) are reached through BP. */
static inline void orders_frame_open(uint16_t locals, int saved_registers)
{
    PUSH(BP);
    BP = SP;
    SP = (uint16_t)(SP - locals - 2 * saved_registers);
}
static inline void orders_frame_close(void)
{
    SP = BP;
    BP = POP();
}
static inline uint16_t orders_arg(int n) { return RW(SS, (uint16_t)(BP + 6 + 2 * n)); }
static inline uint16_t orders_local(uint16_t offset) { return (uint16_t)(BP - offset); }
static inline uint16_t local_word(uint16_t offset) { return RW(SS, (uint16_t)(BP - offset)); }
static inline void set_local_word(uint16_t offset, uint16_t value) { WW(SS, (uint16_t)(BP - offset), value); }

static inline int16_t show_with_advisor(uint16_t section, uint16_t advisor)
{
    return (int16_t)CALLF(message_show_with_advisor, section, advisor);
}
static inline int16_t show_game_text(uint16_t section)
{
    BX = section;
    return (int16_t)CALLF0(message_show_game_text);
}
static inline FarPointer load_game_message(uint16_t section)
{
    AX = section;
    BX = GAME_TEXT_FILE;
    DX = 0;
    CALLF0(message_load);
    return far_pointer(DX, AX);
}
static inline void sound_effect(uint16_t command)
{
    AX = command;
    CALLF0(sound_command);
}
static inline void redraw_map_view(void) { CALLF(map_view_redraw, 1); }
static inline int16_t stack_at(int16_t x, int16_t y)
{
    AX = (uint16_t)x;
    DX = (uint16_t)y;
    return (int16_t)CALLF0(unit_stack_at);
}
static inline int16_t next_on_tile(int16_t unit)
{
    AX = (uint16_t)unit;
    return (int16_t)CALLF0(unit_next_on_tile);
}
static inline int16_t colony_on(int16_t x, int16_t y) { return (int16_t)CALLF(colony_at, U16(x), U16(y)); }
static inline uint16_t unit_type_name_index(uint8_t type)
{
    return data_word((uint16_t)(UNIT_TYPES + type * UNIT_TYPE_SIZE + UNIT_TYPE_NAME));
}

/* GAME.TXT sections (their names in the data segment). */
enum {
    LANDHO_SECTION = 0x8a2,             /* "LANDHO": the country's name asked */
    TUTORIAL2_SECTION = 0x8a9,          /* "TUTORIAL2" */
    TEST_SECTION = 0x91d,               /* "TEST" (DEBUG.TXT's) */
    DEBUG_FILE = 0x922,                 /* "DEBUG": DEBUG.TXT */
    OVERBOARD_SECTION = 0x928,          /* "OVERBOARD": the goods to throw overboard */
    HAVE_TREATY_SECTION = 0x932,        /* "HAVETREATY": fortifying next to a nation's colony */
    NO_PLOW_SECTION = 0x93d,            /* "NOPLOW": already plowed */
    INDIAN_FOREST_SECTION = 0x944,      /* "INDIANFOREST": the natives' land, to clear or plow */
    LAND_BRIBE_SECTION = 0x951,       /* "INDIANBRIBE": the land paid for */
    NO_ROAD_SECTION = 0x95d,            /* "NOROAD": already a road */
    INDIAN_ROAD_SECTION = 0x964,        /* "INDIANROAD": the natives' land, for a road */
    LAND_BRIBE_SECTION_2 = 0x96f,     /* "INDIANBRIBE" again */
    EUROPE_NOT_LEAVE_SECTION = 0x97b,   /* "EUROPENOTLEAVE": no sailing to Europe after independence */
    NO_COLONIES_EITHER_SECTION = 0x98a, /* "NOCOLONIESEITHER": no colony founded after independence */
    SEA_COLONY_SECTION = 0x99b,         /* "SEACOLONY" */
    TOO_NEAR_SECTION = 0x9a5,           /* "TOONEAR": next to a colony */
    TOO_MOUNTAIN_SECTION = 0x9ad,       /* "TOOMOUNTAIN" */
    TOO_NEAR_BUILD_SECTION = 0x9b9,     /* "TOONEARBUILD": another unit of the tile founding one */
    NO_PORT_SECTION = 0x9c6,            /* "NOPORT": not on the coast */
    TUT_NO_SPACES_SECTION = 0x9cd,      /* "TUTNOSPACES": few good tiles around */
    TUT_NO_LUMBER_SECTION = 0x9d9,      /* "TUTNOLUMBER": no forest around */
    TOO_MANY_COLONIES_SECTION = 0x9e5,  /* "TOOMANYCOLONIES" */
    DISBAND_SHIP_SECTION = 0x9f5,       /* "DISBANDSHIP": a ship with units aboard */
    SURE_DISBAND_SECTION = 0xa01,       /* "SUREDISBAND" */
    SURE_DISBAND_COLONY_SECTION = 0xa0d,    /* "SUREDISBAND" again (a colony, in cheat mode) */
    OPEN_PARENTHESIS = 0xa19,           /* " (" */
    CLOSE_PARENTHESIS = 0xa1c,          /* ")" */
    EUROPE_NOT_LEAVE_SECTION_2 = 0xa1e, /* "EUROPENOTLEAVE" again (go to Europe) */
    ORDERS_TRADE_NONE_SECTION = 0xa2d,         /* "TRADENONE": no trade route defined */
    ORDERS_TRADE_SELECT_SECTION = 0xa37,       /* "TRADESELECT" */
    VERSION_STRING = 0x80c,             /* "3.0" */
    VERSION_DATE_STRING = 0x810,        /* "7-Feb-95" */
};

/* unit_choose_destination's answer for Europe. */
enum { GOTO_EUROPE = 999 };

enum {
    SOUND_FORTIFY = 0x58,           /* the sound command of a unit fortifying */
    /* in a European nation's relation to another (EUROPEAN_NATION_RELATIONS): the other broke their
       treaty, fortifying next to its colony (less certain) */
    RELATION_TREATY_BROKEN = 0x02,
};

/* The ORDERS menu's options (menu_bar_create; MENU.TXT's @ORDERS lines in this order). */
enum {
    ORDER_ACTIVATE = 0x300,
    ORDER_WAIT = 0x301,
    ORDER_FORTIFY = 0x302,          /* a land unit's */
    ORDER_FORTIFY_SHIP = 0x303,     /* a ship's */
    ORDER_SENTRY = 0x304,
    ORDER_BUILD_COLONY = 0x310,
    ORDER_JOIN_COLONY = 0x311,
    ORDER_CLEAR_FOREST = 0x312,
    ORDER_PLOW = 0x313,
    ORDER_ROAD = 0x314,
    ORDER_LOAD = 0x315,
    ORDER_UNLOAD = 0x316,
    ORDER_PILLAGE = 0x317,          /* always hidden */
    ORDER_SEPARATOR_1 = 0xff,
    ORDER_GO_TO_PORT = 0x320,
    ORDER_GO_TO_PLACE = 0x321,
    ORDER_TRADE_ROUTE = 0x322,
    ORDER_RETURN_TO_EUROPE = 0x323,
    ORDER_SEPARATOR_2 = 0x100,
    ORDER_NO_ORDERS = 0x330,
    ORDER_DUMP_CARGO = 0x331,
    ORDER_DISBAND = 0x332,
};

/* The map's input (map_process_input and the turn). */
enum {
    PLAYER_GAVE_ORDERS = 0x97b0,    /* word: the player was asked for orders this turn (out of the view
                                       mode): when no unit wants orders any more the turn ends */
    HEADER_FLAG_END_OF_TURN = 0x08, /* HEADER_FLAGS_HIGH: the End of Turn option (the turn waits) */
    KEY_HANDLED = 0x930a,           /* word: the key read was taken by the menus or the map */
    ALT_ALONE = 0xb96,              /* word: Alt is down and nothing else was pressed (released, it
                                       pulls the first menu down) */
    MOUSE_POINTER_CHANGED = 0xb94,  /* byte: the pointer is not the arrow (put back once released) */
    MAP_INPUT_CLOCK = 0x97e8,       /* long: the clock in map_process_input's loop */
    CURSOR_BLINK_TIME = 0x97ec,     /* long: the clock at the cursor's next blink */
    CHEAT_CODE_PROGRESS = 0xb92,    /* word: the keys of the cheat code typed so far (Alt-W, Alt-I) */
    MOUSE_AREA = 0x933e,            /* word: mouse_screen_area's last answer */
    MOUSE_PRESSED_AREA = 0x9328,    /* word: the area of the last press */
    CURSOR_BLINK_TICKS = 20,
    BIOS_SEGMENT = 0x40,
    BIOS_SHIFT_STATE = 0x17,        /* byte: the keyboard's modifiers */
    BIOS_ALT_DOWN = 0x08,
    CHEAT_MENU_ITEM = 6,            /* the menu bar's item shown in the cheat mode */
    DOS_YES_SECTION = 0xb8b,        /* "DOSYES": quit the game? */
    FORM_COMMAND = 0x00,            /* word of the menu bar's form: the command chosen (0: none) */
    FORM_FIRST_ITEM = 0x38,         /* far pointer: its first menu */
};

/* The game options (GAMEOPTIONS) in HEADER_FLAGS_HIGH (with HEADER_FLAG_END_OF_TURN and
 * HEADER_FLAG_CHEAT_MODE). */
enum {
    OPTION_INDIAN_MOVES = 0x80,     /* the natives' moves shown */
    OPTION_FOREIGN_MOVES = 0x40,    /* the other Europeans' */
    OPTION_FAST_SLIDE = 0x10,       /* fast piece slide */
    OPTION_AUTOSAVE = 0x04,
    OPTION_COMBAT_ANALYSIS = 0x02,
    OPTION_NO_WATER_CYCLING = 0x01, /* water colour cycling off */
};

/* The dialogs' texts. */
enum {
    MEMORY_SECTION = 0xa43,             /* "MEMORY" (DEBUG.TXT) */
    DEBUG_FILE_3 = 0xa4a,               /* "DEBUG" */
    EMPTY_STRING = 0xa50,               /* "" */
    FIND_CITY_SECTION = 0xa51,          /* "FINDCITY" */
    NO_CITY_SECTION = 0xa5a,            /* "NOCITY" */
    GAME_OPTIONS_SECTION = 0xa61,       /* "GAMEOPTIONS" */
    COLONY_OPTIONS_SECTION = 0xa6d,     /* "COLONYOPTIONS" */
    SOUND_OPTIONS_SECTION = 0xa7b,      /* "SOUNDOPTIONS" */
    PICK_MUSIC_SECTION = 0xa88,         /* "PICKMUSIC" */
    PICK_INDEPENDENCE_SECTION = 0xa92,  /* "PICKINDEPENDENCE" */
    PICK_MILITARY_SECTION = 0xaa3,      /* "PICKMILITARY" */
    PICK_INDIAN_SECTION = 0xab0,        /* "PICKINDIAN" */
    DEBUG_OPTIONS_SECTION = 0xabb,      /* "OPTIONS" (DEBUG.TXT) */
    DEBUG_FILE_2 = 0xac3,               /* "DEBUG" */
};

/* key_read's codes (the extended keys: the scan code + 0x100). */
enum {
    KEY_ENTER = 0x0d,
    KEY_SPACE = 0x20,
    KEY_CTRL_Q = 0x11,
    KEY_CTRL_X = 0x18,
    KEY_ESCAPE = 0x1b,
    KEY_ALT_W = 0x111,
    KEY_ALT_I = 0x117,
    KEY_ALT_K = 0x125,
    KEY_ALT_N = 0x131,
    KEY_HOME = 0x147,
    KEY_UP = 0x148,
    KEY_PAGE_UP = 0x149,
    KEY_LEFT = 0x14b,
    KEY_RIGHT = 0x14d,
    KEY_END = 0x14f,
    KEY_DOWN = 0x150,
    KEY_PAGE_DOWN = 0x151,
};

#endif
