/* Zoom in the resizable screen's map mode (docs/RESIZABLE_SCREEN.md): the map's tiles at sizes
 * between the original zoom levels' 16, 8, 4 and 2 pixels.
 *
 * Zoom In and Zoom Out (the View menu, Z and X) step through ZOOM_TILE_SIZES; the menu's zoom
 * levels choose the original sizes. VIEW_ZOOM keeps an original level near the size (what the game
 * draws on the tiles and how far the view scrolls follow it); map_view_layout gives the real size
 * in VIEW_TILE_PIXELS and VIEW_SPRITE_SCALE, so the view, the copies between the surfaces and the
 * tile under the pointer follow it.
 *
 * At a size of no original level ("fine"), what the game draws for a tile is drawn at full size
 * (16-pixel tiles, all of zoom 0's details) and then reduced, a pixel of the tile size showing a
 * pixel of the full size (the first and last rows and columns of each tile kept): the terrain in a
 * full-size picture of the view, the units, colonies, villages and the cursor each on a small
 * full-size surface, drawn twice (on colours 0 and 255) to tell what they cover. The original
 * functions that work with 16 >> VIEW_ZOOM pixels (a unit's slide, the cursor's blink, a click on
 * the map) are run with the size instead.
 *
 * Outside the map mode, and at the original sizes, everything runs as the original (its behaviour
 * written in C: the *_body functions). */
#include <stdlib.h>
#include <string.h>
#include <stdio.h>

#include "game.h"
#include "hd.h"
#include "lift.h"
#include "platform/platform.h"

static const int16_t ZOOM_TILE_SIZES[] = {16, 14, 12, 10, 8, 6, 4, 2};
enum {
    ZOOM_TILE_SIZE_COUNT = sizeof ZOOM_TILE_SIZES / sizeof ZOOM_TILE_SIZES[0],
    FULL_TILE = 16,
    FULL_SCALE = 100,
    MAX_ZOOM = 3,
    NAMED_TILE = 10,    /* the smallest tile size the colonies' names are shown at */
};

/* menu_command_execute's commands (MENU.TXT's VIEW menu). */
enum {
    COMMAND_ZOOM_IN = 0x24,
    COMMAND_ZOOM_OUT = 0x25,
};

/* The host surfaces (widescreen.c's handles: these after the screen's and background's). */
enum {
    HANDLE_FULL_SIZE_VIEW = 0x30,   /* the terrain at full size, the view's origin at its (0, 0) */
    HANDLE_FULL_SIZE_SPRITE = 0x40, /* a tile's units, colony, village or cursor at full size */
    SPRITE_SURFACE_WIDTH = 160,     /* (room around the tile for what is drawn beyond it: flags,
                                       a colony's name) */
    SPRITE_SURFACE_HEIGHT = 96,
    SPRITE_TILE_X = 72,             /* the tile's top left on it */
    SPRITE_TILE_Y = 40,
};

/* map_cursor_blink's and unit_animate_move's data. */
enum {
    CURSOR_SPRITE = 0x13,               /* ICONS.SS: the cursor at zoom 0 (+ the zoom level) */
    HEADER_FLAG_FAST_SLIDE = 0x1000,    /* HEADER_FLAGS: 8 ticks a step instead of 10 */
};

static struct {
    int16_t tile;           /* the tile size at the zoom level below */
    int16_t zoom;           /* (VIEW_ZOOM: when the game sets another, the tile is its 16 >> zoom) */
    int full_size;          /* the terrain being drawn at full size */
    uint8_t *view;          /* HANDLE_FULL_SIZE_VIEW's pixels */
    int view_width, view_height;
    uint8_t sprite[2][SPRITE_SURFACE_WIDTH * SPRITE_SURFACE_HEIGHT];    /* on colour 0, on 255 */
    int sprite_pass;
    int mouse_changed;      /* map_view_handle_click's: the mouse's place given and its real one */
    uint16_t given_x, given_y, real_x, real_y;
} Zoom = {.tile = FULL_TILE};

static int16_t word_at(uint16_t offset) { return (int16_t)data_word(offset); }

static int16_t view_zoom(void)
{
    int16_t zoom = word_at(VIEW_ZOOM);
    return zoom < 0 ? 0 : zoom > MAX_ZOOM ? MAX_ZOOM : zoom;
}

/* The original level kept in VIEW_ZOOM for a tile size: zoom 0 (the colonies' names shown) at 14
 * pixels, where the reduced names are still readable; zoom 1 down to 6. (The terrain is drawn with
 * zoom 0's details at every fine size.) */
static int16_t zoom_for_tile(int16_t tile)
{
    return tile >= 14 ? 0 : tile >= 6 ? 1 : tile >= 4 ? 2 : MAX_ZOOM;
}

int zoom_tile_pixels(void)
{
    int16_t zoom = view_zoom();
    if (zoom != Zoom.zoom) {
        Zoom.zoom = zoom;
        Zoom.tile = (int16_t)(FULL_TILE >> zoom);
    }
    return Zoom.tile;
}

int zoom_is_fine(void) { return wide_map_mode() && zoom_tile_pixels() != FULL_TILE >> view_zoom(); }

int zoom_full_size(void) { return Zoom.full_size; }

int zoom_colonies_named(void) { return zoom_is_fine() ? zoom_tile_pixels() >= NAMED_TILE : view_zoom() == 0; }

uint16_t zoom_sprite_scale(int tile) { return (uint16_t)((tile * FULL_SCALE + FULL_TILE / 2) / FULL_TILE); }

static void set_tile(int16_t tile)
{
    Zoom.tile = tile;
    Zoom.zoom = zoom_for_tile(tile);
}

uint8_t *zoom_surface_pixels(uint16_t handle, int32_t *stride)
{
    if (handle == HANDLE_FULL_SIZE_VIEW && Zoom.view) {
        *stride = Zoom.view_width;
        return Zoom.view;
    }
    if (handle == HANDLE_FULL_SIZE_SPRITE) {
        *stride = SPRITE_SURFACE_WIDTH;
        return Zoom.sprite[Zoom.sprite_pass];
    }
    return NULL;
}

/* ---- reducing ---- */

/* The full-size pixel shown at a pixel of a tile grid of `tile` pixels (relative to the grid's
 * origin, either way): in each tile, the full tile's first and last pixels at its first and last,
 * those between evenly spread. */
static int full_size_offset(int offset, int tile)
{
    int whole = offset >= 0 ? offset / tile : -((tile - 1 - offset) / tile);
    int within = offset - whole * tile;
    return whole * FULL_TILE + (within * (FULL_TILE - 1) + (tile - 1) / 2) / (tile - 1);
}

static void read_record(uint16_t record, uint16_t words[4])
{
    for (int i = 0; i < 4; i++)
        words[i] = data_word((uint16_t)(record + 2 * i));
}

static void write_record(uint16_t record, const uint16_t words[4])
{
    for (int i = 0; i < 4; i++)
        set_data_word((uint16_t)(record + 2 * i), words[i]);
}

/* What `draw` draws for a tile at full size (on a surface whose record it is given, the tile's
 * top left at SPRITE_TILE_X, SPRITE_TILE_Y), reduced onto a surface with the tile's top left at
 * (x, y). */
typedef void (*FullSizeDrawing)(const uint16_t record[4], void *context);

/* What `draw` draws at full size, on colour 0 and on colour 255 (Zoom.sprite[0] and [1]: where
 * the two agree, it drew). */
static void draw_full_size_twice(FullSizeDrawing draw, void *context)
{
    uint16_t record[4] = {SPRITE_SURFACE_HEIGHT, SPRITE_SURFACE_WIDTH, HANDLE_FULL_SIZE_SPRITE, HOST_SEGMENT};
    uint16_t ax = AX, bx = BX, cx = CX, dx = DX;
    static int registered;
    if (hd_n && !registered) {
        hd_register(Zoom.sprite[0], sizeof Zoom.sprite[0]);
        hd_register(Zoom.sprite[1], sizeof Zoom.sprite[1]);
        registered = 1;
    }
    for (int pass = 0; pass < 2; pass++) {
        Zoom.sprite_pass = pass;
        memset(Zoom.sprite[pass], pass ? 0xff : 0, sizeof Zoom.sprite[pass]);
        hd_plain(Zoom.sprite[pass], sizeof Zoom.sprite[pass]);
        AX = ax, BX = bx, CX = cx, DX = dx;
        draw(record, context);
    }
    Zoom.sprite_pass = 0;
}

/* How far right the map's surfaces are drawn on: the view's right edge (its last column of tiles
 * may be partly shown, the panel beyond it). */
static int view_right_limit(const Surface *to)
{
    int limit = to->width;
    if (wide_map_mode() && word_at(VIEW_PIXEL_WIDTH) < limit)
        limit = word_at(VIEW_PIXEL_WIDTH);
    return limit;
}

static void put_clipped(const Surface *to, int x, int y, int right_limit, uint8_t colour)
{
    if (x >= right_limit)
        return;
    if (to->host) {
        if (x >= 0 && y >= 0 && y < to->height) {
            to->host[(int32_t)y * to->stride + x] = colour;
            hd_plain(&to->host[(int32_t)y * to->stride + x], 1);
        }
    } else {
        surface_put_pixel(to, (int16_t)x, (int16_t)y, colour);
    }
}

/* The HD layer: the pixel at (x, y) of `to` (just drawn from the full-size sprite, or not) shows the
 * full-size pixels its tile's pixel (row, column) covers. */
static void hd_reduced_sprite(const Surface *to, int x, int y, int right_limit, int row, int column, int tile,
                              int drawn)
{
    if (x >= right_limit || x < 0 || y < 0 || y >= to->height || x >= to->width)
        return;
    uint8_t *p;
    if (to->host)
        p = to->host + (int32_t)y * to->stride + x;
    else if (to->segment != HOST_SEGMENT)
        p = &mem[(LIN(to->segment, to->offset) + (uint32_t)(y * to->width + x)) % (MEM_SIZE + 0x10000)];
    else
        return;
    int x0 = SPRITE_TILE_X + full_size_offset(column, tile), x1 = SPRITE_TILE_X + full_size_offset(column + 1, tile);
    int y0 = SPRITE_TILE_Y + full_size_offset(row, tile), y1 = SPRITE_TILE_Y + full_size_offset(row + 1, tile);
    if (x1 > SPRITE_SURFACE_WIDTH) x1 = SPRITE_SURFACE_WIDTH;
    if (y1 > SPRITE_SURFACE_HEIGHT) y1 = SPRITE_SURFACE_HEIGHT;
    if (x1 <= x0) x1 = x0 + 1;
    if (y1 <= y0) y1 = y0 + 1;
    hd_reduce_sprite_pixel(p, Zoom.sprite[0], Zoom.sprite[1], SPRITE_SURFACE_WIDTH, x0, y0, x1, y1, drawn);
}

static void draw_reduced(const Surface *to, int16_t x, int16_t y, FullSizeDrawing draw, void *context)
{
    uint64_t profile = plat_profile_start();
    draw_full_size_twice(draw, context);
    int tile = zoom_tile_pixels();
    int right_limit = view_right_limit(to);
    const uint8_t *on_black = Zoom.sprite[0], *on_white = Zoom.sprite[1];
    for (int row = -SPRITE_TILE_Y; row < SPRITE_SURFACE_HEIGHT - SPRITE_TILE_Y; row++) {
        int from_y = SPRITE_TILE_Y + full_size_offset(row, tile);
        if (from_y < 0)
            continue;
        if (from_y >= SPRITE_SURFACE_HEIGHT)
            break;
        for (int column = -SPRITE_TILE_X; column < SPRITE_SURFACE_WIDTH - SPRITE_TILE_X; column++) {
            int from_x = SPRITE_TILE_X + full_size_offset(column, tile);
            if (from_x < 0)
                continue;
            if (from_x >= SPRITE_SURFACE_WIDTH)
                break;
            int at = from_y * SPRITE_SURFACE_WIDTH + from_x;
            int drawn = on_black[at] == on_white[at];
            if (drawn)
                put_clipped(to, x + column, y + row, right_limit, on_black[at]);
            if (hd_n)
                hd_reduced_sprite(to, x + column, y + row, right_limit, row, column, tile, drawn);
        }
    }
    plat_profile_stop("zoom: reduced sprite", profile);
}

/* Whether a sprite scale asks for drawing reduced: the map mode's VIEW_SPRITE_SCALE at a fine
 * size (not while the terrain is drawn at full size). */
static int reduced_scale(uint16_t scale)
{
    return scale < FULL_SCALE && scale == data_word(VIEW_SPRITE_SCALE) && zoom_is_fine();
}

/* ---- the terrain ---- */

void zoom_draw_terrain_reduced(void (*draw)(int16_t x, int16_t y, int16_t width, int16_t nation, int16_t height),
                               int16_t x, int16_t y, int16_t width, int16_t nation, int16_t height)
{
    call_far_function(map_view_layout, 0);
    int16_t tile = word_at(VIEW_TILE_PIXELS);
    /* the tiles drawn (as draw_terrain clips them) */
    int16_t left = x < word_at(VIEW_LEFT) ? word_at(VIEW_LEFT) : x;
    int16_t top = y < word_at(VIEW_TOP) ? word_at(VIEW_TOP) : y;
    int16_t right = (int16_t)(x + width - 1), bottom = (int16_t)(y + height - 1);
    if (right > word_at(VIEW_RIGHT))
        right = word_at(VIEW_RIGHT);
    if (bottom > word_at(VIEW_BOTTOM))
        bottom = word_at(VIEW_BOTTOM);

    /* the view at full size */
    int view_width = ((word_at(VIEW_PIXEL_WIDTH) + tile - 1) / tile + 2) * FULL_TILE;
    int view_height = ((word_at(VIEW_PIXEL_HEIGHT) + tile - 1) / tile + 2) * FULL_TILE;
    if (!Zoom.view || view_width != Zoom.view_width || view_height != Zoom.view_height) {
        hd_unregister(Zoom.view);
        free(Zoom.view);
        Zoom.view = calloc((size_t)view_width * (size_t)view_height, 1);
        if (!Zoom.view) {
            fprintf(stderr, "recol: no memory for the zoomed view\n");
            exit(1);
        }
        hd_register(Zoom.view, (size_t)view_width * (size_t)view_height);
        Zoom.view_width = view_width;
        Zoom.view_height = view_height;
    }
    uint16_t background[4], full_size[4] = {(uint16_t)view_height, (uint16_t)view_width, HANDLE_FULL_SIZE_VIEW,
                                            HOST_SEGMENT};
    read_record(BACKGROUND_SURFACE, background);
    write_record(BACKGROUND_SURFACE, full_size);
    Zoom.full_size = 1;
    draw(x, y, width, nation, height);
    Zoom.full_size = 0;
    write_record(BACKGROUND_SURFACE, background);
    call_far_function(map_view_layout, 0);
    if (right < left || bottom < top)
        return;

    uint64_t profile = plat_profile_start();
    Surface to = surface_record(DS, BACKGROUND_SURFACE);
    if (!to.host)
        return;
    /* (with the tiles drawn beyond the map's edges, terrain.c) */
    terrain_beyond_map_extent(&left, &top, &right, &bottom);
    int first_x = (left - word_at(VIEW_LEFT) + word_at(VIEW_MARGIN_X)) * tile;
    int first_y = (top - word_at(VIEW_TOP) + word_at(VIEW_MARGIN_Y)) * tile;
    int end_x = first_x + (right - left + 1) * tile, end_y = first_y + (bottom - top + 1) * tile;
    /* within the surface and the view (its last column may be partly shown) */
    if (first_x < 0)
        first_x = 0;
    if (first_y < 0)
        first_y = 0;
    if (end_x > view_right_limit(&to))
        end_x = view_right_limit(&to);
    if (end_y > to.height)
        end_y = to.height;
    if (end_x <= first_x)
        return;
    /* each column's full-size pixel, once */
    static int *columns;
    static int column_count;
    if (end_x > column_count) {
        free(columns);
        columns = malloc(sizeof *columns * (size_t)end_x);
        column_count = columns ? end_x : 0;
        if (!columns)
            return;
    }
    for (int pixel_x = first_x; pixel_x < end_x; pixel_x++) {
        int from_x = full_size_offset(pixel_x, tile);
        columns[pixel_x] = from_x < 0 ? 0 : from_x >= view_width ? view_width - 1 : from_x;
    }
    for (int pixel_y = first_y; pixel_y < end_y; pixel_y++) {
        int from_y = full_size_offset(pixel_y, tile);
        if (from_y < 0 || from_y >= view_height)
            continue;
        const uint8_t *row = Zoom.view + (size_t)from_y * view_width;
        uint8_t *out = to.host + (int32_t)pixel_y * to.stride;
        for (int pixel_x = first_x; pixel_x < end_x; pixel_x++)
            out[pixel_x] = row[columns[pixel_x]];
        if (hd_n) {     /* each pixel's HD block from the full-size pixels it stands for */
            int from_y_end = full_size_offset(pixel_y + 1, tile);
            if (from_y_end > view_height) from_y_end = view_height;
            if (from_y_end <= from_y) from_y_end = from_y + 1;
            for (int pixel_x = first_x; pixel_x < end_x; pixel_x++) {
                int from_x = columns[pixel_x], from_x_end = full_size_offset(pixel_x + 1, tile);
                if (from_x_end > view_width) from_x_end = view_width;
                if (from_x_end <= from_x) from_x_end = from_x + 1;
                hd_reduce_pixel(out + pixel_x, Zoom.view, view_width, from_x, from_y, from_x_end, from_y_end,
                                row + from_x);
            }
        }
    }
    plat_profile_stop("zoom: reduce terrain", profile);
}

/* ---- units, colonies, villages ---- */

/* unit_draw draws on the screen surface: its record is the full-size surface's meanwhile. */
typedef struct {
    uint16_t unit, flags;
} UnitDrawing;

static void draw_unit_full_size(const uint16_t record[4], void *context)
{
    const UnitDrawing *drawing = context;
    uint16_t screen[4];
    read_record(SCREEN_SURFACE, screen);
    write_record(SCREEN_SURFACE, record);
    AX = drawing->unit;
    DX = drawing->flags;
    BX = SPRITE_TILE_X;
    call_far_function_popping(unit_draw_plain, 3, FULL_SCALE, FULL_TILE, SPRITE_TILE_Y);
    write_record(SCREEN_SURFACE, screen);
}

LIFTED_FAR_POPPING(unit_draw, 6) /* void (int unit in AX, int flags in DX, int x in BX, int scale, int width, int y) */
{
    if (!reduced_scale(arg_far(0))) {
        unit_draw_body();
        return_nothing();
        return;
    }
    UnitDrawing drawing = {AX, DX};
    Surface screen = surface_record(DS, SCREEN_SURFACE);
    draw_reduced(&screen, (int16_t)BX, (int16_t)arg_far(2), draw_unit_full_size, &drawing);
    return_nothing();
}

/* village_draw and colony_draw take the surface by value. */
typedef struct {
    uint16_t index, labelled;
} SettlementDrawing;

static void draw_village_full_size(const uint16_t record[4], void *context)
{
    const SettlementDrawing *drawing = context;
    AX = drawing->index;
    DX = SPRITE_TILE_X;
    BX = SPRITE_TILE_Y;
    call_far_function_popping(village_draw_plain, 5, FULL_SCALE, record[0], record[1], record[2], record[3]);
}

static void draw_colony_full_size(const uint16_t record[4], void *context)
{
    const SettlementDrawing *drawing = context;
    AX = drawing->index;
    DX = SPRITE_TILE_X;
    BX = SPRITE_TILE_Y;
    call_far_function_popping(colony_draw_plain, 7, drawing->labelled, drawing->labelled, FULL_SCALE, record[0],
                              record[1], record[2], record[3]);
}

LIFTED_FAR_POPPING(village_draw, 10) /* void (int village in AX, int x in DX, int y in BX, int scale, Surface) */
{
    if (!reduced_scale(arg_far(0))) {
        village_draw_body();
        return_nothing();
        return;
    }
    SettlementDrawing drawing = {AX, 0};
    Surface to = surface_record(SS, (uint16_t)(SP + 4 + 2 * 1));
    draw_reduced(&to, (int16_t)DX, (int16_t)BX, draw_village_full_size, &drawing);
    return_nothing();
}

/* A colony's name at full size (readable), centred under the reduced colony, at the same height in
 * the tile as at full size: what the labelled drawing has that the plain one has not. */
static void draw_colony_name(const Surface *to, int16_t x, int16_t y, uint16_t colony, uint16_t labelled)
{
    static uint8_t named[2][SPRITE_SURFACE_WIDTH * SPRITE_SURFACE_HEIGHT];
    SettlementDrawing drawing = {colony, labelled};
    draw_full_size_twice(draw_colony_full_size, &drawing);
    memcpy(named, Zoom.sprite, sizeof named);
    drawing.labelled = 0;
    draw_full_size_twice(draw_colony_full_size, &drawing);
    const uint8_t *plain_black = Zoom.sprite[0], *plain_white = Zoom.sprite[1];
    int left = SPRITE_SURFACE_WIDTH, right = -1, top = SPRITE_SURFACE_HEIGHT, bottom = -1;
    static uint8_t is_name[SPRITE_SURFACE_WIDTH * SPRITE_SURFACE_HEIGHT];
    for (int row = 0; row < SPRITE_SURFACE_HEIGHT; row++)
        for (int column = 0; column < SPRITE_SURFACE_WIDTH; column++) {
            int at = row * SPRITE_SURFACE_WIDTH + column;
            int drawn = named[0][at] == named[1][at], plain = plain_black[at] == plain_white[at];
            is_name[at] = (uint8_t)(drawn && (!plain || named[0][at] != plain_black[at]));
            if (!is_name[at])
                continue;
            left = column < left ? column : left;
            right = column > right ? column : right;
            top = row < top ? row : top;
            bottom = row > bottom ? row : bottom;
        }
    if (right < left)
        return;
    int tile = zoom_tile_pixels();
    int shift_x = x + tile / 2 - (left + right + 1) / 2;
    int shift_y = y + (top - SPRITE_TILE_Y) * tile / FULL_TILE - top;
    int right_limit = view_right_limit(to);
    for (int row = top; row <= bottom; row++)
        for (int column = left; column <= right; column++) {
            int at = row * SPRITE_SURFACE_WIDTH + column;
            if (is_name[at])
                put_clipped(to, column + shift_x, row + shift_y, right_limit, named[0][at]);
        }
}

LIFTED_FAR_POPPING(colony_draw, 14) /* void (int colony in AX, int x in DX, int y in BX, int labelled,
                                       int labelled, int scale, Surface) */
{
    if (!reduced_scale(arg_far(2))) {
        colony_draw_body();
        return_nothing();
        return;
    }
    uint16_t colony = AX, labelled = arg_far(0);
    int16_t x = (int16_t)DX, y = (int16_t)BX;
    Surface to = surface_record(SS, (uint16_t)(SP + 4 + 2 * 3));
    /* (the name at full size: draw_colonies labels the colonies from NAMED_TILE pixels) */
    SettlementDrawing drawing = {colony, 0};
    draw_reduced(&to, x, y, draw_colony_full_size, &drawing);
    if (labelled)
        draw_colony_name(&to, x, y, colony, labelled);
    return_nothing();
}

/* ---- the cursor ---- */

static void draw_cursor_full_size(const uint16_t record[4], void *context)
{
    (void)context;
    uint16_t screen[4];
    read_record(SCREEN_SURFACE, screen);
    write_record(SCREEN_SURFACE, record);
    FarPointer sheet = data_far_pointer(ICON_SPRITES);
    AX = CURSOR_SPRITE;
    DX = SPRITE_TILE_X;
    BX = SCREEN_SURFACE;
    call_far_function_popping(sprite_draw, 3, SPRITE_TILE_Y, sheet.offset, sheet.segment);
    write_record(SCREEN_SURFACE, screen);
}

/* map_cursor_blink at a fine size: the cursor (in view mode) or the selected unit blinks, on the
 * map and the minimap. */
void zoom_cursor_blink(void)
{
    set_data_word(CURSOR_SHOWN, data_word(CURSOR_SHOWN) == 0);
    if (!data_word(VIEW_MODE)) {
        uint16_t unit = (uint16_t)(UNITS + data_word(HEADER_UNIT_INDEX) * UNIT_SIZE);
        call_far_function(map_cursor_set, 2, data_byte((uint16_t)(unit + UNIT_X)), data_byte((uint16_t)(unit + UNIT_Y)));
    }
    if (data_word(END_OF_TURN))
        call_far_function(status_panel_draw_end_of_turn, 1, 1);
    int16_t x = word_at(CURSOR_X), y = word_at(CURSOR_Y);
    if (call_far_function(map_is_inner_tile, 2, (uint16_t)x, (uint16_t)y)) {
        uint16_t nation = data_word(REVEAL_MAP) ? 0xffff : data_word(VIEWING_NATION);
        call_far_function(minimap_redraw_area, 7, (uint16_t)x, (uint16_t)y, 1, 1, 1, nation, data_word(CURSOR_SHOWN));
    }
    if (x < word_at(VIEW_LEFT) || x >= word_at(VIEW_LEFT) + word_at(VIEW_WIDTH) || y < word_at(VIEW_TOP) ||
        y >= word_at(VIEW_TOP) + word_at(VIEW_HEIGHT))
        return;
    int16_t pixel_x = (int16_t)((x - word_at(VIEW_LEFT) + word_at(VIEW_MARGIN_X)) * word_at(VIEW_TILE_PIXELS_COPY));
    int16_t pixel_y = (int16_t)((y - word_at(VIEW_TOP) + word_at(VIEW_MARGIN_Y)) * word_at(VIEW_TILE_PIXELS));
    /* (the view's last column may be partly shown) */
    int16_t width = word_at(VIEW_TILE_PIXELS_COPY);
    if (pixel_x + width > word_at(VIEW_PIXEL_WIDTH))
        width = (int16_t)(word_at(VIEW_PIXEL_WIDTH) - pixel_x);
    AX = BX = (uint16_t)pixel_x;
    DX = (uint16_t)pixel_y;
    call_far_function_popping(surface_blit, 11, data_word(VIEW_TILE_PIXELS), (uint16_t)width,
                              (uint16_t)(pixel_y + VIEW_SCREEN_TOP), data_word(SCREEN_SURFACE),
                              data_word(SCREEN_SURFACE + 2), data_word(SCREEN_SURFACE + 4),
                              data_word(SCREEN_SURFACE + 6), data_word(BACKGROUND_SURFACE),
                              data_word(BACKGROUND_SURFACE + 2), data_word(BACKGROUND_SURFACE + 4),
                              data_word(BACKGROUND_SURFACE + 6));
    if (!data_word(VIEW_MODE))
        call_far_function(map_view_draw_selected_unit, 1, data_word(CURSOR_SHOWN) == 0);
    else
        call_far_function(map_view_draw_units, 4, (uint16_t)x, (uint16_t)y, 1, 1);
    if (data_word(VIEW_MODE) && data_word(CURSOR_SHOWN)) {
        Surface screen = surface_record(DS, SCREEN_SURFACE);
        draw_reduced(&screen, pixel_x, (int16_t)(pixel_y + VIEW_SCREEN_TOP), draw_cursor_full_size, NULL);
    }
    AX = BX = (uint16_t)pixel_x;
    DX = (uint16_t)(pixel_y + VIEW_SCREEN_TOP);
    call_far_function_popping(screen_show_rectangle, 3, data_word(VIEW_TILE_PIXELS), data_word(VIEW_TILE_PIXELS_COPY),
                              (uint16_t)(pixel_y + VIEW_SCREEN_TOP));
}

/* ---- a unit's slide ---- */

static uint32_t timer_now(void)
{
    uint16_t low = call_far_function(timer_ticks, 0);
    return (uint32_t)DX << 16 | low;
}

static void draw_unit_at(uint16_t unit, uint16_t flags, int16_t x, int16_t y)
{
    AX = unit;
    DX = flags;
    BX = (uint16_t)x;
    call_far_function_popping(unit_draw, 3, data_word(VIEW_SPRITE_SCALE), data_word(VIEW_TILE_PIXELS_COPY), (uint16_t)y);
}

static int16_t sign(int16_t value) { return (int16_t)(value > 0 ? 1 : value < 0 ? -1 : 0); }

static void surface_blit_records(int16_t from_x, int16_t from_y, uint16_t from, int16_t to_x, int16_t to_y, uint16_t to,
                                 int16_t width, int16_t height)
{
    AX = (uint16_t)from_x;
    DX = (uint16_t)from_y;
    BX = (uint16_t)to_x;
    call_far_function_popping(surface_blit, 11, (uint16_t)height, (uint16_t)width, (uint16_t)to_y, data_word(to),
                              data_word((uint16_t)(to + 2)), data_word((uint16_t)(to + 4)),
                              data_word((uint16_t)(to + 6)), data_word(from), data_word((uint16_t)(from + 2)),
                              data_word((uint16_t)(from + 4)), data_word((uint16_t)(from + 6)));
}

/* unit_animate_move: the unit slides from tile to tile a pixel a step, `steps` steps (the tile's
 * size) `ticks_per_step` apart; the other unit (or -1: the one it attacks, say) is drawn on its
 * tile meanwhile, and again after (with flag 0x10) under the unit back on its tile. */
static void slide_unit(uint16_t unit, uint16_t flags, int16_t other, int16_t from_x, int16_t from_y, int16_t to_x,
                       int16_t to_y, int16_t steps, int32_t ticks_per_step)
{
    call_far_function(map_view_redraw_area, 5, (uint16_t)from_x, (uint16_t)from_y, (uint16_t)from_x,
                      (uint16_t)from_y, 1);
    int16_t left = to_x < from_x ? to_x : from_x, top = to_y < from_y ? to_y : from_y;
    int16_t columns = to_x != from_x ? 2 : 1, rows = to_y != from_y ? 2 : 1;
    int16_t tile_width = word_at(VIEW_TILE_PIXELS_COPY), tile_height = word_at(VIEW_TILE_PIXELS);
    int16_t width = (int16_t)(tile_width * columns), height = (int16_t)(tile_height * rows);
    call_far_function(map_view_copy_background_area, 4, (uint16_t)left, (uint16_t)top, (uint16_t)columns,
                      (uint16_t)rows);
    call_far_function(map_view_draw_units, 4, (uint16_t)left, (uint16_t)top, (uint16_t)columns, (uint16_t)rows);
    int16_t other_x = 0, other_y = 0;
    if (other >= 0) {
        uint16_t record = (uint16_t)(UNITS + other * UNIT_SIZE);
        other_x = data_byte((uint16_t)(record + UNIT_X));
        other_y = data_byte((uint16_t)(record + UNIT_Y));
        call_far_function(map_view_copy_background_area, 4, (uint16_t)other_x, (uint16_t)other_y, 1, 1);
        draw_unit_at((uint16_t)other, 0,
                     (int16_t)((other_x - word_at(VIEW_LEFT) + word_at(VIEW_MARGIN_X)) * tile_width),
                     (int16_t)((other_y - word_at(VIEW_TOP) + word_at(VIEW_MARGIN_Y)) * tile_height + VIEW_SCREEN_TOP));
    }
    int16_t pixel_y = (int16_t)((top - word_at(VIEW_TOP) + word_at(VIEW_MARGIN_Y)) * tile_height + VIEW_SCREEN_TOP);
    int16_t pixel_x = (int16_t)((word_at(VIEW_MARGIN_X) - word_at(VIEW_LEFT) + left) * tile_width);
    /* what is under the slide, kept */
    surface_blit_records(pixel_x, pixel_y, SCREEN_SURFACE, 0, 0, UNIT_SLIDE_SAVE_SURFACE, width, height);
    int16_t step_x = sign((int16_t)(to_x - from_x)), step_y = sign((int16_t)(to_y - from_y));
    int16_t unit_x = (int16_t)((step_x < 0 ? tile_width : 0) + pixel_x);
    int16_t unit_y = (int16_t)((step_y < 0 ? tile_height : 0) + pixel_y);
    set_data_word(TIMER_TICKS, 0);
    set_data_word(TIMER_TICKS + 2, 0);
    uint32_t last = timer_now();
    for (int16_t step = 0; step < steps; step++) {
        surface_blit_records(0, 0, UNIT_SLIDE_SAVE_SURFACE, pixel_x, pixel_y, SCREEN_SURFACE, width, height);
        draw_unit_at(unit, flags, unit_x, unit_y);
        AX = BX = (uint16_t)pixel_x;
        DX = (uint16_t)pixel_y;
        call_far_function_popping(screen_show_rectangle, 3, (uint16_t)height, (uint16_t)width, (uint16_t)pixel_y);
        unit_x = (int16_t)(unit_x + step_x);
        unit_y = (int16_t)(unit_y + step_y);
        if (steps - 1 > step) {
            uint32_t now;
            do {
                IRQ_POLL();
                now = timer_now();
            } while ((int32_t)(now - last) < ticks_per_step);
            last = now;
        }
    }
    if (other < 0)
        return;
    call_far_function(map_view_copy_background_area, 4, (uint16_t)other_x, (uint16_t)other_y, 1, 1);
    if (flags & 0x10)
        draw_unit_at((uint16_t)other, 0,
                     (int16_t)((other_x - word_at(VIEW_LEFT) + word_at(VIEW_MARGIN_X)) * tile_width),
                     (int16_t)((other_y - word_at(VIEW_TOP) + word_at(VIEW_MARGIN_Y)) * tile_height + VIEW_SCREEN_TOP));
    call_far_function(map_view_copy_background_area, 4, (uint16_t)from_x, (uint16_t)from_y, 1, 1);
    draw_unit_at(unit, flags, (int16_t)((word_at(VIEW_MARGIN_X) - word_at(VIEW_LEFT) + from_x) * tile_width),
                 (int16_t)((from_y - word_at(VIEW_TOP) + word_at(VIEW_MARGIN_Y)) * tile_height + VIEW_SCREEN_TOP));
    AX = BX = (uint16_t)pixel_x;
    DX = (uint16_t)pixel_y;
    call_far_function_popping(screen_show_rectangle, 3, (uint16_t)height, (uint16_t)width, (uint16_t)pixel_y);
}

/* (not checked: it waits for the clock) */
LIFTED_FAR_UNCHECKED(unit_animate_move) /* void (int unit, int flags, int other_unit, int from_x, int from_y,
                                           int to_x, int to_y) */
{
    /* the original's: 16 >> VIEW_ZOOM steps, 10 ticks apart at zoom 0 (8 with the fast slide),
     * twice as many at each level after; at a fine size, a tile's size of steps in the time of
     * the original's 16 */
    uint16_t ticks = (data_word(HEADER_FLAGS) & HEADER_FLAG_FAST_SLIDE) ? 8 : 10;
    uint8_t zoom = data_byte(VIEW_ZOOM) & 0x1f;
    int16_t steps = (int16_t)(FULL_TILE >> zoom);
    int32_t ticks_per_step = (int16_t)(uint16_t)((uint32_t)ticks << zoom);
    if (zoom_is_fine()) {
        steps = (int16_t)zoom_tile_pixels();
        ticks_per_step = ticks * FULL_TILE / steps;
    }
    PUSH(BP);
    BP = SP;
    SP = (uint16_t)(SP - 0x24);
    PUSH(DI);
    PUSH(SI);
    slide_unit(RW(SS, (uint16_t)(BP + 6)), RW(SS, (uint16_t)(BP + 8)), (int16_t)RW(SS, (uint16_t)(BP + 0xa)),
               (int16_t)RW(SS, (uint16_t)(BP + 0xc)), (int16_t)RW(SS, (uint16_t)(BP + 0xe)),
               (int16_t)RW(SS, (uint16_t)(BP + 0x10)), (int16_t)RW(SS, (uint16_t)(BP + 0x12)), steps, ticks_per_step);
    SI = POP();
    DI = POP();
    SP = BP;
    BP = POP();
    return_nothing();
}

/* ---- a click on the map ---- */

/* map_view_handle_click finds the tile under the mouse with 16 >> VIEW_ZOOM pixel tiles: at a
 * fine size it is given the mouse's place on that tile at the original size, its real place
 * coming back when it returns or the mouse is next polled (unless it moved meanwhile). */
LIFTED_FAR_UNCHECKED(map_view_handle_click) /* void (void) (not checked: it can open the colony screen) */
{
    if (zoom_is_fine()) {
        int16_t tile = (int16_t)zoom_tile_pixels(), original = (int16_t)(FULL_TILE >> view_zoom());
        int16_t x = word_at(MOUSE_X), y = (int16_t)(word_at(MOUSE_Y) - VIEW_SCREEN_TOP);
        Zoom.real_x = data_word(MOUSE_X);
        Zoom.real_y = data_word(MOUSE_Y);
        Zoom.given_x = (uint16_t)(x / tile * original + original / 2);
        Zoom.given_y = (uint16_t)(y / tile * original + original / 2 + VIEW_SCREEN_TOP);
        Zoom.mouse_changed = 1;
        set_data_word(MOUSE_X, Zoom.given_x);
        set_data_word(MOUSE_Y, Zoom.given_y);
    }
    map_view_handle_click_body();
    if (getenv("RECOL_WIDE_DEBUG"))
        fprintf(stderr, "click (%d, %d) given (%d, %d): view %d,%d margin %d,%d tile %d cursor %d,%d\n",
                (int16_t)Zoom.real_x, (int16_t)Zoom.real_y, (int16_t)Zoom.given_x, (int16_t)Zoom.given_y,
                word_at(VIEW_LEFT), word_at(VIEW_TOP), word_at(VIEW_MARGIN_X), word_at(VIEW_MARGIN_Y),
                word_at(VIEW_TILE_PIXELS), word_at(CURSOR_X), word_at(CURSOR_Y));
    uint16_t ax = AX, dx = DX;
    zoom_mouse_restore();
    AX = ax, DX = dx;
}

void zoom_mouse_restore(void)
{
    if (!Zoom.mouse_changed)
        return;
    Zoom.mouse_changed = 0;
    if (data_word(MOUSE_X) == Zoom.given_x && data_word(MOUSE_Y) == Zoom.given_y) {
        set_data_word(MOUSE_X, Zoom.real_x);
        set_data_word(MOUSE_Y, Zoom.real_y);
    }
}

/* ---- zooming ---- */

/* map_view_zoom_to as the original (map_input.c), called as a far function. */
static void map_view_zoom_to_plain(void)
{
    map_view_zoom_to_body();
    RET_FAR(0);
}

/* The view at another tile size (the original zoom functions do the rest). */
static void zoom_to_tile(int16_t tile)
{
    set_tile(tile);
    call_far_function(map_view_zoom_to_plain, 1, (uint16_t)Zoom.zoom);
}

/* The menu's zoom levels (and anything else zooming to a level): its original size. */
LIFTED_FAR_UNCHECKED(map_view_zoom_to) /* void (int zoom) (not checked: it redraws the view) */
{
    if (wide_map_mode()) {
        int16_t zoom = (int16_t)arg_far(0);
        zoom = zoom < 0 ? 0 : zoom > MAX_ZOOM ? MAX_ZOOM : zoom;
        set_tile((int16_t)(FULL_TILE >> zoom));
    }
    map_view_zoom_to_body();
}

/* Zoom In and Zoom Out: in the map mode, a tile size at a time. */
LIFTED_FAR_UNCHECKED(menu_command_execute) /* void (int command) (not checked: dialogs) */
{
    uint16_t command = arg_far(0);
    if (!wide_map_mode() || (command != COMMAND_ZOOM_IN && command != COMMAND_ZOOM_OUT)) {
        menu_command_execute_body();
        return;
    }
    int16_t tile = (int16_t)zoom_tile_pixels();
    int i = 0;
    while (i < ZOOM_TILE_SIZE_COUNT - 1 && ZOOM_TILE_SIZES[i] > tile)
        i++;
    i += command == COMMAND_ZOOM_IN ? -1 : 1;
    if (i >= 0 && i < ZOOM_TILE_SIZE_COUNT)
        zoom_to_tile(ZOOM_TILE_SIZES[i]);
    call_far_function(orders_menu_update, 0);
    return_nothing();
}
