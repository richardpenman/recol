/* The status panel (overlay 09), right of the map view on the 320x200 screen (x 240 to 319, y 50
 * to 199): the season and year, the treasury and tax rate, the selected unit (or the cursor's
 * tile in view mode) with its moves, place, specialty and orders, the tile's terrain and what is
 * on it (a river, a road, a plowed field, a special resource, a rumour), the cargo the unit
 * carries, the colony or village there, the units of the tile's stack, and "End of Turn".
 *
 * Each is the original's plain behaviour, run with the machine state of its far call and without
 * its final retf: the replacements in widescreen.c place the panel on the resizable screen around
 * them and return. They are void (AX, BX, CX, DX left as their last calls leave them). These
 * functions call each other through their far entries, as the original does. */
#include "frame.h"

enum {
    PANEL_LEFT = 0xf1,              /* the panel's rectangle below the minimap */
    PANEL_TOP = 0x32,
    PANEL_WIDTH = 0x4f,
    PANEL_HEIGHT = 0x96,
    PANEL_COLOUR = 0x22,            /* its fill without a background pattern */
    PANEL_TEXT_X = 0xf2,            /* where its texts start */
    PANEL_TEXT_Y = 0x33,
    PANEL_OUTLINE_LEFT = 0xf0,      /* the outline round the panel and the minimap (colour 0) */
    PANEL_OUTLINE_TOP = 0x31,
    PANEL_OUTLINE_RIGHT = 0x140,
    PANEL_OUTLINE_BOTTOM = 0xc8,
    PANEL_LAST_UNIT_Y = 0xb8,       /* no unit of the stack drawn from here down ("+ More +") */
    PANEL_END_OF_TURN_BOTTOM = 0xc6,
    UNIT_ROW_HEIGHT = 0x12,         /* a unit (16 pixels) and its texts */
    UNIT_TEXT_X = 0x12,             /* the texts right of it */
    SETTLEMENT_TEXT_X = 0x14,       /* the texts right of a colony or village */
    UNIT_SCALE = 100,               /* unit_draw's, colony_draw's, village_draw's full size */
    UNIT_WIDTH = 0x10,
    UNIT_DRAW_FOREIGN = 0xa0,       /* unit_draw's flags for another nation's unit */
    DETAIL_COLOUR = GAME_COLORS + 6,    /* byte: @COLORS' seventh, the colour of the units' details */
    MOVES_THIRDS_TEXT = 0x1498,     /* "/3": after the thirds of a move */
    LABEL_WILDERNESS = 0x2ddc,      /* LABELS.TXT: "Wilderness" */
    LABEL_LAND = 0x2dde,            /* "Land", after a tribe's adjective */
    LABEL_LOST_CITY_RUMOUR = 0x2dd8,
    LABEL_ALARMED_BY = 0x2e08,
    LABEL_ASK = 0x2e42,             /* "Ask:", before the cargo a computer player's colony wants */
    LABEL_MORE_UNITS = 0x2e8c,      /* "+ More +" */
    INFO_MOVES = INFO_LABELS + 0,   /* @INFO: "Moves:" */
    INFO_PLACE = INFO_LABELS + 2,   /* "Locat:" */
    INFO_CARGO = INFO_LABELS + 4,   /* "With:" (a unit's cargo) */
    INFO_GOODS = INFO_LABELS + 6,   /* "With:" (a colony's goods) */
    CARGO_ICON_FULL = 0x17,         /* ICONS.SS: a cargo's icon (+ the cargo): 100 or more */
    CARGO_ICON_PARTIAL = 0x27,      /* below 100 */
    ICON_SPRITE_SIZE = 12,          /* a sprite's record in a sheet: its width at +0x3e, */
    ICON_SPRITE_WIDTH = 0x3e,       /* its height at +0x40 */
    ICON_CARGO_HEIGHT = CARGO_ICON_FULL * ICON_SPRITE_SIZE + 0x40,
    HEADER_FLAG_HIGH_NUMBERS = 0x20,    /* HEADER_FLAGS_HIGH: unit numbers and land regions shown */
    DEBUG_FLAG_TRIBE_ALARM = 0x01,  /* DEBUG_FLAGS: the tribes' alarm listed */
    CAPITAL_LEVEL = 4,              /* the TRIBE_LEVEL_NAMES record of a capital */
    TRIBE_LEVEL_SETTLEMENT = 2,     /* its settlement's name */
    TERRAIN_LAYER_RIVER = 0x40,     /* map_terrain's byte: a river; with 0x80 a major one */
    TERRAIN_LAYER_MAJOR_RIVER = 0x80,
    REGION_HIGH_SEAS = 1,           /* map_region of the ocean that is no lake */
    TERRAIN_LAKE = -1,              /* text_append_terrain_name's lake */
    OTHER_NAME_MAJOR_RIVER = 2,     /* OTHER_NAMES: Forest, River, Major River, Minor River, */
    OTHER_NAME_MINOR_RIVER = 3,     /* Unexplored */
    OTHER_NAME_UNEXPLORED = 4,
    ORDERS_AI_12 = 12,              /* (NAMES.TXT: "No Orders"; a unit with it is shown going to its
                                       UNIT_GOTO_X, UNIT_GOTO_Y) */
    TRIBE_COUNT = 8,
    MOST_GOODS_SHOWN = 5,
    HORSES_KEPT = 150,              /* a colony's horses shown only from these up */
    GOODS_SHOWN_AT_MOST = 100,      /* a colony's goods weighed up to this amount */
};

static uint8_t tiny_font_height(void) { return far_byte(data_far_pointer(TINY_FONT), 0); }
static uint16_t icon_word(uint16_t offset) { return far_word(data_far_pointer(ICON_SPRITES), offset); }
static uint16_t icon_width(uint16_t sprite)
{
    return icon_word((uint16_t)(sprite * ICON_SPRITE_SIZE + ICON_SPRITE_WIDTH));
}
/* A European nation's bit in a unit's UNIT_NATION byte or a tile's visibility (0x10 << nation). */
static uint16_t nation_bit(uint8_t nation) { return (uint16_t)((uint32_t)0x10 << (nation & 0x1f)); }
static uint16_t cargo_worth(uint16_t nation, uint16_t cargo)
{
    return (uint16_t)(data_byte((uint16_t)(EUROPEAN_SELL_PRICES + (nation << 4) + cargo)) << 4);
}

static void draw_icon(uint16_t sprite, uint16_t x, uint16_t y)
{
    FarPointer sheet = data_far_pointer(ICON_SPRITES);
    AX = sprite;
    DX = x;
    BX = SCREEN_SURFACE;
    call_far_function_popping(sprite_draw, 3, y, sheet.offset, sheet.segment);
}

/* ---- the background, the panel shown ---- */

/* The panel's rectangle filled (the background pattern tiled, or colour 0x22), and the outline
 * round the panel and the minimap. */
void status_panel_draw_background_body(void)
{
    uint16_t pattern = data_word(BACKGROUND_PATTERN);
    if (!pattern) {
        AX = PANEL_LEFT;
        DX = PANEL_TOP;
        BX = PANEL_WIDTH;
        call_far_function_popping(fill_rectangle, 6, PANEL_COLOUR, PANEL_HEIGHT, SURFACE_WORDS(SCREEN_SURFACE));
    } else {
        call_far_function(surface_blit_tiled, 14, SURFACE_WORDS(SCREEN_SURFACE), SURFACE_WORDS(pattern), PANEL_LEFT,
                          PANEL_TOP, PANEL_WIDTH, PANEL_HEIGHT, 0, 0);
    }
    AX = PANEL_OUTLINE_LEFT;
    DX = PANEL_OUTLINE_TOP;
    BX = PANEL_OUTLINE_RIGHT;
    call_far_function_popping(draw_rectangle_outline, 6, 0, PANEL_OUTLINE_BOTTOM, SURFACE_WORDS(SCREEN_SURFACE));
    return_nothing();
}

/* The panel's rectangle copied to the display. */
void status_panel_show_body(void)
{
    AX = PANEL_LEFT;
    DX = PANEL_TOP;
    BX = AX;
    call_far_function_popping(screen_show_rectangle, 3, PANEL_HEIGHT, PANEL_WIDTH, PANEL_TOP);
    return_nothing();
}

/* ---- a line in parentheses (int value, int *x, int *y) ---- */

/* "(name)" at (*x, *y) with the tiny font, *y moved to the next line; `append` adds the name for
 * the value to the text (in the original's frame: enter 0x50, SI kept). */
static void draw_named_line(void (*append)(uint16_t text, uint16_t value))
{
    frame_enter(0x50);
    PUSH(SI);
    uint16_t value = frame_arg(0), x_at = frame_arg(1), y_at = frame_arg(2);
    uint16_t text = lea(0x50);
    slb(0x50, 0);
    CALLF(text_append_open_parenthesis, text);
    append(text, value);
    CALLF(text_append_close_parenthesis, text);
    SI = x_at;
    CALLF(tiny_text_draw, text, SS, data_word(x_at), data_word(y_at));
    FarPointer font = data_far_pointer(TINY_FONT);
    ES = font.segment;
    AX = (uint16_t)(far_byte(font, 0) + 1);
    BX = y_at;
    set_data_word(y_at, (uint16_t)(data_word(y_at) + AX));
    SI = POP();
    frame_leave();
    return_nothing();
}

static void append_terrain_name(uint16_t text, uint16_t terrain) { CALLF(text_append_terrain_name, text, terrain); }

static void append_other_name(uint16_t text, uint16_t index)
{
    CALLF(text_append_table_string, text, data_word((uint16_t)(OTHER_NAMES + index * 2)));
}

/* (int terrain, int *x, int *y): the terrain type's name (TERRAIN_LAKE: a lake). */
void status_panel_draw_terrain_line_body(void) { draw_named_line(append_terrain_name); }

/* (int other_name, int *x, int *y): an OTHER_NAMES entry (a river, the unexplored). */
void status_panel_draw_feature_line_body(void) { draw_named_line(append_other_name); }

/* (int show): "End of Turn" at END_OF_TURN_Y, in colour 15 while the cursor's blink shows it, 0
 * between; with `show` copied to the display. */
void status_panel_draw_end_of_turn_body(void)
{
    frame_enter(2);
    uint16_t colour = data_word(CURSOR_SHOWN) ? 0x0f : 0;
    call_far_function(string_table_entry_far, 1, data_word(LABEL_END_OF_TURN));
    call_far_function(tiny_text_draw_colored, 5, AX, DX, PANEL_TEXT_X, data_word(END_OF_TURN_Y), colour);
    if (frame_arg(0)) {
        uint16_t height = tiny_font_height();
        ES = data_word(TINY_FONT + 2);
        AX = PANEL_LEFT;
        DX = data_word(END_OF_TURN_Y);
        BX = AX;
        call_far_function_popping(screen_show_rectangle, 3, height, PANEL_WIDTH, data_word(END_OF_TURN_Y));
    }
    frame_leave();
    return_nothing();
}

/* (int unit, int x, int y): the icons of the unit's cargo at (x, y), the most valuable hold first
 * (the nation's selling price times the amount; muskets and tools last, horses before them), a
 * full load's icon or a partial load's; x (the argument) moves past each. */
void status_panel_draw_cargo_body(void)
{
    enum { C_ORDER = 6, C_KEYS = 0x1e };    /* 6 bytes, 6 words (sort_keys_with_bytes) */
    frame_enter(0x20);
    PUSH(SI);
    int16_t unit = frame_int(0);
    int16_t holds = unit_byte(unit, UNIT_CARGO_COUNT);
    for (int16_t hold = 0; hold < holds; hold++) {
        WB(SS, (uint16_t)(lea(C_ORDER) + hold), (uint8_t)hold);
        uint16_t cargo = CALLF(unit_cargo_type, U16(unit), U16(hold));
        uint16_t amount = CALLF(unit_cargo_amount, U16(unit), U16(hold));
        uint16_t worth = cargo_worth((uint16_t)unit_nation_of(unit), cargo);
        if (cargo == MUSKETS)
            worth = 0;
        if (cargo == TOOLS)
            worth = 0;
        if (cargo == HORSES)
            worth = 1;
        WW(SS, (uint16_t)(lea(C_KEYS) + 2 * hold), (uint16_t)(worth * amount));
    }
    AX = (uint16_t)holds;
    call_far_function_popping(sort_keys_with_bytes, 4, lea(C_KEYS), SS, lea(C_ORDER), SS);
    for (int16_t i = 0; i < holds; i++) {
        uint16_t hold = RB(SS, (uint16_t)(lea(C_ORDER) + i));
        uint16_t cargo = CALLF(unit_cargo_type, U16(unit), hold);
        int16_t amount = (int16_t)CALLF(unit_cargo_amount, U16(unit), hold);
        uint16_t sprite = (uint16_t)((amount < 100 ? CARGO_ICON_PARTIAL : CARGO_ICON_FULL) + cargo);
        draw_icon(sprite, frame_arg(1), frame_arg(2));
        WW(SS, (uint16_t)(BP + 8), (uint16_t)(frame_arg(1) + icon_width(sprite) + 1));
    }
    SI = POP();
    frame_leave();
    return_nothing();
}

/* ---- the whole panel ---- */

/* Frame offsets of status_panel_draw's locals that its calls see (enter 0xc0). */
enum {
    D_TEXT = 0x56,          /* chars: the line being built */
    D_X = 0x6e,             /* word: the texts' left */
    D_Y = 0x72,             /* word: the next line's top (moved by status_panel_draw_*_line) */
    D_ORDER = 0x66,         /* 16 bytes: a colony's goods by worth (sort_keys_with_bytes) */
    D_KEYS = 0xa6,          /* 16 words: their worth */
};

static uint16_t text(void) { return lea(D_TEXT); }
static void clear_text(void) { slb(D_TEXT, 0); }
static uint16_t panel_x(void) { return lw(D_X); }
static int16_t panel_y(void) { return li(D_Y); }
static void set_panel_y(int value) { slw(D_Y, value); }
static int16_t line_height(void) { return (int16_t)(tiny_font_height() + 1); }
static void next_line(void) { set_panel_y(panel_y() + line_height()); }

static void append_string(uint16_t index) { CALLF(text_append_table_string, text(), index); }
static void append_label(uint16_t label) { append_string(data_word(label)); }
static void append_space(void) { CALLF(text_append_space, text()); }
static void append_number(uint16_t value) { CALLF(text_append_number, text(), SS, value); }
static void append_open(void) { CALLF(text_append_open_parenthesis, text()); }
static void append_close(void) { CALLF(text_append_close_parenthesis, text()); }
static uint16_t cursor_x(void) { return data_word(CURSOR_X); }
static uint16_t cursor_y(void) { return data_word(CURSOR_Y); }

/* The text at (x, y); its right end. */
static uint16_t draw_text(uint16_t x, int y) { return CALLF(tiny_text_draw, text(), SS, x, U16(y)); }
static void draw_detail(uint16_t x, int y)
{
    CALLF(tiny_text_draw_colored, text(), SS, x, U16(y), data_byte(DETAIL_COLOUR));
}
/* A string of the string table at (x, y). */
static void draw_string(uint16_t index, uint16_t x, int y)
{
    call_far_function(string_table_entry_far, 1, index);
    CALLF(tiny_text_draw, AX, DX, x, U16(y));
}
static void draw_line(void)
{
    draw_text(panel_x(), panel_y());
    next_line();
}
/* "(name)" as a line. */
static void draw_parenthesized_line(uint16_t index)
{
    clear_text();
    append_open();
    append_string(index);
    append_close();
    draw_line();
}

/* "Locat: (x,y)": the cursor's tile. */
static void append_cursor_place(void)
{
    append_label(INFO_PLACE);
    append_space();
    append_open();
    append_number(cursor_x());
    CALLF(text_append_comma, text());
    append_number(cursor_y());
    append_close();
}
static void append_cursor_region(void)
{
    append_space();
    append_number((uint8_t)CALLF(map_region, cursor_x(), cursor_y()));
}
static int numbers_shown(void) { return (data_byte(HEADER_FLAGS_HIGH) & HEADER_FLAG_HIGH_NUMBERS) != 0; }

/* Where the unit goes (text_append_tile_location: a colony's name, (x,y), at sea its home port). */
static void append_unit_destination(int16_t unit)
{
    CALLF(text_append_tile_location, text(), unit_byte(unit, UNIT_GOTO_X), unit_byte(unit, UNIT_GOTO_Y),
          U16(unit_nation_of(unit)), 1);
}
static void append_unit_trade_route(int16_t unit)
{
    append_number((uint16_t)(CALLF(unit_trade_route, U16(unit)) + 1));
}
static uint16_t unit_type_name(int16_t unit)
{
    return data_word((uint16_t)(UNIT_TYPES + unit_type_of(unit) * UNIT_TYPE_SIZE + UNIT_TYPE_NAME));
}
static uint16_t order_name(uint8_t orders) { return data_word((uint16_t)(ORDER_NAMES + 2 * orders)); }
static int carries_cargo(int16_t unit)
{
    return unit_type_byte(unit_type_of(unit), UNIT_TYPE_CARGO) && unit_byte(unit, UNIT_CARGO_COUNT);
}

/* The selected unit (outside view mode): its picture, its moves left (whole and thirds) and the
 * cursor's place right of it; then its nation and type, its specialty, a pioneer's tools, a
 * treasure's gold, its orders. */
static void draw_selected_unit(void)
{
    int16_t top = panel_y();
    set_panel_y(top + 2);
    int16_t unit = (int16_t)data_word(HEADER_UNIT_INDEX);
    AX = U16(unit);
    DX = 0;
    BX = panel_x();
    call_far_function_popping(unit_draw, 3, UNIT_SCALE, UNIT_WIDTH, U16(top));
    uint16_t text_x = (uint16_t)(panel_x() + UNIT_TEXT_X);
    clear_text();
    append_label(INFO_MOVES);
    append_space();
    int16_t moves = (int16_t)((uint8_t)CALLF(unit_movement_points, U16(unit)) - unit_byte(unit, UNIT_MOVES_USED));
    if (moves < 0)
        moves = 0;
    int16_t thirds = (int16_t)(moves % 3);
    moves = (int16_t)(moves / 3);
    if (moves || !thirds) {
        append_number(U16(moves));
        if (thirds)
            append_space();
    }
    if (thirds) {
        append_number(U16(thirds));
        CALLF(crt_strcat, text(), MOVES_THIRDS_TEXT);
    }
    draw_text(text_x, panel_y());
    next_line();
    clear_text();
    append_cursor_place();
    if (numbers_shown() && (data_word(REVEAL_MAP) || data_word(FIXED_VIEWING_NATION)))
        append_cursor_region();
    draw_text(text_x, panel_y());

    set_panel_y(top + UNIT_ROW_HEIGHT);
    clear_text();
    if (data_word(REVEAL_MAP) && numbers_shown()) {
        append_number(U16(unit));
        append_space();
    }
    append_string(data_word((uint16_t)(NATION_ABBREVIATIONS + 2 * unit_nation_of(unit))));
    append_space();
    append_string(unit_type_name(unit));
    draw_line();
    if ((int16_t)CALLF(unit_job, U16(unit)) >= 0) {
        clear_text();
        CALLF(text_append_unit_specialty, text(), U16(unit), 1);
        draw_detail(panel_x(), panel_y());
        next_line();
    }
    if (unit_type_of(unit) == PIONEER) {
        clear_text();
        append_open();
        append_number(unit_byte(unit, UNIT_TOOLS));
        append_space();
        append_label(CARGO_NAMES + 2 * TOOLS);
        append_close();
        draw_detail(panel_x(), panel_y());
        next_line();
    }
    if (unit_type_of(unit) == TREASURE) {
        clear_text();
        append_open();
        append_label(LABEL_TREASURY);
        append_space();
        append_number((uint16_t)(unit_byte(unit, UNIT_SPECIALTY) * 100));   /* (a treasure's gold in hundreds) */
        append_close();
        draw_detail(panel_x(), panel_y());
        next_line();
    }
    clear_text();
    append_string(order_name(unit_byte(unit, UNIT_ORDERS)));
    append_space();
    if (unit_byte(unit, UNIT_ORDERS) == ORDERS_GO_TO) {
        append_unit_destination(unit);
    } else if (unit_byte(unit, UNIT_ORDERS) == ORDERS_TRADE_ROUTE) {
        append_unit_trade_route(unit);
        append_open();
        append_unit_destination(unit);
        append_close();
    }
    draw_detail(panel_x(), panel_y());
    next_line();
}

/* In view mode (or with another nation's unit selected): the cursor's place, and whose land the
 * tile is (a European country, a tribe's, the wilderness) when the viewer sees it. */
static void draw_cursor_place(int visible)
{
    clear_text();
    append_cursor_place();
    if (data_word(REVEAL_MAP) || data_word(FIXED_VIEWING_NATION))
        append_cursor_region();
    draw_line();
    if (!visible || CALLF(map_is_water, cursor_x(), cursor_y()))
        return;
    clear_text();
    int16_t owner = (int8_t)CALLF(map_occupant_nation, cursor_x(), cursor_y());
    if (owner < 0) {
        append_label(LABEL_WILDERNESS);
    } else if (owner < EUROPEAN_NATION_COUNT) {
        CALLF(crt_strcat, text(), CALLF(player_country_name, U16(owner)));
    } else {
        append_label((uint16_t)(TRIBE_NAMES + (owner - EUROPEAN_NATION_COUNT) * TRIBE_NAMES_SIZE + TRIBE_NAME_ADJECTIVE));
        append_space();
        append_label(LABEL_LAND);
    }
    draw_line();
}

static void draw_feature_line(uint16_t name)
{
    call_far_function(status_panel_draw_feature_line, 3, name, lea(D_X), lea(D_Y));
}

/* The cursor's tile: its terrain (an ocean apart from the high seas as a lake) and river, a road
 * (or a settlement), a plowed field, a special resource, a rumour; unexplored when the viewer does
 * not see it. */
static void draw_tile(int visible)
{
    uint8_t terrain = (uint8_t)CALLF(map_terrain, cursor_x(), cursor_y());
    if (!visible) {
        draw_feature_line(OTHER_NAME_UNEXPLORED);
        return;
    }
    int16_t type = (int16_t)CALLF(map_terrain_type, cursor_x(), cursor_y());
    if (type == TERRAIN_OCEAN && (uint8_t)CALLF(map_region, cursor_x(), cursor_y()) != REGION_HIGH_SEAS)
        type = TERRAIN_LAKE;
    call_far_function(status_panel_draw_terrain_line, 3, U16(type), lea(D_X), lea(D_Y));
    if (terrain & TERRAIN_LAYER_RIVER)
        draw_feature_line((terrain & TERRAIN_LAYER_MAJOR_RIVER) ? OTHER_NAME_MAJOR_RIVER : OTHER_NAME_MINOR_RIVER);
    if ((uint8_t)CALLF(map_flags, cursor_x(), cursor_y()) & (TILE_ROAD | TILE_HAS_SETTLEMENT))
        draw_parenthesized_line(data_word(LABEL_ROAD));
    if ((uint8_t)CALLF(map_flags, cursor_x(), cursor_y()) & TILE_PLOWED)
        draw_parenthesized_line(data_word(LABEL_PLOWED));
    int16_t resource = (int16_t)CALLF(map_special_resource, cursor_x(), cursor_y());
    if (resource != -1)
        draw_parenthesized_line(data_word((uint16_t)(RESOURCE_NAMES + 2 * resource)));
    if (CALLF(map_has_rumour, cursor_x(), cursor_y()))
        draw_parenthesized_line(data_word(LABEL_LOST_CITY_RUMOUR));
}

/* The label at y + 2, for icons right of it: the text's right end + 1. */
static uint16_t draw_icon_title(uint16_t label)
{
    clear_text();
    append_label(label);
    return (uint16_t)(draw_text(panel_x(), panel_y() + 2) + 1);
}
static void next_icon_line(void) { set_panel_y(panel_y() + icon_word(ICON_CARGO_HEIGHT) + 1); }

static uint16_t colony_record(void) { return data_word(SELECTED_COLONY_RECORD); }
static int16_t colony_goods(uint16_t cargo)
{
    return (int16_t)data_word((uint16_t)(colony_record() + COLONY_GOODS + 2 * cargo));
}

/* A colony the viewer knows of: its picture and name; for the viewer's own (all, cheating) the
 * icons of its 5 most valuable goods (by the nation's selling prices, amounts weighed up to 100;
 * tools and muskets as 1, horses below 150 as nothing), and when debugging the cargo a computer
 * player's colony asks for. */
static void draw_colony(int16_t colony)
{
    CALLF(colony_select, U16(colony));
    uint16_t text_x = (uint16_t)(panel_x() + SETTLEMENT_TEXT_X);
    uint16_t nation = data_byte((uint16_t)(colony_record() + COLONY_NATION));
    AX = U16(colony);
    DX = (uint16_t)(panel_x() + 2);
    BX = U16(panel_y());
    call_far_function_popping(colony_draw, 7, 0, 0, UNIT_SCALE, SURFACE_WORDS(SCREEN_SURFACE));
    CALLF(tiny_text_draw, (uint16_t)(colony_record() + COLONY_NAME), DS, text_x, U16(panel_y() + 10));
    set_panel_y(panel_y() + tiny_font_height() + 0x11);
    if (data_byte((uint16_t)(colony_record() + COLONY_NATION)) != data_byte(VIEWING_NATION) && !data_word(REVEAL_MAP))
        return;
    clear_text();
    append_label(INFO_GOODS);
    int16_t shown = 0;
    for (uint16_t cargo = 0; cargo < CARGO_COUNT; cargo++) {
        WB(SS, (uint16_t)(lea(D_ORDER) + cargo), (uint8_t)cargo);
        uint16_t worth = cargo_worth(nation, cargo);
        if (cargo == MUSKETS)
            worth = 1;
        if (cargo == TOOLS)
            worth = 1;
        if (cargo == HORSES && colony_goods(cargo) < HORSES_KEPT)
            worth = 0;
        int16_t amount = colony_goods(cargo);
        if (amount > GOODS_SHOWN_AT_MOST)
            amount = GOODS_SHOWN_AT_MOST;
        WW(SS, (uint16_t)(lea(D_KEYS) + 2 * cargo), (uint16_t)(amount * worth));
    }
    AX = CARGO_COUNT;
    call_far_function_popping(sort_keys_with_bytes, 4, lea(D_KEYS), SS, lea(D_ORDER), SS);
    for (int16_t i = CARGO_COUNT - 1; i >= 0; i--) {
        uint16_t cargo = RB(SS, (uint16_t)(lea(D_ORDER) + i));
        int16_t amount = colony_goods(cargo);
        if (amount <= 0 || shown >= MOST_GOODS_SHOWN)
            continue;
        if (!shown)
            text_x = (uint16_t)(draw_text(panel_x(), panel_y() + 2) + 1);
        uint16_t sprite = (uint16_t)((amount >= 100 ? CARGO_ICON_FULL : CARGO_ICON_PARTIAL) + cargo);
        draw_icon(sprite, text_x, U16(panel_y()));
        text_x = (uint16_t)(text_x + icon_width(sprite) + 1);
        shown++;
    }
    if (shown)
        next_icon_line();
    if (!data_word(REVEAL_MAP) && (int16_t)data_word(FIXED_VIEWING_NATION) < 0)
        return;
    int16_t wanted = (int8_t)data_byte((uint16_t)(colony_record() + COLONY_AI_WANTED_CARGO));
    if (wanted < 0)
        return;
    text_x = draw_icon_title(LABEL_ASK);
    draw_icon((uint16_t)(wanted + CARGO_ICON_FULL), text_x, U16(panel_y()));
    next_icon_line();
}

/* A village: its picture, its tribe and kind of settlement (a capital as such), its mission (a
 * Jesuit one of the viewer's as an expert's), the nation that alarms it most. */
static void draw_village(int16_t village)
{
    uint16_t text_x = (uint16_t)(panel_x() + SETTLEMENT_TEXT_X);
    uint16_t record = (uint16_t)(VILLAGES + village * VILLAGE_SIZE);
    int16_t tribe = (int16_t)(data_byte((uint16_t)(record + VILLAGE_NATION)) - EUROPEAN_NATION_COUNT);
    AX = U16(village);
    DX = panel_x();
    BX = U16(panel_y());
    call_far_function_popping(village_draw, 5, UNIT_SCALE, SURFACE_WORDS(SCREEN_SURFACE));
    uint16_t level = data_byte((uint16_t)(TRIBES + tribe * TRIBE_SIZE + TRIBE_LEVEL));
    uint16_t mission = data_byte((uint16_t)(record + VILLAGE_MISSION)) & 0x0f;
    if (data_byte((uint16_t)(record + VILLAGE_FLAGS)) & VILLAGE_FLAGS_CAPITAL)
        level = CAPITAL_LEVEL;
    draw_string(data_word((uint16_t)(TRIBE_NAMES + tribe * TRIBE_NAMES_SIZE + TRIBE_NAME_ADJECTIVE)), text_x,
                panel_y() + 4);
    draw_string(data_word((uint16_t)(TRIBE_LEVEL_NAMES + level * TRIBE_LEVEL_NAMES_SIZE + TRIBE_LEVEL_SETTLEMENT)),
                text_x, panel_y() + 10);
    set_panel_y(panel_y() + tiny_font_height() + 0x11);
    if ((int8_t)data_byte((uint16_t)(record + VILLAGE_MISSION)) >= 0) {
        clear_text();
        if (data_word(VIEWING_NATION) == mission &&
            (data_byte((uint16_t)(record + VILLAGE_MISSION)) & VILLAGE_MISSION_JESUIT))
            append_label(LABEL_EXPERT);
        else
            append_string(CALLF(nation_people_name, mission));
        append_space();
        append_label(LABEL_MISSION);
        draw_line();
    }
    int16_t threat = (int16_t)CALLF(village_most_threatening_nation, U16(village), 0);
    if (threat >= 0) {
        clear_text();
        append_label(LABEL_ALARMED_BY);
        append_space();
        append_string(CALLF(nation_people_name, U16(threat)));
        draw_line();
    }
}

/* The units of the viewer's stack (any, cheating) a row each, but the selected unit outside view
 * mode, down to PANEL_LAST_UNIT_Y ("+ More +" there): its picture, then a pioneer's tools (an
 * expert's), its specialty, a treasure's gold, a carrier's cargo or its type; below, where it
 * goes or its orders. */
static void draw_stack(int16_t unit)
{
    uint16_t text_x = panel_x();
    for (; unit >= 0; AX = U16(unit), unit = (int16_t)call_far_function(unit_next_on_tile, 0)) {
        if (data_word(VIEW_MODE) != 1 && unit == (int16_t)data_word(HEADER_UNIT_INDEX))
            continue;
        if (panel_y() >= PANEL_LAST_UNIT_Y) {
            draw_string(data_word(LABEL_MORE_UNITS), panel_x(), panel_y());
            return;
        }
        AX = U16(unit);
        DX = 0;
        BX = text_x;
        call_far_function_popping(unit_draw, 3, UNIT_SCALE, UNIT_WIDTH, U16(panel_y()));
        text_x = (uint16_t)(text_x + UNIT_TEXT_X);
        int detailed = 1;
        if (unit_type_of(unit) == PIONEER) {
            clear_text();
            if (unit_byte(unit, UNIT_SPECIALTY) == HARDY_PIONEER) {
                append_label(LABEL_EXPERT);
                append_space();
            }
            append_number(unit_byte(unit, UNIT_TOOLS));
            append_space();
            append_label(CARGO_NAMES + 2 * TOOLS);
        } else if ((int16_t)CALLF(unit_job, U16(unit)) >= 0) {
            clear_text();
            CALLF(text_append_unit_specialty, text(), U16(unit), 0);
        } else if (unit_type_of(unit) == TREASURE) {
            clear_text();
            append_label(LABEL_TREASURY);
            append_space();
            append_number((uint16_t)(unit_byte(unit, UNIT_SPECIALTY) * 100));
        } else if (carries_cargo(unit)) {
            CALLF(status_panel_draw_cargo, U16(unit), text_x, U16(panel_y()));
            detailed = 0;
        } else {
            clear_text();
            append_string(unit_type_name(unit));
        }
        if (detailed)
            draw_detail(text_x, panel_y() + 4);
        int16_t orders_y = (int16_t)(panel_y() - tiny_font_height() + 0x10);
        clear_text();
        if (data_word(REVEAL_MAP) && numbers_shown()) {
            append_number(U16(unit));
            append_space();
        }
        uint8_t orders = unit_byte(unit, UNIT_ORDERS);
        if (orders == ORDERS_GO_TO || orders == ORDERS_AI_GO_TO || orders == ORDERS_AI_12 || orders == ORDERS_TRADE_ROUTE)
            append_unit_destination(unit);
        else
            append_string(order_name(orders));
        if (unit_byte(unit, UNIT_ORDERS) == ORDERS_TRADE_ROUTE) {
            append_space();
            append_open();
            append_unit_trade_route(unit);
            append_close();
        }
        draw_detail(text_x, orders_y);
        text_x = panel_x();
        set_panel_y(panel_y() + UNIT_ROW_HEIGHT);
    }
}

/* Another nation's stack the viewer sees: its first unit's picture, nation (but a privateer's)
 * and type. */
static void draw_foreign_unit(int16_t unit)
{
    uint16_t text_x = panel_x();
    AX = U16(unit);
    DX = UNIT_DRAW_FOREIGN;
    BX = text_x;
    call_far_function_popping(unit_draw, 3, UNIT_SCALE, UNIT_WIDTH, U16(panel_y()));
    text_x = (uint16_t)(text_x + UNIT_TEXT_X);
    clear_text();
    if (unit_type_of(unit) != PRIVATEER) {
        append_string(CALLF(nation_adjective, U16(unit_nation_of(unit))));
        draw_text(text_x, panel_y() + 4);
    }
    draw_string(unit_type_name(unit), text_x, panel_y() + 10);
    set_panel_y(panel_y() + UNIT_ROW_HEIGHT);
}

/* (int show, int other_nation): the panel for the cursor's tile (with other_nation only the
 * season, and the treasury of the player's nation, else the viewer's); with `show` copied to the
 * display. */
void status_panel_draw_body(void)
{
    frame_enter(0xc0);
    PUSH(DI);
    PUSH(SI);
    uint16_t show = frame_arg(0), other_nation = frame_arg(1);
    call_far_function(status_panel_draw_background, 0);
    AX = cursor_x();
    DX = cursor_y();
    uint16_t stack = call_far_function(unit_stack_at, 0);
    CALLF(unit_stack_sort, stack, 0);
    AX = stack;
    int16_t first = (int16_t)call_far_function(unit_first_on_tile, 0);
    int visible = (int16_t)data_word(VIEWING_NATION) >= EUROPEAN_NATION_COUNT ||
                  ((uint8_t)CALLF(map_visibility, cursor_x(), cursor_y()) & nation_bit(data_byte(VIEWING_NATION))) ||
                  data_word(REVEAL_MAP);
    set_panel_y(PANEL_TEXT_Y);
    slw(D_X, PANEL_TEXT_X);

    /* the season and year, the treasury and the tax rate */
    clear_text();
    append_string(data_word((uint16_t)(SEASON_NAMES + 2 * data_word(SEASON))));
    append_space();
    append_number(data_word(YEAR));
    draw_line();
    clear_text();
    append_label(LABEL_TREASURY);
    uint16_t nation = (uint16_t)(EUROPEAN_NATIONS +
                                 data_word(other_nation ? PLAYER_NATION : VIEWING_NATION) * EUROPEAN_NATION_SIZE);
    CALLF(text_append_gold, text(), SS, data_word((uint16_t)(nation + EUROPEAN_NATION_GOLD)),
          data_word((uint16_t)(nation + EUROPEAN_NATION_GOLD + 2)));
    append_space();
    append_space();
    append_label(LABEL_TITLE_TAX);
    append_space();
    append_number(U16((int8_t)data_byte((uint16_t)(nation + EUROPEAN_NATION_TAX_RATE))));
    CALLF(text_append_percent, text());
    draw_line();

    if (!other_nation) {
        set_panel_y(panel_y() + (line_height() >> 1));
        int unit_shown = data_word(VIEW_MODE) == 0;
        if (unit_nation_of((int16_t)data_word(HEADER_UNIT_INDEX)) != data_byte(VIEWING_NATION) && !data_word(REVEAL_MAP))
            unit_shown = 0;
        if (unit_shown)
            draw_selected_unit();
        else
            draw_cursor_place(visible);
        draw_tile(visible);
        set_panel_y(panel_y() + (line_height() >> 1));
        if (unit_shown && carries_cargo((int16_t)data_word(HEADER_UNIT_INDEX))) {
            uint16_t text_x = draw_icon_title(INFO_CARGO);
            CALLF(status_panel_draw_cargo, data_word(HEADER_UNIT_INDEX), text_x, U16(panel_y()));
            next_icon_line();
        }
        if (visible) {
            int16_t colony = (int16_t)CALLF(colony_at, cursor_x(), cursor_y());
            if (colony >= 0 && CALLF(colony_known_to_nation, U16(colony), data_word(VIEWING_NATION)))
                draw_colony(colony);
            int16_t village = (int16_t)CALLF(village_at, cursor_x(), cursor_y());
            if (village >= 0)
                draw_village(village);
            if (first >= 0) {
                if (unit_nation_of(first) == data_byte(VIEWING_NATION) || data_word(REVEAL_MAP))
                    draw_stack(first);
                else if (unit_byte(first, UNIT_NATION) & nation_bit(data_byte(VIEWING_NATION)))
                    draw_foreign_unit(first);
            }
        }
        next_line();
        /* (debugging) the tribes' alarm at the viewer */
        if (data_byte(DEBUG_FLAGS) & DEBUG_FLAG_TRIBE_ALARM)
            for (int16_t tribe = 0; tribe < TRIBE_COUNT; tribe++) {
                CALLF(tribe_select, U16(tribe));
                if (data_byte((uint16_t)(TRIBES + tribe * TRIBE_SIZE + TRIBE_FLAGS)) & TRIBE_FLAGS_EXTINCT)
                    continue;
                clear_text();
                append_string(CALLF(nation_people_name, data_word(SELECTED_TRIBE_NATION)));
                append_space();
                append_number(CALLF(tribe_alarm, U16(tribe), data_word(VIEWING_NATION)));
                draw_line();
            }
    }

    /* "End of Turn" below the last line, but above the panel's bottom */
    if (data_word(END_OF_TURN)) {
        int16_t y = (int16_t)(PANEL_END_OF_TURN_BOTTOM - tiny_font_height());
        if (y > panel_y())
            y = panel_y();
        set_panel_y(y);
        set_data_word(END_OF_TURN_Y, U16(y));
        CALLF(status_panel_draw_end_of_turn, 0);
    }
    if (show)
        call_far_function(status_panel_show, 0);
    SI = POP();
    DI = POP();
    frame_leave();
    return_nothing();
}
