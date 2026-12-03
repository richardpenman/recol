/* The map view's cursor, its centring and the status line's messages about units (segment
 * 0984): the cursor moved and the view recentred when it comes near the edge, the turn indicator
 * (the box at the bottom right of the screen), the top line (the status line or the menu bar). */
#include "frame.h"

/* A pixel of the colour at (x, y) on the surface record at AUX_SURFACE. */
NATIVE_FAR void aux_surface_plot_native(int16_t x, int16_t y, uint16_t colour)
{
    surface_fill_rectangle(AUX_SURFACE, x, y, 1, 1, (uint8_t)colour);
}

static void show_turn_indicator(void)
{
    c_screen_show_rectangle(TURN_INDICATOR_X, TURN_INDICATOR_Y, TURN_INDICATOR_X, 3, 5, TURN_INDICATOR_Y);
}

/* One of the turn indicator's five columns in the colour. */
NATIVE_FAR void turn_indicator_mark_native(uint16_t column, uint16_t colour)
{
    surface_fill_rectangle(SCREEN_SURFACE, (int16_t)(column + TURN_INDICATOR_X), TURN_INDICATOR_Y, 1, 3,
                           (uint8_t)colour);
    show_turn_indicator();
}

/* The whole turn indicator in the colour. */
NATIVE_FAR void turn_indicator_fill_native(uint16_t colour)
{
    surface_fill_rectangle(SCREEN_SURFACE, TURN_INDICATOR_X, TURN_INDICATOR_Y, 5, 3, (uint8_t)colour);
    show_turn_indicator();
}

/* The cursor to the tile, when it is on the map (not its edge). */
NATIVE_FAR void map_cursor_set_native(uint16_t x, uint16_t y)
{
    if (c_map_is_inner_tile(x, y)) {
        set_data_word(CURSOR_X, x);
        set_data_word(CURSOR_Y, y);
    }
}

/* The view centred on the tile (in view mode the cursor goes there too, blinking again from the
 * start with `restart_blink`), redrawn. */
NATIVE_FAR void map_view_centre_on_native(uint16_t x, uint16_t y, uint16_t restart)
{
    if (c_map_is_inner_tile(x, y)) {
        if (data_word(VIEW_MODE) == 1) {
            if (restart && data_word(CURSOR_SHOWN))
                c_map_cursor_blink();
            c_map_cursor_set(x, y);
            if (restart) {
                set_data_word(CURSOR_SHOWN, 0);
                c_map_cursor_blink();
            }
        }
        set_data_word(VIEW_CENTRE_X, x);
        set_data_word(VIEW_CENTRE_Y, y);
        call_far_function(map_view_redraw, 1, 1);
    }
}

/* Recentres the view on (x1, y1) when the rectangle of tiles comes within 2 of the view's edge (an
 * edge that is not the map's); returns whether it did. */
NATIVE_FAR uint16_t map_view_redraw_area_native(int16_t x1, int16_t y1, int16_t x2, int16_t y2, uint16_t restart_blink)
{
    enum { RECENTRE = 2, RIGHT = 8, TOP = 6, BOTTOM = 0xa };
    frame_enter(0xa);
    int16_t left = x2 > x1 ? x1 : x2, right = x2 < x1 ? x1 : x2;
    int16_t top = y2 > y1 ? y1 : y2, bottom = y2 < y1 ? y1 : y2;
    set_local_word(RIGHT, right);
    set_local_word(TOP, top);
    set_local_word(BOTTOM, bottom);
    int16_t view_left = (int16_t)data_word(VIEW_LEFT), view_top = (int16_t)data_word(VIEW_TOP);
    int16_t view_right = (int16_t)data_word(VIEW_RIGHT), view_bottom = (int16_t)data_word(VIEW_BOTTOM);
    int recentre = (left < view_left + 2 && view_left > 1) || (view_top + 2 > top && view_top > 1) ||
                   (view_right - 2 < right && map_width() - 2 > view_right) ||
                   (view_bottom - 2 < bottom && map_height() - 2 > view_bottom);
    set_local_word(RECENTRE, recentre);
    if (recentre)
        c_map_view_centre_on(U16(x1), U16(y1), restart_blink);
    frame_leave();
    return (uint16_t)recentre;
}

NATIVE_FAR uint16_t map_view_redraw_tile_native(int16_t x, int16_t y)
{
    return c_map_view_redraw_area(x, y, x, y, 0);
}

/* The cursor one tile in the direction (when that stays on the map), the view recentred if need
 * be, and the blinking restarted. */
NATIVE_FAR void map_cursor_move_native(uint16_t direction)
{
    int16_t x = (int16_t)data_word(CURSOR_X), y = (int16_t)data_word(CURSOR_Y);
    int16_t to_x = (int16_t)(x + (int8_t)data_byte((uint16_t)(DIRECTION_DX + direction)));
    int16_t to_y = (int16_t)(y + (int8_t)data_byte((uint16_t)(DIRECTION_DY + direction)));
    if (c_map_is_inner_tile(to_x, to_y)) {
        c_map_view_redraw_area(x, y, x, y, 1);
        c_map_cursor_set(U16(to_x), U16(to_y));
        c_map_cursor_blink();
    }
}

/* ---- the status line about units ---- */

/* The status line's functions below are checked when none is shown (status_show and status_hide
 * wait for the one shown). */
int status_not_visible_checked(void) { return !data_byte(STATUS_VISIBLE); }

/* As status_show_now. Checked when no status line is shown (status_show waits for it). */
int status_show_and_draw_checked(void) { return !data_byte(STATUS_VISIBLE) || data_word(MOUSE_PREVIOUS_BUTTONS); }
NATIVE_FAR_CHECKED_WHEN(status_show_and_draw_checked) void status_show_and_draw_native(uint16_t kind, int32_t duration)
{
    c_status_show(kind, duration);
    c_status_draw(1, far_pointer(0, 0));
}

/* Appends LABELS.TXT's word. */
NATIVE_FAR FarPointer status_append_label_native(uint16_t label)
{
    return c_status_append_table_string(data_word((uint16_t)(LABEL_WORDS + 2 * label)));
}

/* A status line of one LABELS.TXT word (for 120 ticks). */
NATIVE_FAR_CHECKED_WHEN(status_not_visible_checked) void status_show_label_native(uint16_t label, uint16_t kind)
{
    c_status_hide(1);
    c_status_append_label(label);
    c_status_show_and_draw(kind, 0x78);
}

/* The top line of the screen again: the status line if one is shown, else the menu bar (with its
 * black frame); with `show`, onto the screen. */
NATIVE_FAR void top_line_redraw_native(uint16_t show)
{
    if (status_visible()) {
        c_status_draw(0, far_pointer(0, 0));
    } else {
        surface_outline(SCREEN_SURFACE, -1, -1, 0x140, 7, 0);
        c_form_draw_bar(data_far_pointer(CURRENT_FORM), far_pointer(0, 0), 0);
    }
    if (show) {
        c_screen_show_rectangle(0, 0, 0, 7, 0x140, 0);
    }
}

/* "English Caravel sailing to London" and the like: the unit's nationality and type, a label, the
 * home port of the nation playing; for 120 ticks; the top line redrawn. */
static void status_show_unit(uint16_t unit, uint16_t label)
{
    c_status_hide(1);
    uint16_t record = (uint16_t)(UNITS + unit * UNIT_SIZE);
    c_status_append_table_string(data_word((uint16_t)(NATIONALITY_NAMES + 2 * (data_byte((uint16_t)(record + UNIT_NATION)) & 0xf))));
    c_status_append_table_string(data_word((uint16_t)(UNIT_TYPES + data_byte((uint16_t)(record + UNIT_TYPE)) * UNIT_TYPE_SIZE +
                                           UNIT_TYPE_NAME)));
    c_status_append_label(label);
    c_status_append_table_string(data_word((uint16_t)(HOME_PORT_NAMES + 2 * data_word(PLAYING_NATION))));
    c_status_show_and_draw(1, 0x78);
    c_top_line_redraw(1);
}

NATIVE_FAR_CHECKED_WHEN(status_not_visible_checked) void status_show_unit_sailing_native(uint16_t unit)
{
    status_show_unit(unit, LABEL_SAILING_TO);
}

NATIVE_FAR_CHECKED_WHEN(status_not_visible_checked) void status_show_unit_arriving_native(uint16_t unit)
{
    status_show_unit(unit, LABEL_ARRIVING_IN);
}

NATIVE_FAR_CHECKED_WHEN(status_not_visible_checked) void status_show_unit_inbound_native(uint16_t unit)
{
    status_show_unit(unit, LABEL_INBOUND_FROM);
}

/* ---- the map screen's full redraw and the cursor's blink (as the originals; widescreen.c lifts
 * them for the map mode and runs these) ---- */

/* The map screen drawn again: the status line's area (the top line, 320 x 7), the top line, the
 * map view, the status panel, all shown. */
void screen_redraw_all_body(void)
{
    c_status_set_area(0, 0, 0x140, 7);
    c_top_line_redraw(0);
    call_far_function(map_view_redraw, 1, 0);
    c_status_panel_draw(0, 0);
    c_screen_show_rectangle(0, 0, 0, 0xc8, 0x140, 0);
}

/* The cursor blinks: CURSOR_SHOWN turns over. Outside view mode the cursor follows the unit
 * moving (HEADER_UNIT_INDEX). "End of Turn" blinks with it; the cursor's tile on the minimap; on
 * the map, when the tile is in view, the tile again from the background, its units (or the unit
 * moving, shown or not), the cursor's sprite (view mode, shown: ICONS.SS 0x13 + VIEW_ZOOM). */
void map_cursor_blink_body(void)
{
    enum { CURSOR_SPRITE = 0x13 };
    set_data_word(CURSOR_SHOWN, data_word(CURSOR_SHOWN) == 0);
    if (!data_word(VIEW_MODE)) {
        uint16_t unit = (uint16_t)(UNITS + data_word(HEADER_UNIT_INDEX) * UNIT_SIZE);
        c_map_cursor_set(data_byte((uint16_t)(unit + UNIT_X)), data_byte((uint16_t)(unit + UNIT_Y)));
    }
    if (data_word(END_OF_TURN))
        c_status_panel_draw_end_of_turn(1);
    int16_t x = (int16_t)data_word(CURSOR_X), y = (int16_t)data_word(CURSOR_Y);
    if (c_map_is_inner_tile(x, y)) {
        uint16_t nation = data_word(REVEAL_MAP) ? 0xffff : data_word(VIEWING_NATION);
        call_far_function(minimap_redraw_area, 7, U16(x), U16(y), 1, 1, 1, nation, data_word(CURSOR_SHOWN));
    }
    int16_t left = (int16_t)data_word(VIEW_LEFT), top = (int16_t)data_word(VIEW_TOP);
    if (left > x || (int16_t)(data_word(VIEW_WIDTH) + left) <= x || top > y ||
        (int16_t)(top + data_word(VIEW_HEIGHT)) <= y)
        return;
    int16_t pixel_x = (int16_t)((x - left + data_word(VIEW_MARGIN_X)) * data_word(VIEW_TILE_PIXELS_COPY));
    int16_t pixel_y = (int16_t)((y - top + data_word(VIEW_MARGIN_Y)) * data_word(VIEW_TILE_PIXELS));
    c_surface_blit(pixel_x, pixel_y, pixel_x, data_word(VIEW_TILE_PIXELS), data_word(VIEW_TILE_PIXELS_COPY), pixel_y + VIEW_SCREEN_TOP, surface_record(DS, SCREEN_SURFACE), surface_record(DS, BACKGROUND_SURFACE));
    if (!data_word(VIEW_MODE))
        call_far_function(map_view_draw_selected_unit, 1, data_word(CURSOR_SHOWN) == 0);
    else
        call_far_function(map_view_draw_units, 4, U16(x), U16(y), 1, 1);
    if (data_word(VIEW_MODE) && data_word(CURSOR_SHOWN)) {
        c_sprite_draw((uint16_t)(data_word(VIEW_ZOOM) + CURSOR_SPRITE), pixel_x, SCREEN_SURFACE, pixel_y + VIEW_SCREEN_TOP, data_far_pointer(ICON_SPRITES));
    }
    c_screen_show_rectangle(pixel_x, pixel_y + VIEW_SCREEN_TOP, pixel_x, data_word(VIEW_TILE_PIXELS), data_word(VIEW_TILE_PIXELS_COPY), pixel_y + VIEW_SCREEN_TOP);
}
