/* The map view's drawing (overlay 21), over the terrain (terrain.c): the native villages, the
 * colonies and the units on it, the minimap beside it, and putting it all on the screen.
 *
 * The terrain, the villages and the colonies are drawn on the background surface, which is then
 * copied to the screen surface (below the top line, VIEW_SCREEN_TOP), where the units are drawn:
 * a unit moving or blinking redraws only its tile from the background. The minimap is drawn
 * straight on the screen surface, a pixel per tile, to the right of the view. */
#include "game.h"
#include "hd.h"
#include "lift.h"
#include "platform/platform.h"

enum {
    SELECTED_UNIT = HEADER_UNIT_INDEX,  /* word: the unit selected (with orders to give) */
};

/* The minimap: 56 x 39 tiles, a pixel each, from (252, 9) on the screen, in a frame. */
enum {
    MINIMAP_SCREEN_X = 0xfc,
    MINIMAP_SCREEN_Y = 9,
    MINIMAP_WIDTH = 0x38,
    MINIMAP_HEIGHT = 0x27,
    MINIMAP_PANEL_X = 0xf1,         /* the panel behind it (a 79 x 41 area) */
    MINIMAP_PANEL_Y = 8,
    MINIMAP_PANEL_WIDTH = 0x4f,
    MINIMAP_PANEL_HEIGHT = 0x29,
    MINIMAP_FRAME_LEFT = 0xfb,      /* the frame: (251, 8) to (308, 48) */
    MINIMAP_FRAME_TOP = 8,
    MINIMAP_FRAME_RIGHT = 0x134,
    MINIMAP_FRAME_BOTTOM = 0x30,
    MINIMAP_FRAME_COLOR = 6,
    MINIMAP_VIEW_COLOR = 15,        /* the outline of the tiles in view */
    MINIMAP_UNEXPLORED_COLOR = 15,  /* every tile, when drawn hidden */
    MINIMAP_PRIVATEER_COLOR = 8,    /* a lone foreign privateer: its nation unknown */
    /* MINIMAP_COLORS: a colour per terrain type, the hills and mountains (TERRAIN_MOUNTAINS,
     * TERRAIN_HILLS) after the others */
    MINIMAP_COLOR_COUNT = 0x1d,
};

/* In the resizable screen's map mode the minimap stands against the right edge, with the panel. */
#define MINIMAP_SCREEN_X_NOW ((int16_t)(MINIMAP_SCREEN_X + wide_panel_shift()))
#define MINIMAP_PANEL_X_NOW ((int16_t)(MINIMAP_PANEL_X + wide_panel_shift()))
#define MINIMAP_FRAME_LEFT_NOW ((int16_t)(MINIMAP_FRAME_LEFT + wide_panel_shift()))
#define MINIMAP_FRAME_RIGHT_NOW ((int16_t)(MINIMAP_FRAME_RIGHT + wide_panel_shift()))

/* Sprites whose centre gives a terrain's colour on the minimap. */
enum {
    SPRITE_MOUNTAINS_ALONE = 0x21,  /* PHYS0.SS (terrain.c's SPRITE_MOUNTAINS, no neighbours) */
    SPRITE_HILLS_ALONE = 0x31,
    SAMPLE_SIZE = 16,               /* the sprite is drawn on a 16 x 16 surface on the stack */
    SAMPLE_CENTRE = 8 * 16 + 8,     /* its pixel (8, 8) */
};

/* unit_draw's flags (DX). */
enum {
    UNIT_DRAW_ON_MAP = 0x80,
    UNIT_DRAW_NOT_SELECTED = 0x40,  /* any unit but the selected one blinking */
    UNIT_DRAW_FOREIGN = 0x20,       /* another nation's than the viewing nation's */
};

static int16_t word_at(uint16_t offset) { return (int16_t)data_word(offset); }
static void set_word(uint16_t offset, int16_t value) { set_data_word(offset, (uint16_t)value); }

/* The functions called may have set these: a function without a result. */
static void finish_void(void)
{
    lift_result_byte = 0;
    lift_result_long = 0;
    return_nothing();
}

/* A surface record (4 words: passed by value). */
static uint16_t surface_word(uint16_t surface, int i) { return data_word((uint16_t)(surface + 2 * i)); }

/* The nation the map is drawn for: the viewing nation, or -1 (all seen) in REVEAL_MAP. */
static int16_t nation_drawn_for(void) { return word_at(REVEAL_MAP) ? -1 : word_at(VIEWING_NATION); }

/* The visibility layer's bit for the viewing nation (map_visibility), a byte. */
static uint8_t viewing_nation_visibility_bit(void)
{
    return (uint8_t)(1u << ((uint8_t)(data_byte(VIEWING_NATION) + 4) & 31));
}

/* The nation's visibility bit as a word (0 beyond the 4 European nations' bits, as for -1). */
static uint16_t nation_visibility_bit(int16_t nation) { return (uint16_t)(0x10u << ((uint8_t)nation & 31)); }

static uint8_t visibility_at(int16_t x, int16_t y)
{
    return (uint8_t)call_far_function(map_visibility, 2, (uint16_t)x, (uint16_t)y);
}

/* The pixel of a tile's left (x) or top (y) on the background surface (on the screen surface, 8
 * pixels lower). */
static int16_t tile_pixel_x(int16_t x)
{
    return (int16_t)((x - word_at(VIEW_LEFT) + word_at(VIEW_MARGIN_X)) * word_at(VIEW_TILE_PIXELS_COPY));
}
static int16_t tile_pixel_y(int16_t y)
{
    return (int16_t)((y - word_at(VIEW_TOP) + word_at(VIEW_MARGIN_Y)) * word_at(VIEW_TILE_PIXELS));
}

/* Tiles: the edges (inclusive) of a rectangle, or its position and size. */
typedef struct {
    int16_t left, top, right, bottom;
} TileRect;
typedef struct {
    int16_t x, y, width, height;
} TileArea;

static TileRect tile_rect(int16_t x, int16_t y, int16_t width, int16_t height)
{
    TileRect rect = {x, y, (int16_t)(x + width - 1), (int16_t)(y + height - 1)};
    return rect;
}

/* map_view_clip: to the tiles in view. */
static void clip_rect(TileRect *rect)
{
    if (rect->left < word_at(VIEW_LEFT))
        rect->left = word_at(VIEW_LEFT);
    if (rect->top < word_at(VIEW_TOP))
        rect->top = word_at(VIEW_TOP);
    if (rect->right > word_at(VIEW_RIGHT))
        rect->right = word_at(VIEW_RIGHT);
    if (rect->bottom > word_at(VIEW_BOTTOM))
        rect->bottom = word_at(VIEW_BOTTOM);
}

/* map_view_clip_area: to the tiles in view, the size 0 or more. */
static void clip_area(TileArea *area)
{
    int16_t right = (int16_t)(area->x + area->width - 1), bottom = (int16_t)(area->y + area->height - 1);
    if (right > word_at(VIEW_RIGHT))
        right = word_at(VIEW_RIGHT);
    if (area->x < word_at(VIEW_LEFT))
        area->x = word_at(VIEW_LEFT);
    int16_t width = (int16_t)(right - area->x + 1);
    if (bottom > word_at(VIEW_BOTTOM))
        bottom = word_at(VIEW_BOTTOM);
    if (area->y < word_at(VIEW_TOP))
        area->y = word_at(VIEW_TOP);
    int16_t height = (int16_t)(bottom - area->y + 1);
    area->width = width < 0 ? 0 : width;
    area->height = height < 0 ? 0 : height;
}

static int contains(const TileRect *rect, int16_t x, int16_t y)
{
    return x >= rect->left && x <= rect->right && y >= rect->top && y <= rect->bottom;
}

static TileArea whole_view(void)
{
    TileArea view = {word_at(VIEW_LEFT), word_at(VIEW_TOP), word_at(VIEW_WIDTH), word_at(VIEW_HEIGHT)};
    return view;
}

/* ---- the villages, colonies and units ---- */

/* The native villages in a rectangle of the view (clipped) that the viewing nation has seen,
 * on the background surface. */
static void draw_villages(TileRect *rect)
{
    uint8_t seen = viewing_nation_visibility_bit();
    clip_rect(rect);
    int16_t count = word_at(VILLAGE_COUNT);
    for (int16_t i = 0; i < count; i++) {
        uint16_t village = (uint16_t)(VILLAGES + i * VILLAGE_SIZE);
        int16_t x = data_byte((uint16_t)(village + VILLAGE_X)), y = data_byte((uint16_t)(village + VILLAGE_Y));
        if (!contains(rect, x, y))
            continue;
        if (!(visibility_at(x, y) & seen) && !word_at(REVEAL_MAP))
            continue;
        AX = (uint16_t)i;
        DX = (uint16_t)tile_pixel_x(x);
        BX = (uint16_t)tile_pixel_y(y);
        call_far_function_popping(village_draw, 5, data_word(VIEW_SPRITE_SCALE), surface_word(BACKGROUND_SURFACE, 0),
                                  surface_word(BACKGROUND_SURFACE, 1), surface_word(BACKGROUND_SURFACE, 2),
                                  surface_word(BACKGROUND_SURFACE, 3));
    }
}

/* The colonies in a rectangle of the view (clipped) known to the viewing nation, on the
 * background surface; labelled at zoom 0 outside the colony screen. */
static void draw_colonies(TileRect *rect)
{
    uint8_t seen = viewing_nation_visibility_bit();
    clip_rect(rect);
    int16_t count = word_at(COLONY_COUNT);
    for (int16_t i = 0; i < count; i++) {
        uint16_t colony = (uint16_t)(COLONIES + i * COLONY_SIZE);
        int16_t x = data_byte((uint16_t)(colony + COLONY_X)), y = data_byte((uint16_t)(colony + COLONY_Y));
        if (!contains(rect, x, y))
            continue;
        if (!call_far_function(colony_known_to_nation, 2, (uint16_t)i, data_word(VIEWING_NATION)))
            continue;
        if (!(visibility_at(x, y) & seen) && !word_at(REVEAL_MAP))
            continue;
        /* (the resizable screen's finer zoom: from 10-pixel tiles, zoom.c) */
        uint16_t labelled = (zoom_is_fine() ? zoom_colonies_named() : word_at(VIEW_ZOOM) == 0) &&
                            !word_at(COLONY_SCREEN_OPEN);
        AX = (uint16_t)i;
        DX = (uint16_t)tile_pixel_x(x);
        BX = (uint16_t)tile_pixel_y(y);
        call_far_function_popping(colony_draw, 7, labelled, labelled, data_word(VIEW_SPRITE_SCALE),
                                  surface_word(BACKGROUND_SURFACE, 0), surface_word(BACKGROUND_SURFACE, 1),
                                  surface_word(BACKGROUND_SURFACE, 2), surface_word(BACKGROUND_SURFACE, 3));
    }
}

static uint16_t unit_record(int16_t unit) { return (uint16_t)(UNITS + unit * UNIT_SIZE); }
static uint8_t unit_byte(int16_t unit, uint16_t field) { return data_byte((uint16_t)(unit_record(unit) + field)); }

/* map_view_draw_unit: a unit on the screen surface; as the selected unit (`selected`) only with
 * `shown` (it blinks), otherwise not in a colony (the colony is drawn instead). */
static void draw_unit(int16_t unit, int selected, int shown)
{
    if (selected && !shown)
        return;
    int16_t x = unit_byte(unit, UNIT_X), y = unit_byte(unit, UNIT_Y);
    if (!selected && (int16_t)call_far_function(colony_at, 2, (uint16_t)x, (uint16_t)y) >= 0)
        return;
    uint16_t flags = selected ? UNIT_DRAW_ON_MAP : UNIT_DRAW_ON_MAP | UNIT_DRAW_NOT_SELECTED;
    if ((unit_byte(unit, UNIT_NATION) & 0xf) != data_byte(VIEWING_NATION))
        flags |= UNIT_DRAW_FOREIGN;
    AX = (uint16_t)unit;
    DX = flags;
    BX = (uint16_t)tile_pixel_x(x);
    call_far_function_popping(unit_draw, 3, data_word(VIEW_SPRITE_SCALE), data_word(VIEW_TILE_PIXELS_COPY),
                              (uint16_t)(tile_pixel_y(y) + VIEW_SCREEN_TOP));
}

/* map_view_draw_selected_unit: as it blinks (shown or not), or (while SELECTED_UNIT_BLINKS is
 * off) as any unit. */
static void draw_selected_unit(int shown)
{
    int16_t unit = word_at(SELECTED_UNIT);
    if (word_at(SELECTED_UNIT_BLINKS)) {
        draw_unit(unit, 1, 0);
        if (shown)
            draw_unit(unit, 1, 1);
    } else {
        draw_unit(unit, 0, 0);
    }
}

/* Whether the selected unit is a human player's, waiting for orders (not in view mode, nothing
 * else going on): it blinks. */
static int selected_unit_waits_for_orders(void)
{
    if (word_at(VIEW_MODE) || word_at(WAIT_TIMES_OUT) || data_byte(QUIT_REQUESTED))
        return 0;
    int16_t selected = word_at(SELECTED_UNIT);
    uint8_t nation = unit_byte(selected, UNIT_NATION) & 0xf;
    if (nation >= EUROPEAN_NATION_COUNT)
        return 0;
    if (data_byte((uint16_t)(PLAYERS + nation * PLAYER_SIZE + PLAYER_CONTROL)) != 0)
        return 0;
    AX = (uint16_t)selected;
    return call_far_function(unit_can_move, 0) != 0;
}

/* map_view_draw_unit_or_selected: the unit at the top of a tile's stack; on the selected unit's
 * tile, while it waits for orders, the selected unit instead (shown). */
static void draw_unit_or_selected(int16_t unit)
{
    if (selected_unit_waits_for_orders()) {
        int16_t selected = word_at(SELECTED_UNIT);
        if (unit_byte(selected, UNIT_X) == unit_byte(unit, UNIT_X) &&
            unit_byte(selected, UNIT_Y) == unit_byte(unit, UNIT_Y)) {
            draw_selected_unit(1);
            return;
        }
    }
    draw_unit(unit, 0, 0);
}

/* The units in a rectangle of the view (clipped) that the viewing nation sees, on the screen
 * surface: on each tile the first of its stack. Its own units where it sees the tile (now), the
 * others it has seen. */
static void draw_units(TileRect rect)
{
    clip_rect(&rect);
    uint8_t seen = viewing_nation_visibility_bit();
    int16_t count = word_at(UNIT_COUNT);
    for (int16_t i = 0; i < count; i++) {
        uint16_t record = unit_record(i);
        if ((int16_t)data_word((uint16_t)(record + UNIT_PREVIOUS_ON_TILE)) >= 0)
            continue;
        int16_t x = unit_byte(i, UNIT_X), y = unit_byte(i, UNIT_Y);
        if (!contains(&rect, x, y))
            continue;
        uint8_t visible;
        if ((unit_byte(i, UNIT_NATION) & 0xf) == data_byte(VIEWING_NATION))
            visible = visibility_at(x, y) & seen;
        else
            visible = unit_byte(i, UNIT_NATION) & (uint8_t)nation_visibility_bit(data_byte(VIEWING_NATION));
        if (visible || word_at(REVEAL_MAP))
            draw_unit_or_selected(i);
    }
}

/* ---- copying the view to the screen surface ---- */

/* map_view_copy_background_area: a rectangle of tiles from the background surface to the
 * screen surface. */
static void copy_background_area(TileArea area)
{
    int16_t y = tile_pixel_y(area.y), x = tile_pixel_x(area.x);
    int16_t width = (int16_t)(area.width * word_at(VIEW_TILE_PIXELS_COPY));
    /* (the resizable screen: the view's last column of tiles may be partly shown, the panel
     * beyond it) */
    if (wide_map_mode() && x + width > word_at(VIEW_PIXEL_WIDTH))
        width = (int16_t)(word_at(VIEW_PIXEL_WIDTH) - x);
    AX = BX = (uint16_t)x;
    DX = (uint16_t)y;
    call_far_function_popping(surface_blit, 11, (uint16_t)(area.height * word_at(VIEW_TILE_PIXELS)),
                              (uint16_t)width, (uint16_t)(y + VIEW_SCREEN_TOP),
                              surface_word(SCREEN_SURFACE, 0), surface_word(SCREEN_SURFACE, 1),
                              surface_word(SCREEN_SURFACE, 2), surface_word(SCREEN_SURFACE, 3),
                              surface_word(BACKGROUND_SURFACE, 0), surface_word(BACKGROUND_SURFACE, 1),
                              surface_word(BACKGROUND_SURFACE, 2), surface_word(BACKGROUND_SURFACE, 3));
}

static void copy_background(void)
{
    AX = DX = BX = 0;
    call_far_function_popping(surface_blit, 11, data_word(VIEW_PIXEL_HEIGHT), data_word(VIEW_PIXEL_WIDTH),
                              VIEW_SCREEN_TOP, surface_word(SCREEN_SURFACE, 0), surface_word(SCREEN_SURFACE, 1),
                              surface_word(SCREEN_SURFACE, 2), surface_word(SCREEN_SURFACE, 3),
                              surface_word(BACKGROUND_SURFACE, 0), surface_word(BACKGROUND_SURFACE, 1),
                              surface_word(BACKGROUND_SURFACE, 2), surface_word(BACKGROUND_SURFACE, 3));
}

static void show_area(TileArea area)
{
    call_far_function(map_view_show_area, 4, (uint16_t)area.x, (uint16_t)area.y, (uint16_t)area.width,
                      (uint16_t)area.height);
}

/* ---- the minimap ---- */

/* The colour at the centre of a sprite drawn on a 16 x 16 surface (with the stack's bytes under
 * it where it has none), at the place on the stack the original had it. */
static uint8_t sample_center(int terrain, uint16_t index)
{
    uint16_t saved_sp = SP;
    uint16_t frame = (uint16_t)(SP - 2);
    uint16_t record = (uint16_t)(frame - 8), pixels = (uint16_t)(frame - 0x108);
    WW(SS, record, SAMPLE_SIZE);
    WW(SS, (uint16_t)(record + 2), SAMPLE_SIZE);
    WW(SS, (uint16_t)(record + 4), pixels);
    WW(SS, (uint16_t)(record + 6), SS);
    SP = pixels;
    if (terrain) {
        FarPointer sheet = data_far_pointer(TERRAIN_SPRITES);
        call_far_function(terrain_tile_draw, 6, sheet.offset, sheet.segment, index, record, 0, 0);
    } else {
        FarPointer sheet = data_far_pointer(PHYS0_SPRITES);
        AX = index;
        BX = record;
        DX = 0;
        call_far_function_popping(sprite_draw, 3, 0, sheet.offset, sheet.segment);
    }
    SP = saved_sp;
    return RB(SS, (uint16_t)(pixels + SAMPLE_CENTRE));
}

static void minimap_centre(void)
{
    int16_t left = (int16_t)(word_at(VIEW_CENTRE_X) - MINIMAP_WIDTH / 2);
    set_word(MINIMAP_TOP, (int16_t)(word_at(VIEW_CENTRE_Y) - MINIMAP_HEIGHT / 2));
    set_word(MINIMAP_LEFT, left);
    set_word(MINIMAP_LEFT, (int16_t)call_far_function(clamp, 3, (uint16_t)left, 1,
                                                      (uint16_t)(word_at(MAP_WIDTH) - MINIMAP_WIDTH - 1)));
    set_word(MINIMAP_TOP, (int16_t)call_far_function(clamp, 3, data_word(MINIMAP_TOP), 1,
                                                     (uint16_t)(word_at(MAP_HEIGHT) - MINIMAP_HEIGHT - 1)));
}

static FarPointer layer_pointer(RecompFn function, int16_t x, int16_t y)
{
    uint16_t offset = call_far_function(function, 2, (uint16_t)x, (uint16_t)y);
    return far_pointer(DX, offset);
}

/* A tile's colour on the minimap: a settlement's or a unit's nation, otherwise its terrain. */
static uint8_t minimap_tile_color(int16_t x, int16_t y, uint8_t terrain, uint8_t occupation, uint8_t flags,
                                  int16_t nation)
{
    uint8_t color = 0;
    if (flags & TILE_HAS_SETTLEMENT) {
        color = data_byte((uint16_t)(NATION_COLORS + (occupation >> 4)));
    } else if (flags & TILE_HAS_UNITS) {
        AX = (uint16_t)x;
        DX = (uint16_t)y;
        int16_t unit = (int16_t)call_far_function(unit_stack_at, 0);
        if (unit >= 0 && ((unit_byte(unit, UNIT_NATION) & nation_visibility_bit(nation)) || word_at(REVEAL_MAP))) {
            color = data_byte((uint16_t)(NATION_COLORS + (occupation >> 4)));
            /* a privateer alone on its tile does not show its flag */
            if (unit_byte(unit, UNIT_TYPE) == PRIVATEER && (unit_byte(unit, UNIT_NATION) & 0xf) != (uint8_t)nation &&
                !word_at(REVEAL_MAP) && (int16_t)data_word((uint16_t)(unit_record(unit) + UNIT_NEXT_ON_TILE)) < 0)
                color = MINIMAP_PRIVATEER_COLOR;
        }
    }
    if (color)
        return color;
    uint8_t type;
    if (terrain & TERRAIN_RAISED)
        type = (terrain & TERRAIN_HIGH) ? TERRAIN_MOUNTAINS : TERRAIN_HILLS;
    else
        type = terrain & TERRAIN_TYPE_MASK;
    return data_byte((uint16_t)(MINIMAP_COLORS + type));
}

/* minimap_draw_area: the tiles x, y, width x height on the minimap, as the nation sees them (-1:
 * all of them), or all unexplored (`hidden`). */
static void minimap_draw_tiles(int16_t x, int16_t y, int16_t width, int16_t height, int16_t nation, int hidden)
{
    uint16_t seen = nation < 0 ? 0 : nation_visibility_bit(nation);
    FarPointer terrain = layer_pointer(map_terrain_pointer, x, y);
    FarPointer flags = layer_pointer(map_flags_pointer, x, y);
    FarPointer visibility = layer_pointer(map_visibility_pointer, x, y);
    FarPointer occupation = layer_pointer(map_occupation_pointer, x, y);
    Surface screen = surface_record(DS, SCREEN_SURFACE);
    int16_t screen_x = (int16_t)(x - word_at(MINIMAP_LEFT) + MINIMAP_SCREEN_X_NOW);
    int16_t screen_y = (int16_t)(y - word_at(MINIMAP_TOP) + MINIMAP_SCREEN_Y);
    AX = (uint16_t)(x - word_at(MINIMAP_LEFT) + MINIMAP_SCREEN_X_NOW);
    DX = (uint16_t)(y - word_at(MINIMAP_TOP) + MINIMAP_SCREEN_Y);
    BX = SCREEN_SURFACE;
    uint16_t pixel_offset = call_far_function(surface_pixel_address, 0);
    FarPointer pixel = far_pointer(DX, pixel_offset);
    uint16_t map_stride = (uint16_t)(word_at(MAP_WIDTH) - width);
    uint16_t screen_stride = (uint16_t)(data_word((uint16_t)(SCREEN_SURFACE + 2)) - width);
    for (int16_t row = 0; row < height; row++) {
        for (int16_t column = 0; column < width; column++) {
            uint8_t terrain_bits = far_byte(terrain, 0), occupation_bits = far_byte(occupation, 0);
            uint8_t flag_bits = far_byte(flags, 0), visibility_bits = far_byte(visibility, 0);
            terrain.offset++, occupation.offset++, flags.offset++, visibility.offset++;
            uint8_t color;
            if (hidden)
                color = MINIMAP_UNEXPLORED_COLOR;
            else if (seen && !(seen & visibility_bits))
                color = 0;
            else
                color = minimap_tile_color((int16_t)(x + column), (int16_t)(row + y), terrain_bits, occupation_bits,
                                           flag_bits, nation);
            if (screen.host)    /* (a host surface: in C) */
                surface_put_pixel(&screen, (int16_t)(screen_x + column), (int16_t)(screen_y + row), color);
            else {
                set_far_byte(pixel, 0, color);
                hd_plain(&mem[LIN(pixel.segment, pixel.offset)], 1);
            }
            pixel.offset++;
        }
        terrain.offset = (uint16_t)(terrain.offset + map_stride);
        flags.offset = (uint16_t)(flags.offset + map_stride);
        occupation.offset = (uint16_t)(occupation.offset + map_stride);
        visibility.offset = (uint16_t)(visibility.offset + map_stride);
        pixel.offset = (uint16_t)(pixel.offset + screen_stride);
    }
}

/* The outline of the tiles in view on the minimap. */
static void minimap_draw_view_outline(void)
{
    int16_t left = word_at(MINIMAP_LEFT), top = word_at(MINIMAP_TOP);
    int16_t bottom = (int16_t)(top + MINIMAP_HEIGHT - 1);
    if (bottom > word_at(VIEW_BOTTOM))
        bottom = word_at(VIEW_BOTTOM);
    int16_t right = (int16_t)(left + MINIMAP_WIDTH - 1);
    if (right > word_at(VIEW_RIGHT))
        right = word_at(VIEW_RIGHT);
    int16_t view_left = left < word_at(VIEW_LEFT) ? word_at(VIEW_LEFT) : left;
    int16_t view_top = top < word_at(VIEW_TOP) ? word_at(VIEW_TOP) : top;
    AX = (uint16_t)(view_left - left + MINIMAP_SCREEN_X_NOW);
    DX = (uint16_t)(view_top - top + MINIMAP_SCREEN_Y);
    BX = (uint16_t)(right - left + MINIMAP_SCREEN_X_NOW);
    call_far_function_popping(draw_rectangle_outline, 6, MINIMAP_VIEW_COLOR, (uint16_t)(bottom - top + MINIMAP_SCREEN_Y),
                              surface_word(SCREEN_SURFACE, 0), surface_word(SCREEN_SURFACE, 1),
                              surface_word(SCREEN_SURFACE, 2), surface_word(SCREEN_SURFACE, 3));
}

/* minimap_redraw_area: the tiles x, y, width x height on the minimap (clipped to it: the size is
 * left clipped), its view outline, and if `show` on the display. */
static void minimap_redraw_tiles(TileArea *area, int show, int16_t nation, int hidden)
{
    minimap_centre();
    int16_t minimap_left = word_at(MINIMAP_LEFT), minimap_top = word_at(MINIMAP_TOP);
    int16_t top = area->y < minimap_top ? minimap_top : area->y;
    int16_t bottom = (int16_t)(area->y + area->height - 1);
    if (bottom > minimap_top + MINIMAP_HEIGHT - 1)
        bottom = (int16_t)(minimap_top + MINIMAP_HEIGHT - 1);
    int16_t height = (int16_t)(bottom - top + 1);
    area->height = height < 0 ? 0 : height;
    int16_t left = area->x < minimap_left ? minimap_left : area->x;
    int16_t right = (int16_t)(area->x + area->width - 1);
    if (right > minimap_left + MINIMAP_WIDTH - 1)
        right = (int16_t)(minimap_left + MINIMAP_WIDTH - 1);
    int16_t width = (int16_t)(right - left + 1);
    area->width = width < 0 ? 0 : width;
    if (!area->width || !area->height)
        return;
    minimap_draw_tiles(left, top, area->width, area->height, nation, hidden);
    minimap_draw_view_outline();
    if (show) {
        int16_t y = (int16_t)(top - word_at(MINIMAP_TOP) + MINIMAP_SCREEN_Y);
        AX = BX = (uint16_t)(left - word_at(MINIMAP_LEFT) + MINIMAP_SCREEN_X_NOW);
        DX = (uint16_t)y;
        call_far_function_popping(screen_show_rectangle, 3, (uint16_t)area->height, (uint16_t)area->width,
                                  (uint16_t)y);
    }
}

static void minimap_draw_all(int16_t nation)
{
    minimap_draw_tiles(word_at(MINIMAP_LEFT), word_at(MINIMAP_TOP), MINIMAP_WIDTH, MINIMAP_HEIGHT, nation, 0);
}

/* minimap_redraw: the panel, the frame, the tiles and the view outline; if `show` on the
 * display. */
static void minimap_redraw_all(int show, int16_t nation)
{
    minimap_centre();
    uint16_t pattern = data_word(BACKGROUND_PATTERN);
    if (!pattern) {
        AX = MINIMAP_PANEL_X_NOW;
        DX = MINIMAP_PANEL_Y;
        BX = MINIMAP_PANEL_WIDTH;
        call_far_function_popping(fill_rectangle, 6, 0, MINIMAP_PANEL_HEIGHT, surface_word(SCREEN_SURFACE, 0),
                                  surface_word(SCREEN_SURFACE, 1), surface_word(SCREEN_SURFACE, 2),
                                  surface_word(SCREEN_SURFACE, 3));
    } else {
        call_far_function(surface_blit_tiled, 14, surface_word(SCREEN_SURFACE, 0), surface_word(SCREEN_SURFACE, 1),
                          surface_word(SCREEN_SURFACE, 2), surface_word(SCREEN_SURFACE, 3), surface_word(pattern, 0),
                          surface_word(pattern, 1), surface_word(pattern, 2), surface_word(pattern, 3),
                          MINIMAP_PANEL_X_NOW, MINIMAP_PANEL_Y, MINIMAP_PANEL_WIDTH, MINIMAP_PANEL_HEIGHT, (uint16_t)wide_panel_shift(), 0);
    }
    AX = MINIMAP_FRAME_LEFT_NOW;
    DX = MINIMAP_FRAME_TOP;
    BX = MINIMAP_FRAME_RIGHT_NOW;
    call_far_function_popping(draw_rectangle_outline, 6, MINIMAP_FRAME_COLOR, MINIMAP_FRAME_BOTTOM,
                              surface_word(SCREEN_SURFACE, 0), surface_word(SCREEN_SURFACE, 1),
                              surface_word(SCREEN_SURFACE, 2), surface_word(SCREEN_SURFACE, 3));
    minimap_draw_all(nation);
    minimap_draw_view_outline();
    if (show) {
        AX = BX = MINIMAP_PANEL_X_NOW;
        DX = MINIMAP_PANEL_Y;
        call_far_function_popping(screen_show_rectangle, 3, MINIMAP_PANEL_HEIGHT, MINIMAP_PANEL_WIDTH,
                                  MINIMAP_PANEL_Y);
    }
}

/* ---- the whole view ---- */

/* map_view_draw: works out the view, then draws its terrain as the nation sees it (-1: all of
 * it) on the background surface, the margins (a map smaller than the view) filled. */
static void draw_view(int16_t nation)
{
    call_far_function(map_view_layout, 0);
    /* (in the resizable screen's map mode the margins show the sea beyond the map's edges,
     * terrain.c) */
    if ((word_at(VIEW_MARGIN_X) || word_at(VIEW_MARGIN_Y)) && !terrain_beyond_map_shown()) {
        uint16_t pattern = data_word(BACKGROUND_PATTERN);
        if (pattern) {
            call_far_function(surface_blit_tiled, 14, surface_word(BACKGROUND_SURFACE, 0),
                              surface_word(BACKGROUND_SURFACE, 1), surface_word(BACKGROUND_SURFACE, 2),
                              surface_word(BACKGROUND_SURFACE, 3), surface_word(pattern, 0), surface_word(pattern, 1),
                              surface_word(pattern, 2), surface_word(pattern, 3), 0, 0,
                              surface_word(BACKGROUND_SURFACE, 1), surface_word(BACKGROUND_SURFACE, 0), 0,
                              (uint16_t)-VIEW_SCREEN_TOP);
        } else {
            AX = 0;
            call_far_function_popping(surface_fill, 4, surface_word(BACKGROUND_SURFACE, 0),
                                      surface_word(BACKGROUND_SURFACE, 1), surface_word(BACKGROUND_SURFACE, 2),
                                      surface_word(BACKGROUND_SURFACE, 3));
        }
    }
    AX = data_word(VIEW_LEFT);
    DX = data_word(VIEW_TOP);
    BX = data_word(VIEW_WIDTH);
    call_far_function_popping(map_view_draw_terrain, 2, (uint16_t)nation, data_word(VIEW_HEIGHT));
}

/* map_view_draw_area: redraws a rectangle of tiles (clipped to the view: left clipped in the
 * arguments) and its minimap tiles, and if `show` puts them on the display. */
static void draw_area(TileArea *area, int show)
{
    clip_area(area);
    AX = (uint16_t)area->x;
    DX = (uint16_t)area->y;
    BX = (uint16_t)area->width;
    call_far_function_popping(map_view_draw_terrain, 2, (uint16_t)nation_drawn_for(), (uint16_t)area->height);
    TileRect view = tile_rect(word_at(VIEW_LEFT), word_at(VIEW_TOP), word_at(VIEW_WIDTH), word_at(VIEW_HEIGHT));
    draw_villages(&view);
    view = tile_rect(word_at(VIEW_LEFT), word_at(VIEW_TOP), word_at(VIEW_WIDTH), word_at(VIEW_HEIGHT));
    draw_colonies(&view);
    copy_background_area(*area);
    draw_units(tile_rect(area->x, area->y, area->width, area->height));
    TileArea minimap = *area;
    minimap_redraw_tiles(&minimap, show, nation_drawn_for(), 0);
    if (show)
        show_area(*area);
}

/* map_view_redraw: the whole view (its frame, the terrain, villages, colonies and units; at
 * the widest zoom the viewing nation's country name over it) and the minimap; if `show` on the
 * display. */
static void redraw(int show)
{
    AX = 0xffff;
    DX = VIEW_SCREEN_TOP - 1;
    BX = data_word(VIEW_PIXEL_WIDTH);
    call_far_function_popping(draw_rectangle_outline, 6, 0, (uint16_t)(data_word(VIEW_PIXEL_HEIGHT) + VIEW_SCREEN_TOP),
                              surface_word(SCREEN_SURFACE, 0), surface_word(SCREEN_SURFACE, 1),
                              surface_word(SCREEN_SURFACE, 2), surface_word(SCREEN_SURFACE, 3));
    draw_view(nation_drawn_for());
    TileArea view = whole_view();
    TileRect rect = tile_rect(view.x, view.y, view.width, view.height);
    draw_villages(&rect);
    rect = tile_rect(view.x, view.y, view.width, view.height);
    draw_colonies(&rect);
    copy_background();
    view = whole_view();
    draw_units(tile_rect(view.x, view.y, view.width, view.height));
    if (word_at(VIEW_ZOOM) == 3) {
        /* the name in a buffer on the stack, where the original had it */
        uint16_t saved_sp = SP;
        uint16_t name = (uint16_t)(SP - 2 - 0x50);
        SP = name;
        far_string_copy(far_pointer(SS, name),
                        data_pointer((uint16_t)(PLAYERS + word_at(VIEWING_NATION) * PLAYER_SIZE + PLAYER_COUNTRY_NAME)));
        int16_t font_height = far_byte(data_far_pointer(TINY_FONT), 0);
        int16_t y = (int16_t)(((int16_t)(word_at(VIEW_MARGIN_Y) * word_at(VIEW_TILE_PIXELS)) + font_height) >> 1);
        call_far_function(tiny_text_draw_centered, 6, name, SS, 0, data_word(VIEW_PIXEL_WIDTH),
                          (uint16_t)(y + VIEW_SCREEN_TOP), 15);
        SP = saved_sp;
    }
    minimap_redraw_all(show, nation_drawn_for());
    if (show)
        call_far_function(map_view_show, 0);
}

/* ---- the entries ---- */

LIFTED_FAR(map_view_draw_villages) /* void (int left, int top, int width, int height): left, top clipped */
{
    TileRect rect = tile_rect((int16_t)arg_far(0), (int16_t)arg_far(1), (int16_t)arg_far(2), (int16_t)arg_far(3));
    draw_villages(&rect);
    set_arg_far(0, (uint16_t)rect.left);
    set_arg_far(1, (uint16_t)rect.top);
    finish_void();
}

LIFTED_FAR(map_view_draw_all_villages) /* void (void) */
{
    TileArea view = whole_view();
    TileRect rect = tile_rect(view.x, view.y, view.width, view.height);
    draw_villages(&rect);
    finish_void();
}

LIFTED_FAR(map_view_draw_colonies) /* void (int left, int top, int width, int height): left, top clipped */
{
    TileRect rect = tile_rect((int16_t)arg_far(0), (int16_t)arg_far(1), (int16_t)arg_far(2), (int16_t)arg_far(3));
    draw_colonies(&rect);
    set_arg_far(0, (uint16_t)rect.left);
    set_arg_far(1, (uint16_t)rect.top);
    finish_void();
}

LIFTED_FAR(map_view_draw_all_colonies) /* void (void) */
{
    TileArea view = whole_view();
    TileRect rect = tile_rect(view.x, view.y, view.width, view.height);
    draw_colonies(&rect);
    finish_void();
}

LIFTED_FAR(map_view_draw_unit) /* void (int unit, int selected, int shown) */
{
    draw_unit((int16_t)arg_far(0), arg_far(1) != 0, arg_far(2) != 0);
    finish_void();
}

LIFTED_FAR(map_view_draw_selected_unit) /* void (int shown) */
{
    draw_selected_unit(arg_far(0) != 0);
    finish_void();
}

LIFTED_FAR(map_view_draw_unit_or_selected) /* void (int unit) */
{
    draw_unit_or_selected((int16_t)arg_far(0));
    finish_void();
}

LIFTED_FAR(map_view_draw_units) /* void (int left, int top, int width, int height) */
{
    draw_units(tile_rect((int16_t)arg_far(0), (int16_t)arg_far(1), (int16_t)arg_far(2), (int16_t)arg_far(3)));
    finish_void();
}

LIFTED_FAR(map_view_draw_all_units) /* void (void) */
{
    TileArea view = whole_view();
    draw_units(tile_rect(view.x, view.y, view.width, view.height));
    finish_void();
}

LIFTED_FAR(map_view_copy_background_area) /* void (int x, int y, int width, int height) */
{
    TileArea area = {(int16_t)arg_far(0), (int16_t)arg_far(1), (int16_t)arg_far(2), (int16_t)arg_far(3)};
    copy_background_area(area);
    finish_void();
}

LIFTED_FAR(map_view_copy_background) /* void (void) */
{
    copy_background();
    finish_void();
}

LIFTED_FAR(map_view_draw) /* void (int nation in AX) */
{
    draw_view((int16_t)AX);
    finish_void();
}

/* The 5 x 5 view around VIEW_CENTRE_X/Y (the tiles within the radius only), as when founding a
 * colony. */
LIFTED_FAR(map_view_draw_small) /* void (int nation in AX, int radius in DX) */
{
    set_data_word(VIEW_SMALL, DX);
    draw_view((int16_t)AX);
    set_data_word(VIEW_SMALL, 0);
    finish_void();
}

LIFTED_FAR(map_view_draw_area) /* void (int x, int y, int width, int height, int show): clipped */
{
    TileArea area = {(int16_t)arg_far(0), (int16_t)arg_far(1), (int16_t)arg_far(2), (int16_t)arg_far(3)};
    uint64_t profile = plat_profile_start();
    draw_area(&area, arg_far(4) != 0);
    plat_profile_stop("map_view_draw_area", profile);
    set_arg_far(0, (uint16_t)area.x);
    set_arg_far(1, (uint16_t)area.y);
    set_arg_far(2, (uint16_t)area.width);
    set_arg_far(3, (uint16_t)area.height);
    finish_void();
}

LIFTED_FAR(map_view_redraw) /* void (int show) */
{
    uint64_t profile = plat_profile_start();
    int whole = wide_whole_screen_begin();     /* (the resizable screen: under a message box) */
    redraw(arg_far(0) != 0);
    wide_whole_screen_end(whole);
    plat_profile_stop("map_view_redraw", profile);
    finish_void();
}

/* The selected unit's tile: the background under it, the unit as it blinks (shown or not). */
LIFTED_FAR(map_view_redraw_selected_unit) /* void (int shown) */
{
    if (wide_redraw_if_resized()) {     /* (the resizable screen: the window's size changed) */
        finish_void();
        return;
    }
    int16_t unit = word_at(SELECTED_UNIT);
    TileArea area = {unit_byte(unit, UNIT_X), unit_byte(unit, UNIT_Y), 1, 1};
    clip_area(&area);
    copy_background_area(area);
    draw_selected_unit(arg_far(0) != 0);
    show_area(area);
    finish_void();
}

/* Each European nation keeps its view (where it was centred, the zoom) between its turns. */
LIFTED_FAR(map_view_save_for_nation) /* void (void) */
{
    uint16_t view = (uint16_t)(NATION_VIEWS + data_word(PLAYING_NATION) * 6);
    set_data_word(view, data_word(VIEW_CENTRE_X));
    set_data_word((uint16_t)(view + 2), data_word(VIEW_CENTRE_Y));
    AX = data_word(VIEW_ZOOM);
    set_data_word((uint16_t)(view + 4), AX);
}

LIFTED_FAR(map_view_restore_for_nation) /* void (void) */
{
    uint16_t view = (uint16_t)(NATION_VIEWS + data_word(PLAYING_NATION) * 6);
    set_data_word(VIEW_CENTRE_X, data_word(view));
    set_data_word(VIEW_CENTRE_Y, data_word((uint16_t)(view + 2)));
    AX = data_word((uint16_t)(view + 4));
    set_data_word(VIEW_ZOOM, AX);
}

LIFTED_FAR(minimap_sprite_color) /* char (int phys0_sprite) */
{
    uint8_t color = sample_center(0, arg_far(0));
    lift_result_long = 0;
    return_byte(color);
}

LIFTED_FAR(minimap_terrain_color) /* char (int terrain_type) */
{
    uint8_t color = sample_center(1, arg_far(0));
    lift_result_long = 0;
    return_byte(color);
}

/* MINIMAP_COLORS from the centres of the terrain tiles (forests in their unforested colour) and
 * of the lone hills and mountains sprites. */
LIFTED_FAR(minimap_init_colors) /* void (void) */
{
    for (uint16_t type = 0; type < 8; type++) {
        set_data_byte((uint16_t)(MINIMAP_COLORS + type), sample_center(1, type));
        set_data_byte((uint16_t)(MINIMAP_COLORS + 0x10 + type), sample_center(1, type));
        set_data_byte((uint16_t)(MINIMAP_COLORS + 0x08 + type), sample_center(1, type));
    }
    set_data_byte(MINIMAP_COLORS + TERRAIN_ARCTIC, sample_center(1, TERRAIN_ARCTIC));
    set_data_byte(MINIMAP_COLORS + TERRAIN_OCEAN, sample_center(1, TERRAIN_OCEAN));
    set_data_byte(MINIMAP_COLORS + TERRAIN_SEA_LANE, sample_center(1, TERRAIN_SEA_LANE));
    set_data_byte(MINIMAP_COLORS + TERRAIN_MOUNTAINS, sample_center(0, SPRITE_MOUNTAINS_ALONE));
    set_data_byte(MINIMAP_COLORS + TERRAIN_HILLS, sample_center(0, SPRITE_HILLS_ALONE));
    finish_void();
}

/* The minimap's tiles: centred on the view's, within the map's edges. */
LIFTED_FAR(minimap_centre_on_view) /* void (void) */
{
    minimap_centre();
    lift_result_byte = 0;
    lift_result_long = 0;
    AX = data_word(MINIMAP_TOP);
}

LIFTED_FAR(minimap_draw_area) /* void (int x, int y, int width, int height, int nation, int hidden) */
{
    minimap_draw_tiles((int16_t)arg_far(0), (int16_t)arg_far(1), (int16_t)arg_far(2), (int16_t)arg_far(3),
                       (int16_t)arg_far(4), arg_far(5) != 0);
    finish_void();
}

LIFTED_FAR(minimap_draw) /* void (int nation) */
{
    minimap_draw_all((int16_t)arg_far(0));
    finish_void();
}

LIFTED_FAR(minimap_redraw_area) /* void (int x, int y, int width, int height, int show, int nation, int hidden) */
{
    TileArea area = {(int16_t)arg_far(0), (int16_t)arg_far(1), (int16_t)arg_far(2), (int16_t)arg_far(3)};
    minimap_redraw_tiles(&area, arg_far(4) != 0, (int16_t)arg_far(5), arg_far(6) != 0);
    set_arg_far(2, (uint16_t)area.width);
    set_arg_far(3, (uint16_t)area.height);
    finish_void();
}

LIFTED_FAR(minimap_redraw) /* void (int show, int nation) */
{
    minimap_redraw_all(arg_far(0) != 0, (int16_t)arg_far(1));
    finish_void();
}

/* ---- the zoom, the dissolve, the occupants ---- */

LIFTED_FAR(map_view_set_zoom) /* void (int zoom in AX) */
{
    set_data_word(VIEW_ZOOM, AX);
    return_nothing();
}

/* The view shown tile by tile in a pseudo-random order (a 16-bit LFSR, 65535 steps), from the
 * background to the screen; a small view (180 tiles at most) a tile per clock tick. Checked when
 * it does not wait for the clock. */
static int dissolve_quick(void)
{
    return (uint16_t)(data_word(VIEW_HEIGHT) * data_word(VIEW_WIDTH)) > 0xb4;
}

LIFTED_FAR_CHECKED_WHEN(map_view_dissolve, dissolve_quick()) /* void (void) */
{
    PUSH(BP);
    BP = SP;
    SP = (uint16_t)(SP - 0x18);
    uint16_t sequence = 1, step = 0;
    uint32_t last = 0;
    uint16_t area = (uint16_t)(data_word(VIEW_HEIGHT) * data_word(VIEW_WIDTH));
    set_data_word(TIMER_TICKS + 2, 0);
    set_data_word(TIMER_TICKS, 0);
    do {
        sequence = (uint16_t)(sequence & 1 ? (sequence >> 1) ^ 0xb400 : sequence >> 1);
        uint16_t tile = (uint16_t)(sequence - 1);
        if (tile >= area)
            continue;
        uint16_t width = data_word(VIEW_WIDTH);
        uint16_t row = (uint16_t)(tile / width), column = (uint16_t)(tile % width);
        uint16_t x = (uint16_t)((int16_t)(column + data_word(VIEW_MARGIN_X)) * (int16_t)data_word(VIEW_TILE_PIXELS_COPY));
        uint16_t y = (uint16_t)((int16_t)(row + data_word(VIEW_MARGIN_Y)) * (int16_t)data_word(VIEW_TILE_PIXELS) + 8);
        AX = x;
        BX = x;
        DX = y;
        call_far_function_popping(screen_show_rectangle, 3, data_word(VIEW_TILE_PIXELS), data_word(VIEW_TILE_PIXELS_COPY), y);
        if (area > 0xb4)
            continue;
        if (last != 0) {
            for (;;) {
                IRQ_POLL();
                call_far_function(timer_ticks, 0);
                int32_t passed = (int32_t)(((uint32_t)DX << 16 | AX) - last);
                if (passed >= 1)
                    break;
            }
        }
        call_far_function(timer_ticks, 0);
        last = (uint32_t)DX << 16 | AX;
    } while (++step != 0);
    SP = BP;
    BP = POP();
    return_nothing();
}

/* No nation's units or settlement on any tile (the occupation layer's high 4 bits). */
LIFTED_FAR(map_clear_occupant_nations) /* void (void) */
{
    PUSH(BP);
    BP = SP;
    SP = (uint16_t)(SP - 8);
    for (int16_t y = 0; y < (int16_t)data_word(MAP_HEIGHT); y++)
        for (int16_t x = 0; (int16_t)data_word(MAP_WIDTH) > x; x++)
            call_far_function(map_set_occupant_nation, 3, (uint16_t)x, (uint16_t)y, 0xffff);
    SP = BP;
    BP = POP();
    return_nothing();
}
