/* The Colonizopedia (overlay 22): its list of entries, the index and the browsing.
 *
 * The entries (216 at most) are three far arrays allocated while it runs: a name (a string table
 * index), a kind (0 goods, 1 unit, 2 terrain, 3 job, 4 building, 5 founding father, 6 others) and
 * which of its kind. pedia_browse fills them with a category (7: all), sorts them by name and shows
 * the index: 3 columns of 24 names from the column PEDIA_FIRST_COLUMN (x 5, 105, 205; y 25, 7 pixels
 * apart), "(More)" at the top left when there are more than 72, "(Exit)" at the top right. The
 * keys (the arrows, the keypad's digits, Tab) move the selection, Return or a click opens the
 * entry's page; Escape or (Exit) leaves. pedia_browse waits for the player: not checked. */
#include "pedia.h"

enum {
    PEDIA_MAXIMUM_ENTRIES = 0xd8,
    PEDIA_ROWS = 24,
    PEDIA_COLUMNS = 3,
    PEDIA_MORE = -2,        /* pedia_entry_at_mouse: the mouse on "(More)", on "(Exit)" */
    PEDIA_EXIT = -3,
};

/* ---- the entries ---- */

static void free_if_set(uint16_t pointer)
{
    FarPointer block = data_far_pointer(pointer);
    if (!far_pointer_is_null(block))
        call_far_function_popping(memory_free, 2, block.offset, block.segment);
}

LIFTED_FAR(pedia_free_entries) /* void (void) */
{
    free_if_set(PEDIA_ENTRY_SUBTYPES);
    free_if_set(PEDIA_ENTRY_KINDS);
    free_if_set(PEDIA_ENTRY_NAMES);
    for (int i = 0; i < 6; i++)
        set_data_word((uint16_t)(PEDIA_ENTRY_NAMES + 2 * i), 0);
    AX = 0;
}

static uint16_t allocate(uint16_t pointer, uint16_t size)
{
    AX = size;
    DX = 0;
    call_far_function(memory_allocate, 0);
    set_data_word(pointer, AX);
    set_data_word((uint16_t)(pointer + 2), DX);
    return AX | DX;
}

/* Returns 0 when the three arrays could be allocated (the count set to 0); otherwise frees what
 * was. */
LIFTED_FAR(pedia_allocate_entries) /* int (void) */
{
    pedia_frame_enter(2);
    uint16_t failed = 1;
    if (allocate(PEDIA_ENTRY_NAMES, 2 * PEDIA_MAXIMUM_ENTRIES) && allocate(PEDIA_ENTRY_KINDS, PEDIA_MAXIMUM_ENTRIES) &&
        allocate(PEDIA_ENTRY_SUBTYPES, PEDIA_MAXIMUM_ENTRIES)) {
        set_data_word(PEDIA_ENTRY_COUNT, 0);
        failed = 0;
    }
    if (failed)
        call_far_function(pedia_free_entries, 0);
    AX = failed;
    pedia_frame_leave();
}

LIFTED_FAR(pedia_add_entry) /* void (int name, char kind, char subtype) */
{
    uint16_t count = pedia_count();
    if ((int16_t)count < PEDIA_MAXIMUM_ENTRIES) {
        set_far_word(data_far_pointer(PEDIA_ENTRY_NAMES), (uint16_t)(2 * count), arg_far(0));
        set_far_byte(data_far_pointer(PEDIA_ENTRY_KINDS), count, (uint8_t)arg_far(1));
        set_far_byte(data_far_pointer(PEDIA_ENTRY_SUBTYPES), count, (uint8_t)arg_far(2));
        set_data_word(PEDIA_ENTRY_COUNT, (uint16_t)(count + 1));
    }
    return_nothing();
}

static void swap_entries(int16_t a, int16_t b)
{
    FarPointer names = data_far_pointer(PEDIA_ENTRY_NAMES), kinds = data_far_pointer(PEDIA_ENTRY_KINDS),
               subtypes = data_far_pointer(PEDIA_ENTRY_SUBTYPES);
    uint16_t name = far_word(names, (uint16_t)(2 * a));
    uint8_t kind = far_byte(kinds, (uint16_t)a), subtype = far_byte(subtypes, (uint16_t)a);
    set_far_word(names, (uint16_t)(2 * a), far_word(names, (uint16_t)(2 * b)));
    set_far_byte(kinds, (uint16_t)a, far_byte(kinds, (uint16_t)b));
    set_far_byte(subtypes, (uint16_t)a, far_byte(subtypes, (uint16_t)b));
    set_far_word(names, (uint16_t)(2 * b), name);
    set_far_byte(kinds, (uint16_t)b, kind);
    set_far_byte(subtypes, (uint16_t)b, subtype);
}

LIFTED_FAR(pedia_swap_entries) /* void (int a, int b) */
{
    swap_entries((int16_t)arg_far(0), (int16_t)arg_far(1));
    return_nothing();
}

/* By name, ignoring the case: neighbours swapped, going back one after a swap. */
LIFTED_FAR(pedia_sort_entries) /* void (void) */
{
    pedia_frame_enter(0x1c);
    PUSH(DI);
    PUSH(SI);
    int16_t start = 0, swapped;
    do {
        swapped = 0;
        for (int16_t i = start; !swapped && i < (int16_t)(pedia_count() - 1); i++) {
            call_far_function(string_table_entry_far, 1, pedia_entry_name_index((int16_t)(i + 1)));
            uint16_t next_offset = AX, next_segment = DX;
            call_far_function(string_table_entry_far, 1, pedia_entry_name_index(i));
            if ((int16_t)call_far_function(crt_far_stricmp, 4, AX, DX, next_offset, next_segment) > 0) {
                swapped = 1;
                start = (int16_t)(i - 1 < 0 ? 0 : i - 1);
                swap_entries(i, (int16_t)(i + 1));
            }
        }
    } while (swapped);
    return_nothing();
    pedia_frame_leave();
}

/* Where entry n is in the index: its x and y (near pointers), -1 when its column is not shown.
 * Returns the y. */
LIFTED_FAR(pedia_entry_position) /* int (int n, int *x, int *y) */
{
    int16_t n = (int16_t)arg_far(0);
    int16_t row = (int16_t)(n % PEDIA_ROWS), column = (int16_t)(n / PEDIA_ROWS - (int16_t)data_word(PEDIA_FIRST_COLUMN));
    int16_t y;
    if (column < 0 || column > 2) {
        y = -1;
        set_data_word(arg_far(1), 0xffff);
    } else {
        set_data_word(arg_far(1), (uint16_t)(column * 100 + 5));
        y = (int16_t)(row * 7 + 0x19);
    }
    set_data_word(arg_far(2), (uint16_t)y);
    AX = (uint16_t)y;
}

/* The entry under the mouse, PEDIA_MORE or PEDIA_EXIT on the top line (left or right half), or
 * -1. */
LIFTED_FAR(pedia_entry_at_mouse) /* int (void) */
{
    pedia_frame_enter(8);
    uint16_t x = (uint16_t)(BP - 2), y = (uint16_t)(BP - 4);
    int16_t found = -1;
    if ((int16_t)data_word(MOUSE_Y) <= 0xf)
        found = (int16_t)data_word(MOUSE_X) < 0xa0 ? PEDIA_MORE : PEDIA_EXIT;
    for (int16_t i = 0; found < 0 && i < (int16_t)pedia_count(); i++) {
        call_far_function(pedia_entry_position, 3, (uint16_t)i, x, y);
        if ((int16_t)RW(SS, x) >= 0 && call_far_function(mouse_in_rectangle, 4, RW(SS, x), RW(SS, y), 100, 7))
            found = i;
    }
    AX = (uint16_t)found;
    pedia_frame_leave();
}

/* The entry's name into the text (a forested terrain: with "Forest"). */
LIFTED_FAR(pedia_entry_name) /* void (int n, char *text) */
{
    pedia_frame_enter(4);
    PUSH(SI);
    int16_t n = (int16_t)RW(SS, (uint16_t)(BP + 6));
    uint16_t text = RW(SS, (uint16_t)(BP + 8));
    call_far_function(string_table_entry_far, 1, pedia_entry_name_index(n));
    call_far_function(crt_far_strcpy, 4, text, DS, AX, DX);
    if (pedia_entry_kind(n) == 2 && pedia_entry_subtype(n) >= 8 && pedia_entry_subtype(n) < 0x10) {
        text_call(text_append_space, text);
        text_table_string(text, data_word(OTHER_NAMES));
    }
    pedia_frame_leave();
}

/* The entries of a kind (left out: the terrain types 16 to 23, the expert teacher, the second and third
 * town halls, the capitol and its expansion). */
LIFTED_FAR(pedia_fill_category) /* void (int kind) */
{
    pedia_frame_enter(4);
    switch (RW(SS, (uint16_t)(BP + 6))) {
    case 0:
        for (int16_t i = 0; i < CARGO_COUNT; i++)
            call_far_function(pedia_add_entry, 3, data_word((uint16_t)(CARGO_NAMES + 2 * i)), 0, (uint16_t)i);
        break;
    case 1:
        for (int16_t i = 0; i < UNIT_TYPE_COUNT; i++)
            call_far_function(pedia_add_entry, 3, data_word((uint16_t)(UNIT_TYPES + i * UNIT_TYPE_SIZE)), 1, (uint16_t)i);
        break;
    case 2:
        for (int16_t i = 0; i < 0x1d; i++)
            if (i < 0x10 || i >= TERRAIN_ARCTIC)
                call_far_function(pedia_add_entry, 3, data_word((uint16_t)(TERRAIN_TYPES + i * 16)), 2, (uint16_t)i);
        break;
    case 3:
        for (int16_t i = 0; i < NO_SPECIALTY; i++)
            if (i != EXPERT_TEACHER)
                call_far_function(pedia_add_entry, 3, data_word((uint16_t)(JOBS + i * JOB_SIZE)), 3, (uint16_t)i);
        break;
    case 4:
        for (int16_t i = 0; i < BUILDING_COUNT; i++)
            if (i != CAPITOL && i != CAPITOL_EXPANSION && i != TOWN_HALL_2 && i != TOWN_HALL_3)
                call_far_function(pedia_add_entry, 3, data_word((uint16_t)(BUILDINGS + i * BUILDING_SIZE)), 4, (uint16_t)i);
        break;
    case 5:
        for (int16_t i = 0; i < 25; i++)
            call_far_function(pedia_add_entry, 3, data_word((uint16_t)(FATHERS + i * FATHER_SIZE)), 5, (uint16_t)i);
        break;
    case 6:
        for (int16_t i = 0; i < (int16_t)data_word(PEDIA_MISC_COUNT); i++)
            call_far_function(pedia_add_entry, 3, data_word((uint16_t)(PEDIA_MISC_NAMES + 2 * i)), 6, (uint16_t)i);
        break;
    }
    return_nothing();
    pedia_frame_leave();
}

/* ---- the index ---- */

static void restore_from_background(int16_t x, int16_t y, int16_t width, int16_t height)
{
    AX = (uint16_t)x;
    DX = (uint16_t)y;
    BX = (uint16_t)width;
    call_far_function_popping(surface_copy_rectangle, 9, (uint16_t)height, SURFACE_ARGS(SCREEN_SURFACE),
                              SURFACE_ARGS(BACKGROUND_SURFACE));
}

/* The shown columns, `selected` highlighted (an entry, PEDIA_MORE or PEDIA_EXIT); then the screen
 * shown if `show`. */
LIFTED_FAR(pedia_draw_index) /* void (int selected, int show) */
{
    pedia_frame_enter(0x62);
    int16_t selected = (int16_t)RW(SS, (uint16_t)(BP + 6));
    uint16_t text = (uint16_t)(BP - 0x50), px = (uint16_t)(BP - 0x52), py = (uint16_t)(BP - 0x56);
    restore_from_background(0, 0xf, 0x140, 0xb9);
    int16_t first = (int16_t)data_word(PEDIA_FIRST_COLUMN);
    for (int16_t i = (int16_t)(first * PEDIA_ROWS); i < (int16_t)pedia_count() &&
                                                   (int16_t)(((int16_t)data_word(PEDIA_FIRST_COLUMN) + 3) * PEDIA_ROWS) > i;
         i++) {
        call_far_function(pedia_entry_position, 3, (uint16_t)i, px, py);
        int16_t x = (int16_t)RW(SS, px), y = (int16_t)RW(SS, py);
        if (x < 0)
            continue;
        call_far_function(pedia_entry_name, 2, (uint16_t)i, text);
        FarPointer font = data_far_pointer(TINY_FONT);
        AX = 0;
        int16_t width = (int16_t)(call_far_function_popping(font_text_width, 4, text, SS, font.offset, font.segment) + 4);
        int16_t height = (int16_t)(tiny_font_height() + 1);
        restore_from_background(x, y, 100, height);
        if (selected == i) {
            AX = (uint16_t)x;
            DX = (uint16_t)y;
            BX = (uint16_t)width;
            call_far_function_popping(fill_rectangle, 6, data_byte(LAND_PANEL_PATTERN), (uint16_t)height,
                                      SURFACE_ARGS(SCREEN_SURFACE));
        }
        uint16_t colour = selected == i ? highlight_colour() : text_colour();
        AX = 0xffff;
        DX = BX = colour;
        call_far_function_popping(font_set_colors, 1, colour);
        font = data_far_pointer(TINY_FONT);
        AX = (uint16_t)(x + 2);
        DX = (uint16_t)(y + 1);
        BX = SCREEN_SURFACE;
        call_far_function_popping(font_draw_text, 5, 0, text, SS, font.offset, font.segment);
    }
    if ((int16_t)pedia_count() > PEDIA_ROWS * PEDIA_COLUMNS) {
        uint16_t colour = selected == PEDIA_MORE ? highlight_colour() : text_colour();
        call_far_function(string_table_entry_far, 1, data_word(LABEL_PEDIA_MORE));
        call_far_function(tiny_text_draw_colored, 5, AX, DX, 5, 5, colour);
    }
    uint16_t colour = selected == PEDIA_EXIT ? highlight_colour() : text_colour();
    call_far_function(string_table_entry_far, 1, data_word(LABEL_PEDIA_EXIT));
    call_far_function(tiny_text_draw_right_aligned, 5, AX, DX, 0x13b, 5, colour);
    if (RW(SS, (uint16_t)(BP + 8)))
        show_rectangle(0, 0, 0x140, 0xc8);
    pedia_frame_leave();
}

/* ---- browsing ---- */

static void show_entry(int16_t kind, uint16_t subtype)
{
    static const RecompFn pages[7] = {pedia_show_cargo, pedia_show_unit, pedia_show_terrain, pedia_show_job,
                                      pedia_show_building, pedia_show_father, pedia_show_misc};
    if (kind >= 0 && kind <= 6)
        call_far_function(pages[kind], 1, subtype);
}

/* The Colonizopedia of a kind (7: all of it), from the index to the pages and back until left. */
LIFTED_FAR_UNCHECKED(pedia_browse) /* void (int kind) */
{
    pedia_frame_enter(0x12);
    PUSH(SI);
    uint16_t kind = RW(SS, (uint16_t)(BP + 6));
    if (call_far_function(pedia_allocate_entries, 0) == 0) {
        if (kind == 7)
            for (int16_t i = 0; i < 7; i++)
                call_far_function(pedia_fill_category, 1, (uint16_t)i);
        else
            call_far_function(pedia_fill_category, 1, kind);
        while (pedia_count()) {
            int16_t selected = 0, pointed = 0, running, open, redraw;
            set_data_word(PEDIA_FIRST_COLUMN, 0);
            call_far_function(pedia_sort_entries, 0);
            call_far_function(screen_draw_wood_panel, 0);
            call_far_function(string_table_entry_far, 1, data_word(LABEL_PEDIA_TITLE));
            call_far_function(tiny_text_draw_centered, 6, AX, DX, 0, 0x140, 5, 0xf);
            running = 1;
            call_far_function(pedia_draw_index, 2, 0, 1);
            call_far_function(mouse_reset_events, 0);
            open = 1;
            do {
                redraw = 0;
                int16_t count = (int16_t)pedia_count();
                call_far_function(mouse_poll, 0);
                if (call_far_function(key_available, 0)) {
                    switch (call_far_function(key_read, 0)) {
                    case '4':
                    case 0x14b:     /* left */
                        selected = (int16_t)(selected - PEDIA_ROWS);
                        if (selected < 0)
                            while ((int16_t)(selected + PEDIA_ROWS) < (int16_t)pedia_count())
                                selected = (int16_t)(selected + PEDIA_ROWS);
                        redraw = 1;
                        break;
                    case '6':
                    case 0x14d:     /* right */
                    case '\t':
                        selected = (int16_t)(selected + PEDIA_ROWS);
                        if (selected > count)
                            while ((int16_t)(selected - PEDIA_ROWS) >= 0)
                                selected = (int16_t)(selected - PEDIA_ROWS);
                        redraw = 1;
                        break;
                    case '2':
                    case 0x150:     /* down */
                        selected = (int16_t)((int16_t)(selected + 1) % count);
                        redraw = 1;
                        break;
                    case '8':
                    case 0x148:     /* up */
                        if (--selected < 0)
                            selected = (int16_t)(pedia_count() - 1);
                        redraw = 1;
                        break;
                    case '\r':
                    case ' ':
                        running = 0;
                        break;
                    case 0x1b:
                        running = open = 0;
                        break;
                    }
                }
                /* the selection's column shown */
                while ((int16_t)((int16_t)data_word(PEDIA_FIRST_COLUMN) * PEDIA_ROWS) > selected) {
                    set_data_word(PEDIA_FIRST_COLUMN, (uint16_t)(data_word(PEDIA_FIRST_COLUMN) - 1));
                    redraw = 1;
                }
                while ((int16_t)(((int16_t)data_word(PEDIA_FIRST_COLUMN) + 3) * PEDIA_ROWS) <= selected) {
                    set_data_word(PEDIA_FIRST_COLUMN, (uint16_t)(data_word(PEDIA_FIRST_COLUMN) + 1));
                    redraw = 1;
                }
                if (data_word(MOUSE_ACTIVE)) {
                    int16_t at = (int16_t)call_far_function(pedia_entry_at_mouse, 0);
                    if (at != -1 && at != selected) {
                        pointed = at;
                        redraw = 1;
                    }
                    if (data_word(MOUSE_RELEASED)) {
                        if (at == PEDIA_MORE) {
                            if ((int16_t)pedia_count() > PEDIA_ROWS * PEDIA_COLUMNS) {
                                int16_t next = (int16_t)(data_word(PEDIA_FIRST_COLUMN) + 3);
                                set_data_word(PEDIA_FIRST_COLUMN,
                                              (int16_t)(next * PEDIA_ROWS) < (int16_t)pedia_count() ? (uint16_t)next : 0);
                                pointed = selected = (int16_t)((int16_t)data_word(PEDIA_FIRST_COLUMN) * PEDIA_ROWS);
                                redraw = 1;
                            }
                        } else {
                            running = 0;
                            if (at < 0)
                                open = 0;
                        }
                    }
                    if (pointed >= 0)
                        selected = pointed;
                } else {
                    pointed = selected;
                }
                if (redraw)
                    call_far_function(pedia_draw_index, 2, (uint16_t)pointed, 1);
                AX = 0;
                DX = (uint16_t)running;
                call_far_function(wait_for_next_tick, 0);
            } while (running);
            if (!open)
                break;
            show_entry(pedia_entry_kind(selected), pedia_entry_subtype(selected));
        }
    }
    call_far_function(pedia_free_entries, 0);
    pedia_frame_leave();
}
