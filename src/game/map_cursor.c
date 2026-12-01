/* The map view's cursor, its centring and the status line's messages about units (segment
 * 0984): the cursor moved and the view recentred when it comes near the edge, the turn indicator
 * (the box at the bottom right of the screen), the top line (the status line or the menu bar). */
#include "frame.h"

/* A pixel of the colour at (x, y) on the surface record at AUX_SURFACE. */
LIFTED_FAR(aux_surface_plot) /* void (int x, int y, int colour) */
{
    surface_fill_rectangle(AUX_SURFACE, (int16_t)arg_far(0), (int16_t)arg_far(1), 1, 1, (uint8_t)arg_far(2));
    result_none();
}

static void show_turn_indicator(void)
{
    AX = TURN_INDICATOR_X;
    DX = TURN_INDICATOR_Y;
    BX = AX;
    call_far_function_popping(screen_show_rectangle, 3, 3, 5, TURN_INDICATOR_Y);
}

/* One of the turn indicator's five columns in the colour. */
LIFTED_FAR(turn_indicator_mark) /* void (int column, int colour) */
{
    surface_fill_rectangle(SCREEN_SURFACE, (int16_t)(arg_far(0) + TURN_INDICATOR_X), TURN_INDICATOR_Y, 1, 3,
                           (uint8_t)arg_far(1));
    show_turn_indicator();
    result_none();
}

/* The whole turn indicator in the colour. */
LIFTED_FAR(turn_indicator_fill) /* void (int colour) */
{
    surface_fill_rectangle(SCREEN_SURFACE, TURN_INDICATOR_X, TURN_INDICATOR_Y, 5, 3, (uint8_t)arg_far(0));
    show_turn_indicator();
    result_none();
}

/* The cursor to the tile, when it is on the map (not its edge). */
LIFTED_FAR(map_cursor_set) /* void (int x, int y) */
{
    if (call_far_function(map_is_inner_tile, 2, arg_far(0), arg_far(1))) {
        set_data_word(CURSOR_X, arg_far(0));
        set_data_word(CURSOR_Y, arg_far(1));
    }
    result_none();
}

/* The view centred on the tile (in view mode the cursor goes there too, blinking again from the
 * start with `restart_blink`), redrawn. */
LIFTED_FAR(map_view_centre_on) /* void (int x, int y, int restart_blink) */
{
    uint16_t x = arg_far(0), y = arg_far(1), restart = arg_far(2);
    if (call_far_function(map_is_inner_tile, 2, x, y)) {
        if (data_word(VIEW_MODE) == 1) {
            if (restart && data_word(CURSOR_SHOWN))
                call_far_function(map_cursor_blink, 0);
            call_far_function(map_cursor_set, 2, x, y);
            if (restart) {
                set_data_word(CURSOR_SHOWN, 0);
                call_far_function(map_cursor_blink, 0);
            }
        }
        set_data_word(VIEW_CENTRE_X, x);
        set_data_word(VIEW_CENTRE_Y, y);
        call_far_function(map_view_redraw, 1, 1);
    }
    result_none();
}

/* Recentres the view on (x1, y1) when the rectangle of tiles comes within 2 of the view's edge (an
 * edge that is not the map's); returns whether it did. */
LIFTED_FAR(map_view_redraw_area) /* int (int x1, int y1, int x2, int y2, int restart_blink) */
{
    enum { RECENTRE = 2, RIGHT = 8, TOP = 6, BOTTOM = 0xa };
    frame_enter(0xa);
    int16_t x1 = frame_int(0), y1 = frame_int(1), x2 = frame_int(2), y2 = frame_int(3);
    int16_t left = x2 > x1 ? x1 : x2, right = x2 < x1 ? x1 : x2;
    int16_t top = y2 > y1 ? y1 : y2, bottom = y2 < y1 ? y1 : y2;
    slw(RIGHT, right);
    slw(TOP, top);
    slw(BOTTOM, bottom);
    int16_t view_left = (int16_t)data_word(VIEW_LEFT), view_top = (int16_t)data_word(VIEW_TOP);
    int16_t view_right = (int16_t)data_word(VIEW_RIGHT), view_bottom = (int16_t)data_word(VIEW_BOTTOM);
    int recentre = (left < view_left + 2 && view_left > 1) || (view_top + 2 > top && view_top > 1) ||
                   (view_right - 2 < right && map_width() - 2 > view_right) ||
                   (view_bottom - 2 < bottom && map_height() - 2 > view_bottom);
    slw(RECENTRE, recentre);
    if (recentre)
        call_far_function(map_view_centre_on, 3, U16(x1), U16(y1), frame_arg(4));
    frame_leave();
    result_word((uint16_t)recentre);
}

LIFTED_FAR(map_view_redraw_tile) /* int (int x, int y) */
{
    result_word(call_far_function(map_view_redraw_area, 5, arg_far(0), arg_far(1), arg_far(0), arg_far(1), 0));
}

/* The cursor one tile in the direction (when that stays on the map), the view recentred if need
 * be, and the blinking restarted. */
LIFTED_FAR(map_cursor_move) /* void (int direction) */
{
    uint16_t direction = arg_far(0);
    int16_t x = (int16_t)data_word(CURSOR_X), y = (int16_t)data_word(CURSOR_Y);
    int16_t to_x = (int16_t)(x + (int8_t)data_byte((uint16_t)(DIRECTION_DX + direction)));
    int16_t to_y = (int16_t)(y + (int8_t)data_byte((uint16_t)(DIRECTION_DY + direction)));
    if (call_far_function(map_is_inner_tile, 2, U16(to_x), U16(to_y))) {
        call_far_function(map_view_redraw_area, 5, U16(x), U16(y), U16(x), U16(y), 1);
        call_far_function(map_cursor_set, 2, U16(to_x), U16(to_y));
        call_far_function(map_cursor_blink, 0);
    }
    result_none();
}

/* ---- the status line about units ---- */

static int status_shown(void) { return data_byte(STATUS_VISIBLE) != 0; }

/* As status_show_now. Checked when no status line is shown (status_show waits for it). */
LIFTED_FAR_CHECKED_WHEN(status_show_and_draw, !data_byte(STATUS_VISIBLE) || data_word(MOUSE_PREVIOUS_BUTTONS))
/* void (int kind, long duration) */
{
    call_far_function(status_show, 3, arg_far(0), arg_far(1), arg_far(2));
    call_far_function(status_draw, 3, 1, 0, 0);
    result_none();
}

/* Appends LABELS.TXT's word. */
LIFTED_FAR(status_append_label) /* char far *(int label) */
{
    call_far_function(status_append_table_string, 1, data_word((uint16_t)(LABEL_WORDS + 2 * arg_far(0))));
    return_long((uint32_t)DX << 16 | AX);
}

/* A status line of one LABELS.TXT word (for 120 ticks). Checked when none is shown (status_hide
 * waits for the one shown). */
LIFTED_FAR_CHECKED_WHEN(status_show_label, !data_byte(STATUS_VISIBLE)) /* void (int label, int kind) */
{
    call_far_function(status_hide, 1, 1);
    call_far_function(status_append_label, 1, arg_far(0));
    call_far_function(status_show_and_draw, 3, arg_far(1), 0x78, 0);
    result_none();
}

/* The top line of the screen again: the status line if one is shown, else the menu bar (with its
 * black frame); with `show`, onto the screen. */
LIFTED_FAR(top_line_redraw) /* void (int show) */
{
    if (status_shown()) {
        call_far_function(status_draw, 3, 0, 0, 0);
    } else {
        surface_outline(SCREEN_SURFACE, -1, -1, 0x140, 7, 0);
        call_far_function(form_draw_bar, 5, data_word(CURRENT_FORM), data_word(CURRENT_FORM + 2), 0, 0, 0);
    }
    if (arg_far(0)) {
        AX = 0;
        DX = 0;
        BX = 0;
        call_far_function_popping(screen_show_rectangle, 3, 7, 0x140, 0);
    }
    result_none();
}

/* "English Caravel sailing to London" and the like: the unit's nationality and type, a label, the
 * home port of the nation playing; for 120 ticks; the top line redrawn. */
static void status_show_unit(uint16_t unit, uint16_t label)
{
    call_far_function(status_hide, 1, 1);
    uint16_t record = (uint16_t)(UNITS + unit * UNIT_SIZE);
    call_far_function(status_append_table_string, 1,
                      data_word((uint16_t)(NATIONALITY_NAMES + 2 * (data_byte((uint16_t)(record + UNIT_NATION)) & 0xf))));
    call_far_function(status_append_table_string, 1,
                      data_word((uint16_t)(UNIT_TYPES + data_byte((uint16_t)(record + UNIT_TYPE)) * UNIT_TYPE_SIZE +
                                           UNIT_TYPE_NAME)));
    call_far_function(status_append_label, 1, label);
    call_far_function(status_append_table_string, 1,
                      data_word((uint16_t)(HOME_PORT_NAMES + 2 * data_word(PLAYING_NATION))));
    call_far_function(status_show_and_draw, 3, 1, 0x78, 0);
    call_far_function(top_line_redraw, 1, 1);
    result_none();
}

LIFTED_FAR_CHECKED_WHEN(status_show_unit_sailing, !data_byte(STATUS_VISIBLE)) /* void (int unit) */
{
    status_show_unit(arg_far(0), LABEL_SAILING_TO);
}

LIFTED_FAR_CHECKED_WHEN(status_show_unit_arriving, !data_byte(STATUS_VISIBLE)) /* void (int unit) */
{
    status_show_unit(arg_far(0), LABEL_ARRIVING_IN);
}

LIFTED_FAR_CHECKED_WHEN(status_show_unit_inbound, !data_byte(STATUS_VISIBLE)) /* void (int unit) */
{
    status_show_unit(arg_far(0), LABEL_INBOUND_FROM);
}

/* ---- the map screen's full redraw and the cursor's blink (as the originals; widescreen.c lifts
 * them for the map mode and runs these) ---- */

/* The map screen drawn again: the status line's area (the top line, 320 x 7), the top line, the
 * map view, the status panel, all shown. */
void screen_redraw_all_body(void)
{
    call_far_function(status_set_area, 4, 0, 0, 0x140, 7);
    call_far_function(top_line_redraw, 1, 0);
    call_far_function(map_view_redraw, 1, 0);
    call_far_function(status_panel_draw, 2, 0, 0);
    AX = 0;
    DX = 0;
    BX = 0;
    call_far_function_popping(screen_show_rectangle, 3, 0xc8, 0x140, 0);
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
        call_far_function(map_cursor_set, 2, data_byte((uint16_t)(unit + UNIT_X)), data_byte((uint16_t)(unit + UNIT_Y)));
    }
    if (data_word(END_OF_TURN))
        call_far_function(status_panel_draw_end_of_turn, 1, 1);
    int16_t x = (int16_t)data_word(CURSOR_X), y = (int16_t)data_word(CURSOR_Y);
    if (call_far_function(map_is_inner_tile, 2, U16(x), U16(y))) {
        uint16_t nation = data_word(REVEAL_MAP) ? 0xffff : data_word(VIEWING_NATION);
        call_far_function(minimap_redraw_area, 7, U16(x), U16(y), 1, 1, 1, nation, data_word(CURSOR_SHOWN));
    }
    int16_t left = (int16_t)data_word(VIEW_LEFT), top = (int16_t)data_word(VIEW_TOP);
    if (left > x || (int16_t)(data_word(VIEW_WIDTH) + left) <= x || top > y ||
        (int16_t)(top + data_word(VIEW_HEIGHT)) <= y)
        return;
    int16_t pixel_x = (int16_t)((x - left + data_word(VIEW_MARGIN_X)) * data_word(VIEW_TILE_PIXELS_COPY));
    int16_t pixel_y = (int16_t)((y - top + data_word(VIEW_MARGIN_Y)) * data_word(VIEW_TILE_PIXELS));
    AX = BX = U16(pixel_x);
    DX = U16(pixel_y);
    call_far_function_popping(surface_blit, 11, data_word(VIEW_TILE_PIXELS), data_word(VIEW_TILE_PIXELS_COPY),
                              U16(pixel_y + VIEW_SCREEN_TOP), SURFACE_WORDS(SCREEN_SURFACE),
                              SURFACE_WORDS(BACKGROUND_SURFACE));
    if (!data_word(VIEW_MODE))
        call_far_function(map_view_draw_selected_unit, 1, data_word(CURSOR_SHOWN) == 0);
    else
        call_far_function(map_view_draw_units, 4, U16(x), U16(y), 1, 1);
    if (data_word(VIEW_MODE) && data_word(CURSOR_SHOWN)) {
        AX = (uint16_t)(data_word(VIEW_ZOOM) + CURSOR_SPRITE);
        DX = U16(pixel_x);
        BX = SCREEN_SURFACE;
        call_far_function_popping(sprite_draw, 3, U16(pixel_y + VIEW_SCREEN_TOP), data_word(ICON_SPRITES),
                                  data_word(ICON_SPRITES + 2));
    }
    AX = BX = U16(pixel_x);
    DX = U16(pixel_y + VIEW_SCREEN_TOP);
    call_far_function_popping(screen_show_rectangle, 3, data_word(VIEW_TILE_PIXELS), data_word(VIEW_TILE_PIXELS_COPY),
                              U16(pixel_y + VIEW_SCREEN_TOP));
}
