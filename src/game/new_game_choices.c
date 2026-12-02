/* The new game's choices (overlay 25): CUSTOMIZE NEW WORLD (the four world options, three
 * choices each), the difficulty level (five) and the European power (four). Each screen is a
 * picture (CUSTOMIZ.PIK, DIFFICUL.PIK, NATIONS.PIK) with a box per choice drawn over it: the
 * chosen one framed, with its name and description. The keys or the mouse move the choice; Enter
 * (or a click on "Click Here When Finished") ends it, Escape gives up (the result 1; 0 when chosen).
 *
 * The *_choose functions wait for the player: LIFTED_FAR_UNCHECKED. What they draw with is checked.
 * The locals whose addresses are passed on (the texts, the boxes' positions) are kept where the
 * originals keep them, in an emulated frame (reports.h). */
#include "reports.h"
#include "helpers.h"

enum {
    KEY_BACKSPACE = 8, KEY_TAB = 9, KEY_ENTER = 0x0d, KEY_ESCAPE = 0x1b, KEY_SPACE = 0x20,
    KEY_UP = 0x148, KEY_LEFT = 0x14b, KEY_RIGHT = 0x14d, KEY_DOWN = 0x150,
};

/* ---- helpers ---- */

static void set_world_option(int16_t option, int16_t choice) { set_data_word(U(WORLD_OPTIONS + 2 * option), U(choice)); }
static int16_t choice_cursor(void) { return (int16_t)data_word(CHOICE_CURSOR); }

/* The background picture's rectangle back on the screen surface (surface_copy_rectangle). */
static void copy_from_picture(int16_t x, int16_t y, int16_t width, int16_t height)
{
    AX = U(x);
    DX = U(y);
    BX = U(width);
    call_far_function_popping(surface_copy_rectangle, 9, U(height), SURFACE_ARGS(SCREEN_SURFACE),
                              SURFACE_ARGS(BACKGROUND_SURFACE));
}

/* A text drawn centred in the tiny font, its shadow (colour 0) one pixel to the right first. */
static void draw_shadowed(uint16_t text, int16_t x, int16_t width, int16_t y, uint16_t colour)
{
    CF(tiny_text_draw_centered, text, SS, U(x + 1), U(width), U(y), 0);
    CF(tiny_text_draw_centered, text, SS, U(x), U(width), U(y), colour);
}

/* A string table entry (far) drawn centred in the large font (colour 0xfe, shadow 0xfd). */
static void draw_large_label(uint16_t label, int16_t x, int16_t width, int16_t y)
{
    CF(string_table_entry_far, data_word(label));
    CF(large_text_draw_centered, AX, DX, U(x), U(width), U(y), 0xfe, 0xfd);
}

/* "(Click Here When Finished)" in the text local, drawn centred in the tiny font (colour 0xfe). */
static void draw_click_when_finished(uint16_t text, int16_t x, int16_t width, int16_t y)
{
    text_clear(text);
    CF(text_append_open_parenthesis, text);
    append_table_string(text, data_word(LABEL_CLICK_WHEN_FINISHED));
    CF(text_append_close_parenthesis, text);
    CF(tiny_text_draw_centered, text, SS, U(x), U(width), U(y), 0xfe);
}

/* The title of the difficulty and nation screens: two lines of the large font in the left box
 * (the first centred on title_y), the "(Click Here When Finished)" line below. */
static void draw_title_box(uint16_t first, uint16_t second, int16_t x, int16_t width, int16_t title_y,
                           int16_t click_y, uint16_t text)
{
    uint8_t height = far_byte(data_far_pointer(LARGE_FONT), 0);
    int16_t y = (int16_t)(title_y - (height >> 1));
    draw_large_label(first, x, width, y);
    draw_large_label(second, x, width, (int16_t)(y + height + 4));
    draw_click_when_finished(text, x, width, click_y);
}

/* A box's position (from a *_box_position function, into two locals). */
static void box_position(RecompFn position, int16_t index, int16_t choice, int with_choice, uint16_t x_local,
                         uint16_t y_local)
{
    if (with_choice)
        CF(position, U(index), U(choice), local_address(x_local), local_address(y_local));
    else
        CF(position, U(index), local_address(x_local), local_address(y_local));
}

/* The start of each choice screen: its picture (and palette, in the frame's PALETTE local) loaded
 * into the background surface; 0 when it was. */
static int load_choice_picture(uint16_t name, uint16_t palette)
{
    set_data_word(CHOICE_CURSOR, 0);
    return CF(picture_load, name, SURFACE_ARGS(BACKGROUND_SURFACE), 0, local_address(palette), SS) != 0;
}

/* The picture shown: the screen cleared, the palette set, the picture copied to the screen. */
static void show_choice_picture(uint16_t palette)
{
    AX = 0;
    CF0(screen_clear);
    call_far_function_popping(palette_set, 2, local_address(palette), SS);
    copy_from_picture(0, 0, 0x140, 0xc8);
    AX = DX = BX = 0;
    call_far_function_popping(screen_show_rectangle, 3, 0xc8, 0x140, 0);
}

/* The end of each: the screen cleared, the palette back to the standard one (A000:FC00). */
static void leave_choice_screen(void)
{
    CF0(screen_clear);
    call_far_function_popping(palette_set, 2, 0xfc00, 0xa000);
}

/* The mouse moved or a button is down (the boxes under it are chosen). */
static int mouse_busy(void) { return data_word(MOUSE_CHANGED) && data_word(MOUSE_ACTIVE); }

/* The wait for the clock's next tick at the end of each round (none on the last). */
static void next_round(uint16_t going)
{
    AX = 0;
    DX = going;
    CF0(wait_for_next_tick);
}

/* ---- CUSTOMIZE NEW WORLD ---- */

/* An option's box: options side by side (76 pixels apart), its three choices one under the other
 * (60 pixels apart, the third a pixel higher). */
LIFTED_FAR(world_options_box_position) /* void (int option, int choice, int *x, int *y) */
{
    int16_t option = (int16_t)arg_far(0), choice = (int16_t)arg_far(1);
    set_data_word(arg_far(2), U(option * 0x4c + 10));
    AX = U((choice > 1 ? -1 : 0) + choice * 0x3c + 0x10);
    set_data_word(arg_far(3), AX);
}

/* A choice's box (72 x 48) redrawn from the picture; the chosen one framed (yellow on the
 * cursor's option, green on the others) with the option's name and the choice's. */
LIFTED_FAR(world_options_draw_choice) /* void (int option, int choice) */
{
    enum { COLOUR = 0x58, Y = 0x56, X = 0x54, TEXT_Y = 0x52, TEXT = 0x50 };
    frame_enter(0x58);
    int16_t option = (int16_t)frame_arg(0), choice = (int16_t)frame_arg(1);
    box_position(world_options_box_position, option, choice, 1, X, Y);
    int16_t x = local_int(X), y = local_int(Y);
    copy_from_picture(x, y, 0x48, 0x30);
    set_local_byte(COLOUR, option == choice_cursor() ? 0x0e : 0x0a);
    if (world_option(option) == choice) {
        outline_rectangle(x, y, (int16_t)(x + 0x47), (int16_t)(y + 0x2f), local_byte(COLOUR));
        uint16_t text = local_address(TEXT);
        set_local_word(TEXT_Y, y + 0x17 - tiny_font_height());
        text_clear(text);
        append_table_string(text, data_word(U(WORLD_OPTION_NAMES + 2 * option)));
        CF(crt_strcat, text, WORLD_OPTION_COLON);
        draw_shadowed(text, x, 0x48, local_int(TEXT_Y), local_byte(COLOUR));
        set_local_word(TEXT_Y, y + 0x19);
        text_clear(text);
        append_table_string(text, data_word(U(WORLD_OPTION_CHOICE_NAMES + 2 * (option * 3 + choice))));
        draw_shadowed(text, x, 0x48, local_int(TEXT_Y), local_byte(COLOUR));
    }
    show_rectangle(x, y, 0x48, 0x30);
    frame_leave();
    return_nothing();
}

/* The title at the top, "(Click Here When Finished)" at the bottom, and every choice's box. */
LIFTED_FAR(world_options_draw_title) /* void (void) */
{
    enum { CHOICE = 0x54, OPTION = 0x52, TEXT = 0x50 };
    frame_enter(0x54);
    uint16_t text = local_address(TEXT);
    text_clear(text);
    append_table_string(text, data_word(LABEL_CUSTOMIZE_NEW_WORLD));
    CF(large_text_draw_centered, text, SS, 0, 0x140, 4, 0xfe, 0xfd);
    show_rectangle(0, 0, 0x140, 0x10);
    draw_click_when_finished(text, 0, 0x140, 0xbe);
    AX = 0;
    DX = 0xb7;
    BX = 0;
    call_far_function_popping(screen_show_rectangle, 3, 0x10, 0x140, 0xb7);
    for (set_local_word(OPTION, 0); local_int(OPTION) < 4; local_word_add(OPTION, 1))
        for (set_local_word(CHOICE, 0); local_int(CHOICE) < 3; local_word_add(CHOICE, 1))
            CF(world_options_draw_choice, local_word(OPTION), local_word(CHOICE));
    frame_leave();
    return_nothing();
}

/* The world options chosen: Left/Right (Backspace/Tab) move among the options, Up/Down (Space)
 * change the option's choice, a click picks a choice (and its option); Enter or a click at the
 * bottom ends it. Returns 0, or 1 when Escape was pressed or the picture is missing. */
LIFTED_FAR_UNCHECKED(world_options_choose) /* int (void) */
{
    enum { KEY = 0x312, PALETTE = 0x310, CHOICE = 0x10, Y = 0xe, OPTION = 0xc, X = 0xa,
           PREVIOUS_CURSOR = 8, GOING = 6, RESULT = 4, PREVIOUS = 2 };
    frame_enter(0x312);
    set_local_word(RESULT, 1);
    if (load_choice_picture(WORLD_OPTIONS_PICTURE, PALETTE))
        goto done;
    show_choice_picture(PALETTE);
    CF0(world_options_draw_title);
    CF0(mouse_reset_events);
    set_local_word(GOING, 1);
    do {
        AX = 0;
        CF0(mouse_poll);
        set_local_word(PREVIOUS, choice_cursor());
        if (CF0(key_available)) {
            set_local_word(KEY, CF0(key_read));
            int16_t key = local_int(KEY), step = 0, move = 0;
            switch (key) {
            case KEY_SPACE: case KEY_DOWN: step = 1; break;
            case KEY_UP: step = 2; break;
            case KEY_BACKSPACE: case KEY_LEFT: move = 3; break;
            case KEY_TAB: case KEY_RIGHT: move = 1; break;
            case KEY_ENTER: set_local_word(GOING, 0); break;
            case KEY_ESCAPE: goto done;
            }
            if (step) {     /* the cursor's option: the next choice (or the previous) */
                int16_t cursor = choice_cursor();
                set_local_word(PREVIOUS, world_option(cursor));
                set_world_option(cursor, (int16_t)((local_int(PREVIOUS) + step) % 3));
                CF(world_options_draw_choice, U(cursor), local_word(PREVIOUS));
                CF(world_options_draw_choice, U(cursor), U(world_option(cursor)));
            } else if (move) {  /* the cursor to the next option (or the previous) */
                set_data_word(CHOICE_CURSOR, U((choice_cursor() + move) % 4));
                CF(world_options_draw_choice, local_word(PREVIOUS), U(world_option(local_int(PREVIOUS))));
                CF(world_options_draw_choice, U(choice_cursor()), U(world_option(choice_cursor())));
            }
        }
        if (mouse_busy()) {
            for (set_local_word(OPTION, 0); local_int(OPTION) < 4; local_word_add(OPTION, 1))
                for (set_local_word(CHOICE, 0); local_int(CHOICE) < 3; local_word_add(CHOICE, 1)) {
                    int16_t option = local_int(OPTION), choice = local_int(CHOICE);
                    box_position(world_options_box_position, option, choice, 1, X, Y);
                    if (!CF(mouse_in_rectangle, local_word(X), local_word(Y), 0x48, 0x30) || world_option(option) == choice)
                        continue;
                    set_local_word(PREVIOUS, world_option(option));
                    set_local_word(PREVIOUS_CURSOR, choice_cursor());
                    set_data_word(CHOICE_CURSOR, U(option));
                    set_world_option(option, choice);
                    CF(world_options_draw_choice, U(option), local_word(PREVIOUS));
                    CF(world_options_draw_choice, local_word(PREVIOUS_CURSOR), U(world_option(local_int(PREVIOUS_CURSOR))));
                    CF(world_options_draw_choice, U(option), U(choice));
                }
            if (data_word(MOUSE_RELEASED) && (int16_t)data_word(MOUSE_Y) >= 0xb9)
                set_local_word(GOING, 0);
        }
        next_round(local_word(GOING));
    } while (local_word(GOING));
    set_local_word(RESULT, 0);
done:
    leave_choice_screen();
    AX = local_word(RESULT);
    frame_leave();
}

/* ---- the difficulty level ---- */

/* A level's box: three to a row (105 pixels apart) after the title's box, rows 96 pixels apart
 * (the third a pixel higher). */
LIFTED_FAR(difficulty_box_position) /* void (int level, int *x, int *y) */
{
    int16_t place = (int16_t)((int16_t)arg_far(0) + 1), row = (int16_t)(place / 3);
    set_data_word(arg_far(1), U((place % 3) * 0x69 + 0x17));
    AX = U((row > 1 ? -1 : 0) + row * 0x60 + 7);
    set_data_word(arg_far(2), AX);
}

/* A level's box (68 x 90) redrawn from the picture; the chosen one framed in the level's colour,
 * with its name in capitals and its description. */
LIFTED_FAR(difficulty_draw_choice) /* void (int level) */
{
    enum { COLOUR = 0x58, Y = 0x56, X = 0x54, TEXT_Y = 0x52, TEXT = 0x50 };
    static const uint8_t colours[] = {0x0a, 0x09, 0x0e, 0x0d};
    frame_enter(0x58);
    uint16_t level = frame_arg(0);
    box_position(difficulty_box_position, (int16_t)level, 0, 0, X, Y);
    int16_t x = local_int(X), y = local_int(Y);
    copy_from_picture(x, y, 0x44, 0x5a);
    set_local_byte(COLOUR, level < 4 ? colours[level] : 0x0c);
    if (data_byte(DIFFICULTY) == level) {
        outline_rectangle(x, y, (int16_t)(x + 0x43), (int16_t)(y + 0x59), local_byte(COLOUR));
        uint16_t text = local_address(TEXT);
        set_local_word(TEXT_Y, y + 0x2c - tiny_font_height());
        text_clear(text);
        append_table_string(text, data_word(U(DIFFICULTY_NAMES + 2 * level)));
        CF(crt_strupr, text);
        CF(crt_strcat, text, DIFFICULTY_COLON);
        draw_shadowed(text, x, 0x44, local_int(TEXT_Y), local_byte(COLOUR));
        set_local_word(TEXT_Y, y + 0x2e);
        text_clear(text);
        append_table_string(text, data_word(U(DIFFICULTY_DESCRIPTIONS + 2 * level)));
        draw_shadowed(text, x, 0x44, local_int(TEXT_Y), local_byte(COLOUR));
    }
    show_rectangle(x, y, 0x44, 0x5a);
    frame_leave();
    return_nothing();
}

/* "Choose Difficulty Level" in the top left box, and every level's box. */
LIFTED_FAR(difficulty_draw_title) /* void (void) */
{
    enum { LEVEL = 0x54, TEXT = 0x52 };
    frame_enter(0x62);
    draw_title_box(LABEL_CHOOSE, LABEL_DIFFICULTY_LEVEL, 0x17, 0x44, 0x14, 0x51, local_address(TEXT));
    show_rectangle(0, 0, 0x80, 0x67);
    for (set_local_word(LEVEL, 0); local_int(LEVEL) < 5; local_word_add(LEVEL, 1))
        CF(difficulty_draw_choice, local_word(LEVEL));
    frame_leave();
    return_nothing();
}

/* The difficulty level chosen (DIFFICULTY): the arrows, Space, Tab and Backspace move to the next
 * or previous level, a click picks one; Enter or a click on the title's box ends it. Without the
 * picture it is asked in a message (GAME.TXT DIFFICULTY). Returns 0, or 1 when given up. */
LIFTED_FAR_UNCHECKED(difficulty_choose) /* int (void) */
{
    enum { KEY = 0x312, PALETTE = 0x310, Y = 0x10, LEVEL = 0xe, X = 0xc, GOING = 8, RESULT = 6,
           PREVIOUS = 4, ANSWER = 2 };
    frame_enter(0x312);
    set_local_word(RESULT, 1);
    if (load_choice_picture(DIFFICULTY_PICTURE, PALETTE)) {
        AX = DIFFICULTY_SECTION;
        BX = GAME_TEXT_FILE;
        DX = 0;
        set_local_word(ANSWER, call_far_function(message_show, 0));
        if (local_int(ANSWER) <= 0)
            goto done;
        set_data_byte(DIFFICULTY, U(local_byte(ANSWER) - 1));
        set_local_word(RESULT, 0);
        goto done;
    }
    show_choice_picture(PALETTE);
    CF0(difficulty_draw_title);
    CF0(mouse_reset_events);
    set_local_word(GOING, 1);
    do {
        AX = 0;
        CF0(mouse_poll);
        set_local_word(PREVIOUS, choice_cursor());     /* (not used) */
        if (CF0(key_available)) {
            set_local_word(KEY, CF0(key_read));
            int16_t step = 0;
            switch (local_int(KEY)) {
            case KEY_SPACE: case KEY_TAB: case KEY_RIGHT: case KEY_DOWN: step = 1; break;
            case KEY_BACKSPACE: case KEY_UP: case KEY_LEFT: step = 4; break;
            case KEY_ENTER: set_local_word(GOING, 0); break;
            case KEY_ESCAPE: goto done;
            }
            if (step) {
                set_local_word(PREVIOUS, data_byte(DIFFICULTY));
                set_data_byte(DIFFICULTY, U((local_int(PREVIOUS) + step) % 5));
                CF(difficulty_draw_choice, local_word(PREVIOUS));
                CF(difficulty_draw_choice, data_byte(DIFFICULTY));
            }
        }
        if (mouse_busy()) {
            for (set_local_word(LEVEL, 0); local_int(LEVEL) < 5; local_word_add(LEVEL, 1)) {
                box_position(difficulty_box_position, local_int(LEVEL), 0, 0, X, Y);
                if (!CF(mouse_in_rectangle, local_word(X), local_word(Y), 0x44, 0x5a))
                    continue;
                set_local_word(PREVIOUS, data_byte(DIFFICULTY));
                set_data_byte(DIFFICULTY, local_byte(LEVEL));
                CF(difficulty_draw_choice, local_word(PREVIOUS));
                CF(difficulty_draw_choice, data_byte(DIFFICULTY));
            }
            if (data_word(MOUSE_RELEASED) && (int16_t)data_word(MOUSE_Y) < 0x67 && (int16_t)data_word(MOUSE_X) < 0x80)
                set_local_word(GOING, 0);
        }
        next_round(local_word(GOING));
    } while (local_word(GOING));
    set_local_word(RESULT, 0);
done:
    leave_choice_screen();
    AX = local_word(RESULT);
    frame_leave();
}

/* ---- the European power ---- */

/* A nation's box: two to a row (99 pixels apart) right of the title's box, rows 91 pixels apart. */
LIFTED_FAR(player_nation_box_position) /* void (int nation, int *x, int *y) */
{
    int16_t nation = (int16_t)arg_far(0);
    set_data_word(arg_far(1), U((nation % 2) * 0x63 + 0x70));
    AX = U((nation / 2) * 0x5b + 0xd);
    set_data_word(arg_far(2), AX);
}

/* A nation's box (88 x 82) redrawn from the picture; the chosen one framed in the nation's colour,
 * with its country's name in capitals at the top and its advantage at the bottom. */
LIFTED_FAR(player_nation_draw_choice) /* void (int nation) */
{
    enum { COLOUR = 0x58, Y = 0x56, X = 0x54, TEXT_Y = 0x52, TEXT = 0x50 };
    frame_enter(0x58);
    int16_t nation = (int16_t)frame_arg(0);
    if (nation >= 0 && nation <= 3) {
        box_position(player_nation_box_position, nation, 0, 0, X, Y);
        int16_t x = local_int(X), y = local_int(Y);
        copy_from_picture(x, y, 0x58, 0x52);
        set_local_byte(COLOUR, data_byte(U(NATION_COLORS + nation)));
        if ((int16_t)data_word(PLAYER_NATION) == nation) {
            outline_rectangle(x, y, (int16_t)(x + 0x57), (int16_t)(y + 0x51), local_byte(COLOUR));
            uint16_t text = local_address(TEXT);
            set_local_word(TEXT_Y, y + 2);
            text_clear(text);
            append_table_string(text, data_word(U(COUNTRY_NAMES + 2 * nation)));
            CF(crt_strupr, text);
            CF(crt_strcat, text, PLAYER_NATION_COLON);
            draw_shadowed(text, x, 0x58, local_int(TEXT_Y), local_byte(COLOUR));
            set_local_word(TEXT_Y, y + 0x50 - tiny_font_height());
            text_clear(text);
            append_table_string(text, data_word(U(NATION_ADVANTAGES + 2 * nation)));
            draw_shadowed(text, x, 0x58, local_int(TEXT_Y), local_byte(COLOUR));
        }
        show_rectangle(x, y, 0x58, 0x52);
    }
    frame_leave();
    return_nothing();
}

/* "Select European Power" in the left column, and every nation's box. */
LIFTED_FAR(player_nation_draw_title) /* void (void) */
{
    enum { NATION = 0x54, TEXT = 0x52 };
    frame_enter(0x62);
    draw_title_box(LABEL_SELECT, LABEL_EUROPEAN_POWER, 0, 0x70, 0x28, 0xb6, local_address(TEXT));
    show_rectangle(0, 0, 0x70, 0xc8);
    for (set_local_word(NATION, 0); local_int(NATION) < 4; local_word_add(NATION, 1))
        CF(player_nation_draw_choice, local_word(NATION));
    frame_leave();
    return_nothing();
}

/* The human player's nation chosen (PLAYER_NATION): Right/Tab/Space the next, Left/Backspace the
 * previous, Up/Down the one above or below, a click picks one (with MULTI_ENVIRONMENT a fifth box,
 * below the four, can be clicked: nation 4, drawn nowhere); Enter or a click in the left column ends
 * it. Without the picture it is asked in a message (GAME.TXT PICKNATION). Returns 0, or 1 when
 * given up. */
LIFTED_FAR_UNCHECKED(player_nation_choose) /* int (void) */
{
    enum { KEY = 0x314, PALETTE = 0x312, Y = 0x12, STEP = 0x10, X = 0xe, GOING = 0xa, RESULT = 8,
           PREVIOUS = 6, NATION = 4, ANSWER = 2 };
    frame_enter(0x314);
    set_local_word(RESULT, 1);
    if (load_choice_picture(PLAYER_NATION_PICTURE, PALETTE)) {
        set_data_word(MESSAGE_TRIBE, 4);
        AX = PLAYER_NATION_SECTION;
        BX = GAME_TEXT_FILE;
        DX = 0;
        set_local_word(ANSWER, call_far_function(message_show, 0));
        if (local_int(ANSWER) <= 0)
            goto done;
        set_data_word(PLAYER_NATION, U((uint8_t)(local_byte(ANSWER) - 1)));
        set_local_word(RESULT, 0);
        goto done;
    }
    show_choice_picture(PALETTE);
    CF0(player_nation_draw_title);
    CF0(mouse_reset_events);
    set_local_word(GOING, 1);
    do {
        AX = 0;
        CF0(mouse_poll);
        set_local_word(PREVIOUS, choice_cursor());     /* (not used) */
        if (CF0(key_available)) {
            set_local_word(KEY, CF0(key_read));
            int16_t key = local_int(KEY), step = 0;
            switch (key) {
            case KEY_SPACE: case KEY_TAB: case KEY_RIGHT: step = 1; break;
            case KEY_UP: case KEY_DOWN: step = 2; break;
            case KEY_BACKSPACE: case KEY_LEFT: step = 3; break;
            case KEY_ENTER: set_local_word(GOING, 0); break;
            case KEY_ESCAPE: goto done;
            }
            if (step) {
                set_local_word(STEP, step);
                set_local_word(PREVIOUS, data_word(PLAYER_NATION));
                set_data_word(PLAYER_NATION, U((uint8_t)((local_int(STEP) + local_int(PREVIOUS)) % 4)));
                CF(player_nation_draw_choice, local_word(PREVIOUS));
                CF(player_nation_draw_choice, data_word(PLAYER_NATION));
            }
        }
        if (mouse_busy()) {
            int16_t boxes = data_word(MULTI_ENVIRONMENT) ? 5 : 4;
            for (set_local_word(NATION, 0); local_int(NATION) < boxes; local_word_add(NATION, 1)) {
                box_position(player_nation_box_position, local_int(NATION), 0, 0, X, Y);
                if (!CF(mouse_in_rectangle, local_word(X), local_word(Y), 0x58, 0x52))
                    continue;
                set_local_word(PREVIOUS, data_word(PLAYER_NATION));
                set_data_word(PLAYER_NATION, local_byte(NATION));
                CF(player_nation_draw_choice, local_word(PREVIOUS));
                CF(player_nation_draw_choice, data_word(PLAYER_NATION));
            }
            if (data_word(MOUSE_RELEASED) && (int16_t)data_word(MOUSE_X) < 0x70)
                set_local_word(GOING, 0);
        }
        next_round(local_word(GOING));
    } while (local_word(GOING));
    set_local_word(RESULT, 0);
done:
    leave_choice_screen();
    AX = local_word(RESULT);
    frame_leave();
}
