/* The resizable screen: the map screen fills a window of any size (docs/RESIZABLE_SCREEN.md).
 *
 * The game's drawing code addresses a surface's pixels with 16-bit offsets, so its surfaces are
 * at most 64K (320x200). In the map mode the screen and background surfaces are host surfaces
 * (game.h) of the window's size instead, drawn only by the C primitives (draw.c) and the map's
 * drawing in C (terrain.c, mapview.c); what the screen shows is copied to a display of the same
 * size (the VGA's memory stays 320x200), which the platform presents. Outside the map mode the
 * surfaces are the game's own and the platform shows the VGA's 320x200 centred.
 *
 * The map mode starts with the map screen's full redraw (screen_redraw_all) and ends when a
 * full-screen picture is loaded (picture_load*: the colony, Europe, the reports ...). */
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

#include "game.h"
#include "lift.h"
#include "platform/platform.h"
#include "helpers.h"
#include "renderer.h"

enum {
    HANDLE_SCREEN = 0x10,
    HANDLE_BACKGROUND = 0x20,
    HANDLE_DISPLAY = 0x28,          /* (the display's, as a render target: no record names it) */
    HANDLE_VIEWS = 0x80,            /* views of them (wide_view_begin): 0x10 per depth, the
                                       background's 8 after the screen's */
};

enum {
    PANEL_WIDTH = 80,           /* the status panel and minimap, right of the map view */
    PANEL_X = 240,              /* where they are on the 320x200 screen */
    MENU_BAR_HEIGHT = 7,
    ORIGINAL_VIEW_PIXEL_WIDTH = 240,
    ORIGINAL_VIEW_PIXEL_HEIGHT = 192,
};

static uint16_t game_ds;    /* the program's data segment (for the mouse pointer) */

enum {
    POINTER_X = 0x92fc,     /* words: where the game's own pointer is (game pixels) */
    POINTER_Y = 0x92fe,
};

static struct {
    int map_mode;
    int width, height;                  /* the map mode's screen */
    uint8_t *screen, *background, *display;
    uint16_t saved[2][4];               /* the game's own surface records */
    uint16_t saved_pointer_drawn;       /* MOUSE_POINTER_DRAWN */
    int view_depth;                     /* views of the screen (wide_view_begin) */
    int dirty_top, dirty_bottom;        /* the display's rows changed since it was last presented */
    struct {
        uint16_t saved[2][4];
        int origin_x, origin_y, mouse;
    } views[8];
} W;

int wide_enabled(void) { return plat_resizable(); }
int wide_map_mode(void) { return W.map_mode; }
int wide_width(void) { return W.map_mode ? W.width : 320; }
int wide_height(void) { return W.map_mode ? W.height : 200; }

/* The view's width is a whole number of full-size tiles (and so of tiles at every zoom); the
 * panel takes the rest. */
int wide_view_pixel_width(void)
{
    if (!W.map_mode)
        return ORIGINAL_VIEW_PIXEL_WIDTH;
    return (W.width - PANEL_WIDTH) / 16 * 16;
}

int wide_view_pixel_height(void) { return W.map_mode ? W.height - VIEW_SCREEN_TOP : ORIGINAL_VIEW_PIXEL_HEIGHT; }

int wide_screen_width(void) { return W.map_mode ? (int16_t)data_word(SCREEN_SURFACE + 2) : 320; }
int wide_screen_height(void) { return W.map_mode ? (int16_t)data_word(SCREEN_SURFACE) : 200; }

int wide_panel_shift(void) { return W.map_mode ? wide_view_pixel_width() - PANEL_X : 0; }

uint8_t *host_surface_pixels(uint16_t handle, int32_t *stride, int *origin_x, int *origin_y)
{
    *stride = W.width;
    *origin_x = *origin_y = 0;
    uint8_t *zoom_pixels = zoom_surface_pixels(handle, stride);    /* (zoom.c's) */
    if (zoom_pixels)
        return zoom_pixels;
    if (!W.map_mode)
        return NULL;
    switch (handle) {
    case HANDLE_SCREEN: return W.screen;
    case HANDLE_BACKGROUND: return W.background;
    }
    int depth = (handle - HANDLE_VIEWS) >> 4;
    if (handle < HANDLE_VIEWS || depth >= W.view_depth)
        return NULL;
    *origin_x = W.views[depth].origin_x;
    *origin_y = W.views[depth].origin_y;
    return ((handle & 8) ? W.background : W.screen) + (size_t)*origin_y * W.width + *origin_x;
}

static void write_host_record(uint16_t record, int width, int height, uint16_t handle)
{
    uint16_t words[4] = {(uint16_t)height, (uint16_t)width, handle, HOST_SEGMENT};
    write_record(record, words);
}

void wide_enter_map_mode(void)
{
    if (!wide_enabled() || W.view_depth)
        return;
    int width, height;
    plat_screen_size(&width, &height);
    if (!W.map_mode) {
        read_record(SCREEN_SURFACE, W.saved[0]);
        read_record(BACKGROUND_SURFACE, W.saved[1]);
        /* the game's own mouse pointer is drawn on the VGA's 320x200 memory, clipped to it by
         * arithmetic that goes wrong further out (it would write past the VGA's memory): in the
         * map mode the game works as with a mouse driver's pointer (only shown or hidden), and the
         * pointer is drawn on the display instead (wide_draw_pointer) */
        W.saved_pointer_drawn = data_word(MOUSE_POINTER_DRAWN);
        set_data_word(MOUSE_POINTER_DRAWN, 0);
    }
    if (!W.screen || width != W.width || height != W.height) {
        size_t size = (size_t)width * (size_t)height;
        render_host_target_gone(W.screen);
        render_host_target_gone(W.background);
        render_host_target_gone(W.display);
        free(W.screen);
        free(W.background);
        free(W.display);
        W.screen = calloc(size, 1);
        W.background = calloc(size, 1);
        W.display = calloc(size, 1);
        if (!W.screen || !W.background || !W.display) {
            fprintf(stderr, "recol: no memory for a %dx%d screen\n", width, height);
            exit(1);
        }
        render_host_target(W.screen, size);
        render_host_target(W.background, size);
        render_host_target(W.display, size);
        W.width = width;
        W.height = height;
        W.dirty_top = 0;
        W.dirty_bottom = height - 1;
    }
    if (getenv("RECOL_WIDE_DEBUG"))
        fprintf(stderr, "map mode %dx%d\n", width, height);
    W.map_mode = 1;
    game_ds = DS;
    write_host_record(SCREEN_SURFACE, W.width, W.height, HANDLE_SCREEN);
    write_host_record(BACKGROUND_SURFACE, W.width, W.height, HANDLE_BACKGROUND);
}

void wide_leave_map_mode(void)
{
    if (!W.map_mode)
        return;
    W.view_depth = 0;   /* (views end with it: their wide_view_end finds the map mode over) */
    if (getenv("RECOL_WIDE_DEBUG"))
        fprintf(stderr, "map mode left\n");
    write_record(SCREEN_SURFACE, W.saved[0]);
    write_record(BACKGROUND_SURFACE, W.saved[1]);
    /* (the pointer's place as the game's own pointer keeps it, within the 320x200 screen: drawn
     * further out it would write past the VGA's memory, over the palette kept at A000:FC00) */
    if ((int16_t)data_word(POINTER_X) > 319 || (int16_t)data_word(POINTER_X) < 0)
        set_data_word(POINTER_X, (int16_t)data_word(POINTER_X) < 0 ? 0 : 319);
    if ((int16_t)data_word(POINTER_Y) > 199 || (int16_t)data_word(POINTER_Y) < 0)
        set_data_word(POINTER_Y, (int16_t)data_word(POINTER_Y) < 0 ? 0 : 199);
    set_data_word(MOUSE_POINTER_DRAWN, W.saved_pointer_drawn);
    if (data_word(STATUS_AREA_X) == 0 && data_word(STATUS_AREA_WIDTH) == W.width)
        set_data_word(STATUS_AREA_WIDTH, 320);
    set_data_word(VIEW_PIXEL_WIDTH, ORIGINAL_VIEW_PIXEL_WIDTH);
    set_data_word(VIEW_PIXEL_HEIGHT, ORIGINAL_VIEW_PIXEL_HEIGHT);
    W.map_mode = 0;
}

/* Whether the window's size differs from the map mode's screen (the map is then laid out again). */
int wide_resized(void)
{
    if (!W.map_mode)
        return 0;
    int width, height;
    plat_screen_size(&width, &height);
    return width != W.width || height != W.height;
}

void wide_show(const Surface *surface, int x, int y, int to_x, int to_y, int width, int height)
{
    int32_t stride;
    int origin_x, origin_y;
    uint8_t *pixels = host_surface_pixels(surface->offset, &stride, &origin_x, &origin_y);
    if (!pixels)
        return;
    /* within the surface and the display */
    if (x < 0) width += x, to_x -= x, x = 0;
    if (y < 0) height += y, to_y -= y, y = 0;
    to_x += origin_x;
    to_y += origin_y;
    if (to_x < 0) width += to_x, x -= to_x, to_x = 0;
    if (to_y < 0) height += to_y, y -= to_y, to_y = 0;
    if (x + width > surface->width) width = surface->width - x;
    if (y + height > surface->height) height = surface->height - y;
    if (to_x + width > W.width) width = W.width - to_x;
    if (to_y + height > W.height) height = W.height - to_y;
    if (width <= 0 || height <= 0)
        return;
    Surface display = {.height = (int16_t)W.height, .width = (int16_t)W.width, .offset = HANDLE_DISPLAY,
                       .segment = HOST_SEGMENT, .host = W.display, .stride = W.width};
    Surface from = *surface;
    from.host = pixels;
    from.stride = stride;
    render_copy(&display, (int16_t)to_x, (int16_t)to_y, &from, (int16_t)x, (int16_t)y, (uint16_t)width,
                (uint16_t)height);
    if (W.dirty_top > W.dirty_bottom) {
        W.dirty_top = to_y;
        W.dirty_bottom = to_y + height - 1;
    } else {
        if (to_y < W.dirty_top)
            W.dirty_top = to_y;
        if (to_y + height - 1 > W.dirty_bottom)
            W.dirty_bottom = to_y + height - 1;
    }
}

/* video_present (src/dos/bios.c): the display, in the map mode, and the rows changed since the
 * last call (top > bottom: none). */
int wide_display(const uint8_t **pixels, int *width, int *height, int *dirty_top, int *dirty_bottom)
{
    if (!W.map_mode)
        return 0;
    *pixels = W.display;
    *width = W.width;
    *height = W.height;
    *dirty_top = W.dirty_top;
    *dirty_bottom = W.dirty_bottom;
    W.dirty_top = W.height;
    W.dirty_bottom = -1;
    return 1;
}

/* A view of the screen and background surfaces (width x height from the origin) for code drawing
 * at the 320x200 screen's places; with `mouse` 1 the mouse position is given in its coordinates,
 * -1 in the screen's, 0 as outside it. */
static void wide_view_begin(int origin_x, int origin_y, int width, int height, int mouse)
{
    if (!W.map_mode || W.view_depth == 8)
        return;
    int depth = W.view_depth++;
    read_record(SCREEN_SURFACE, W.views[depth].saved[0]);
    read_record(BACKGROUND_SURFACE, W.views[depth].saved[1]);
    W.views[depth].origin_x = origin_x;
    W.views[depth].origin_y = origin_y;
    W.views[depth].mouse = mouse;
    write_host_record(SCREEN_SURFACE, width, height, (uint16_t)(HANDLE_VIEWS + 0x10 * depth));
    write_host_record(BACKGROUND_SURFACE, width, height, (uint16_t)(HANDLE_VIEWS + 0x10 * depth + 8));
}

static void wide_view_end(void)
{
    if (!W.map_mode || W.view_depth == 0)
        return;
    int depth = --W.view_depth;
    write_record(SCREEN_SURFACE, W.views[depth].saved[0]);
    write_record(BACKGROUND_SURFACE, W.views[depth].saved[1]);
}

/* The status panel: x 240 of the view is the panel's left. */
void wide_panel_begin(void) { wide_view_begin(wide_panel_shift(), 0, 320, W.height, 0); }
void wide_panel_end(void) { wide_view_end(); }

/* The whole screen again, within a view (the map screen redrawn while a message is shown):
 * nothing to do outside one. */
int wide_whole_screen_begin(void)
{
    if (!W.map_mode || !W.view_depth)
        return 0;
    wide_view_begin(0, 0, W.width, W.height, -1);
    return 1;
}

void wide_whole_screen_end(int begun)
{
    if (begun)
        wide_view_end();
}

/* src/dos/bios.c: in a view for the mouse, the mouse is given in its coordinates (clamped to it). */
int wide_mouse_origin(int *x, int *y, int *width, int *height)
{
    for (int depth = W.view_depth - 1; W.map_mode && depth >= 0; depth--)
        if (W.views[depth].mouse < 0)
            return 0;
        else if (W.views[depth].mouse) {
            *x = W.views[depth].origin_x;
            *y = W.views[depth].origin_y;
            *width = 320;
            *height = 200;
            return 1;
        }
    return 0;
}

/* ---- the switch points and the screen's parts placed on the real size ----
 * These replacements run the original's behaviour in C (the *_body functions, with the stack as
 * at their entry: they read their arguments in the call's frame, which c_NAME makes as the
 * original's call did): outside the map mode they do just what it does. Those that wait for the
 * player (a message, a woodcut) or for the display (a dissolve) are not checked against the
 * original (lift.h). */
static void extend_panel_background(void);

/* Tiles the background pattern (as behind the panel) over a rectangle of the (whole) screen
 * surface, from the pattern's origin at (origin_x, 0). */
static void fill_with_pattern(int x, int y, int width, int height, int origin_x)
{
    uint16_t pattern = data_word(BACKGROUND_PATTERN);
    uint16_t screen[4] = {(uint16_t)W.height, (uint16_t)W.width, HANDLE_SCREEN, HOST_SEGMENT};
    if (width <= 0 || height <= 0)
        return;
    if (!pattern) {
        c_fill_rectangle(x, y, width, 0, height, surface_words(screen[0], screen[1], screen[2], screen[3]));
        return;
    }
    c_surface_blit_tiled(surface_words(screen[0], screen[1], screen[2], screen[3]), surface_record(DS, pattern), x, y, width, height, origin_x, 0);
}

/* The map mode's whole screen or background surface, as a render target. */
static Surface whole_screen(uint16_t handle)
{
    Surface surface = {.height = (int16_t)W.height, .width = (int16_t)W.width, .offset = handle,
                       .segment = HOST_SEGMENT, .host = handle == HANDLE_SCREEN ? W.screen : W.background,
                       .stride = W.width};
    return surface;
}

/* The map screen's full redraw: the map mode starts (or the screen takes the window's new size). */
NATIVE_FAR void screen_redraw_all_native(void)
{
    uint64_t profile = plat_profile_start();
    wide_enter_map_mode();
    int whole = wide_whole_screen_begin();     /* (redrawn under a message: the whole screen) */
    if (W.map_mode && !whole) {
        Surface screen = whole_screen(HANDLE_SCREEN), background = whole_screen(HANDLE_BACKGROUND);
        render_fill(&screen, 0, 0, (int16_t)W.width, (int16_t)W.height, 0);
        render_fill(&background, 0, 0, (int16_t)W.width, (int16_t)W.height, 0);
    }
    screen_redraw_all_body();
    wide_whole_screen_end(whole);
    plat_profile_stop("screen_redraw_all", profile);
}

/* A picture loaded into the screen or background surface: the map mode ends (the original reads
 * the file into the surface's pixels). The surface is passed by value (arguments 1 to 4: changed
 * in place in the call's frame, where the body reads them). */
static void picture_into_game_surface(void)
{
    if (!W.map_mode || arg_far(4) != HOST_SEGMENT)
        return;
    uint16_t handle = arg_far(3);
    wide_leave_map_mode();
    uint16_t record = handle == HANDLE_BACKGROUND || (handle >= HANDLE_VIEWS && (handle & 8)) ? BACKGROUND_SURFACE
                                                                                       : SCREEN_SURFACE;
    for (int i = 0; i < 4; i++)
        set_arg_far(1 + i, surface_word(record, i));
}

/* The picture's name (e.g. LOADGAME for "LOADGAME.PIK") to the platform: the side art of a
 * 320x200 screen in a wider window is looked for under it (custom/sidebar/NAME.png). */
static void note_screen_name(void)
{
    char name[64];
    uint16_t at = arg_far(0);
    int n = 0, start = 0, end = -1;
    for (; n < (int)sizeof name - 1; n++) {
        uint8_t c = data_byte((uint16_t)(at + n));
        if (!c)
            break;
        if (c == '\\' || c == '/' || c == ':')
            start = n + 1, end = -1;
        else if (c == '.')
            end = n;
        name[n] = (char)(c >= 'a' && c <= 'z' ? c - 32 : c);
    }
    name[end >= start ? end : n] = 0;
    plat_set_screen_name(name + start);
}

NATIVE_FAR uint16_t picture_load_native(uint16_t name, Surface surface, uint16_t at_bottom, FarPointer palette)
{
    note_screen_name();
    picture_into_game_surface();
    picture_load_body();
    return AX;
}

NATIVE_FAR uint16_t picture_load_into_surface_native(uint16_t name, Surface surface, uint16_t at_bottom)
{
    note_screen_name();
    picture_into_game_surface();
    picture_load_into_surface_body();
    return AX;
}

/* The status panel (overlay 09) is drawn at x 240 to 319 of the 320x200 screen: in the map mode
 * on views of the screen and background surfaces that put it against the right edge. */
NATIVE_FAR void status_panel_draw_native(uint16_t show, uint16_t other_nation)
{
    wide_panel_begin();
    status_panel_draw_body();
    wide_panel_end();
    if (W.map_mode && !W.view_depth) {
        extend_panel_background();
        if (show)
            wide_show(&(Surface){.height = (int16_t)W.height, .width = (int16_t)W.width, .offset = HANDLE_SCREEN,
                                 .segment = HOST_SEGMENT},
                      wide_view_pixel_width(), 200, wide_view_pixel_width(), 200, W.width - wide_view_pixel_width(),
                      W.height - 200);
    }
}

NATIVE_FAR void status_panel_show_native(void)
{
    wide_panel_begin();
    status_panel_show_body();
    wide_panel_end();
}

NATIVE_FAR void status_panel_draw_terrain_line_native(uint16_t terrain, uint16_t x_at, uint16_t y_at)
{
    wide_panel_begin();
    status_panel_draw_terrain_line_body();
    wide_panel_end();
}

NATIVE_FAR void status_panel_draw_feature_line_native(uint16_t name, uint16_t x_at, uint16_t y_at)
{
    wide_panel_begin();
    status_panel_draw_feature_line_body();
    wide_panel_end();
}

NATIVE_FAR void status_panel_draw_end_of_turn_native(uint16_t show)
{
    wide_panel_begin();
    status_panel_draw_end_of_turn_body();
    wide_panel_end();
}

/* (`x` is moved past each icon in place, in the call's frame.) */
NATIVE_FAR void status_panel_draw_cargo_native(int16_t unit, uint16_t x, uint16_t y)
{
    wide_panel_begin();
    status_panel_draw_cargo_body();
    wide_panel_end();
}

/* Its background: below the 320x200 screen's bottom and right of the panel (the view's width
 * being whole tiles, up to 15 pixels), the pattern goes on. (status_panel_draw draws the
 * background through status_panel_draw_background's far entry too, then extends it itself.) */
static void extend_panel_background(void)
{
    if (!W.map_mode)
        return;
    uint16_t ax = AX, bx = BX, cx = CX, dx = DX;
    int left = wide_view_pixel_width();     /* the panel's separating line */
    int right = left + PANEL_WIDTH;
    fill_with_pattern(left + 1, 200, PANEL_WIDTH - 1, W.height - 200, wide_panel_shift());
    fill_with_pattern(right, VIEW_SCREEN_TOP, W.width - right, W.height - VIEW_SCREEN_TOP, wide_panel_shift());
    Surface screen = whole_screen(HANDLE_SCREEN);
    for (int y = 200; y < W.height; y++)
        render_copy(&screen, (int16_t)left, (int16_t)y, &screen, (int16_t)left, 199, 1, 1);
    AX = ax, BX = bx, CX = cx, DX = dx;
}

NATIVE_FAR void status_panel_draw_background_native(void)
{
    wide_panel_begin();
    status_panel_draw_background_body();
    wide_panel_end();
    extend_panel_background();
}

/* The menu bar (320 wide): across the screen, its last column repeated. */
/* (Leaves AX as the body left it.) */
NATIVE_FAR void form_draw_bar_native(FarPointer form, FarPointer highlighted, uint16_t show)
{
    form_draw_bar_body();
    if (W.map_mode && !W.view_depth) {
        uint16_t result = AX;
        Surface screen = whole_screen(HANDLE_SCREEN);
        for (int y = 0; y < MENU_BAR_HEIGHT; y++)
            for (int x = 320; x < W.width; x++)
                render_copy(&screen, (int16_t)x, (int16_t)y, &screen, 319, (int16_t)y, 1, 1);
        if (show)
            wide_show(&(Surface){.height = (int16_t)W.height, .width = (int16_t)W.width, .offset = HANDLE_SCREEN,
                                 .segment = HOST_SEGMENT},
                      320, 0, 320, 0, W.width - 320, MENU_BAR_HEIGHT);
        AX = result;
    }
}

/* ---- input ---- */

/* Where the mouse is on the map screen: 1 the map view, 2 the minimap, 3 the status panel, else 0. */
NATIVE_FAR uint16_t mouse_screen_area_native(void)
{
    int16_t x = (int16_t)data_word(MOUSE_X), y = (int16_t)data_word(MOUSE_Y);
    int16_t shift = (int16_t)wide_panel_shift();
    uint16_t area = 0;
    if (x >= 0 && y > 7 && x < (int16_t)data_word(VIEW_PIXEL_WIDTH) &&
        y < (int16_t)(data_word(VIEW_PIXEL_HEIGHT) + VIEW_SCREEN_TOP))
        area = 1;
    if (x > 0xfb + shift && y > 8 && x < 0x134 + shift && y < 0x30)
        area = 2;
    if (c_mouse_in_rectangle((uint16_t)(0xf1 + shift), 0x32, 0x4f, (uint16_t)(W.map_mode ? W.height - 0x32 : 0x96)))
        area = 3;
    return area;
}

/* A click on the minimap (when the button is released) centres the view on the tile. */
NATIVE_FAR void minimap_handle_click_native(void)
{
    if (data_word(MOUSE_RELEASED)) {
        int16_t y = (int16_t)(data_word(MOUSE_Y) - 9 + data_word(MINIMAP_TOP));
        int16_t x = (int16_t)c_clamp((uint16_t)(data_word(MOUSE_X) - 0xfc - wide_panel_shift() + data_word(MINIMAP_LEFT)), 1, (uint16_t)(data_word(MAP_WIDTH) - 2));
        y = (int16_t)c_clamp(y, 1, (uint16_t)(data_word(MAP_HEIGHT) - 2));
        if (x != (int16_t)data_word(VIEW_CENTRE_X) || y != (int16_t)data_word(VIEW_CENTRE_Y))
            c_map_view_centre_on(x, y, 1);
    }
}

/* ---- messages ---- */

/* A message box (overlay 23) is laid out on the 320x200 screen, centred when asked for no place
 * (-1, at +0x0c and +0x0e of its record): in the map mode it is then run on a 320x200 view centred
 * on the real screen (on the axes asked so), the mouse given in the view's coordinates. */
enum { MESSAGE_ASKED_X = 0x0c, MESSAGE_ASKED_Y = 0x0e };

/* (Leaves DX as the body left it.) */
NATIVE_FAR_UNCHECKED_POPPING() uint16_t message_run_native(FarPointer message)
{
    int centred_x = (int16_t)RW(message.segment, (uint16_t)(message.offset + MESSAGE_ASKED_X)) == -1;
    int centred_y = (int16_t)RW(message.segment, (uint16_t)(message.offset + MESSAGE_ASKED_Y)) == -1;
    int view = W.map_mode && (centred_x || centred_y);
    if (view)
        wide_view_begin(centred_x ? (W.width - 320) / 2 : 0, centred_y ? (W.height - 200) / 2 : 0, 320, 200, 1);
    message_run_body();
    uint16_t choice = AX;
    if (view) {
        uint16_t dx = DX;
        wide_view_end();
        DX = dx;
    }
    return choice;
}

/* ---- the window resized ---- */

int wide_redraw_if_resized(void)
{
    if (!wide_resized() || W.view_depth)
        return 0;
    uint16_t ax = AX, bx = BX, cx = CX, dx = DX;
    c_screen_redraw_all();
    AX = ax, BX = bx, CX = cx, DX = dx;
    return 1;
}

/* The map cursor's blink (view mode, or no unit to move): a resize is handled there too. */
NATIVE_FAR void map_cursor_blink_native(void)
{
    if (wide_redraw_if_resized())
        return;
    if (zoom_is_fine())     /* (the cursor's sprite reduced to the tile size) */
        zoom_cursor_blink();
    else
        map_cursor_blink_body();
}

/* Shows a 320x200 picture (64000 bytes) on the VGA's memory a pixel at a time in a scattered
 * order (a dissolve). In the map mode, from a host surface: shown at once. */
NATIVE_FAR_UNCHECKED void screen_dissolve_native(FarPointer from, FarPointer to, uint16_t speed)
{
    if (W.map_mode && from.segment == HOST_SEGMENT) {
        Surface surface = {.height = (int16_t)W.height, .width = (int16_t)W.width, .offset = from.offset,
                           .segment = HOST_SEGMENT};
        wide_show(&surface, 0, 0, 0, 0, W.width, W.height);
        return;
    }
    screen_dissolve_body();
}

/* ---- the mouse pointer ----
 * The game draws its mouse pointer itself on the VGA's memory (res_0a58): in the map mode it is
 * drawn on the display as it is presented, from the same picture (16x16 at DS:06d4, the hot spot
 * at DS:262c), while the game has it shown (MOUSE_POINTER_LEVEL 0). */
enum {
    POINTER_PIXELS = 0x6d4,
    POINTER_SIZE = 16,
    POINTER_HOT_X = 0x262c,
    POINTER_HOT_Y = 0x262e,
    POINTER_TRANSPARENT = 0xff,
};

void wide_draw_pointer(uint8_t *frame, int width, int height, int x, int y, int *top, int *bottom)
{
    *top = 0;
    *bottom = -1;
    if (!game_ds || (int8_t)RB(game_ds, MOUSE_POINTER_LEVEL) < 0 || !plat_pointer_in_window())
        return;     /* (hidden, or the mouse outside the window) */
    x -= (int16_t)RW(game_ds, POINTER_HOT_X);
    y -= (int16_t)RW(game_ds, POINTER_HOT_Y);
    *top = y < 0 ? 0 : y;
    *bottom = y + POINTER_SIZE - 1 >= height ? height - 1 : y + POINTER_SIZE - 1;
    /* (the pointer's image as the renderer drew it) */
    const uint8_t *image = render_pixels_of(&mem[LIN(game_ds, POINTER_PIXELS)]);
    for (int row = 0; row < POINTER_SIZE; row++)
        for (int column = 0; column < POINTER_SIZE; column++) {
            uint8_t colour = image[row * POINTER_SIZE + column];
            int px = x + column, py = y + row;
            if (colour != POINTER_TRANSPARENT && px >= 0 && py >= 0 && px < width && py < height)
                frame[(size_t)py * width + px] = colour;
        }
}

const uint8_t *wide_pointer_image(int x, int y, int *left, int *top)
{
    if (!game_ds || (int8_t)RB(game_ds, MOUSE_POINTER_LEVEL) < 0 || !plat_pointer_in_window())
        return NULL;
    *left = x - (int16_t)RW(game_ds, POINTER_HOT_X);
    *top = y - (int16_t)RW(game_ds, POINTER_HOT_Y);
    return &mem[LIN(game_ds, POINTER_PIXELS)];
}

/* ---- full-screen pictures shown over the map ----
 * A woodcut (the game's "firsts") is a 320x200 picture drawn on the screen surface: the map mode
 * ends for it (it is shown centred, as the other screens), and the map screen's full redraw that
 * follows starts it again. */
NATIVE_FAR_UNCHECKED uint16_t woodcut_show_native(uint16_t event)
{
    wide_leave_map_mode();
    woodcut_show_body();
    return AX;
}
