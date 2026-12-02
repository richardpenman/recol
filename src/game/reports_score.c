/* The score (overlay 05, segment 02b1): the score screen (F9: the citizens' icons, the founding
 * fathers, the gold, the villages burned, the rebel sentiment, independence, the total), the
 * player's exploits at the end of the game (a rank from SCORE in GAME.TXT with its picture), and
 * the Hall of Fame (HALLFAME.DAT: the 5 best games).
 *
 * Their locals are kept where the originals keep them (reports.h: an emulated frame). Those that
 * wait for the player are LIFTED_FAR_UNCHECKED; report_score and score_show_exploits are checked
 * against the originals on the calls that show nothing (their first argument 0). */
#include "reports.h"
#include "helpers.h"

/* ---- helpers ---- */

static uint16_t shadow_colour(void) { return data_byte(TEXT_COLOR_SHADOW); }
static uint16_t large_font_height(void) { return far_byte(data_far_pointer(LARGE_FONT), 0); }

static void append_plus(uint16_t text) { CF(text_append_plus, text); }
static void append_open(uint16_t text) { CF(text_append_open_parenthesis, text); }
static void append_close(uint16_t text) { CF(text_append_close_parenthesis, text); }
static void append_label(uint16_t text, uint16_t label) { append_table_string(text, data_word(label)); }

/* The whole screen shown (screen_show_rectangle with AX = DX = BX = 0). */
static void show_whole_screen(void)
{
    AX = 0;
    DX = 0;
    BX = 0;
    call_far_function_popping(screen_show_rectangle, 3, 0xc8, 0x140, 0);
}

/* ---- the score screen ---- */

/* WOODPANL.PIK into the screen surface (filled with colour 8 if it cannot be read). */
LIFTED_FAR(score_load_background) /* void (void) */
{
    if (CF(picture_load_into_surface, SCORE_PICTURE_NAME, SURFACE_ARGS(SCREEN_SURFACE), 0)) {
        AX = (uint16_t)((AX & 0xff00) | 8);
        call_far_function_popping(surface_fill, 4, SURFACE_ARGS(SCREEN_SURFACE));
    }
}

/* The next citizen's icon on the score screen: 8 pixels to the right, rows of 8 pixels from
 * SCORE_ICON_Y down to 0x90 (each row starting 4 pixels in or out of the one above). */
static void draw_next_icon(uint16_t icon)
{
    set_data_word(SCORE_ICON_X, U(data_word(SCORE_ICON_X) + 8));
    if ((int16_t)data_word(SCORE_ICON_X) >= 0x124) {
        set_data_word(SCORE_ICON_Y, U(data_word(SCORE_ICON_Y) + 8));
        AX = U(((data_byte(SCORE_ICON_X) & 8) >> 1) + 0x10);
        set_data_word(SCORE_ICON_X, AX);
    }
    if ((int16_t)data_word(SCORE_ICON_Y) < 0x90)
        draw_sprite_on(SCREEN_SURFACE, ICON_SPRITES, (int16_t)icon, (int16_t)data_word(SCORE_ICON_X),
                       (int16_t)data_word(SCORE_ICON_Y));
}

LIFTED_NEAR(score_draw_next_icon) /* void (int icon) */
{
    draw_next_icon(arg_near(0));
}

/* What a citizen adds to the score: 2 without a specialty, 1 for a servant, a criminal or a
 * convert, 4 for the others. */
static void count_citizen(uint16_t points_local, uint16_t specialty_local)
{
    int16_t specialty = local_int(specialty_local);
    if (specialty == NO_SPECIALTY)
        local_word_add(points_local, 2);
    else if (specialty == INDENTURED_SERVANT || specialty == PETTY_CRIMINAL || specialty == INDIAN_CONVERT)
        local_word_add(points_local, 1);
    else
        local_word_add(points_local, 4);
}

static void report_score_body(void)
{
    enum {
        GOLD_POINTS = 0x02, TEXT = 0x52, INDEPENDENCE = 0x54, PRIOR = 0x56, FATHER_POINTS = 0x58,
        REBEL_POINTS = 0x5a, LEFT = 0x5c, K = 0x5e, BELL_POINTS = 0x60, Y = 0x62, EARLY_POINTS = 0x64,
        FATHER = 0x66, ICON = 0x68, DECLARED = 0x6a, BURNED_POINTS = 0x6c, CITIZEN_POINTS = 0x6e,
        SPECIALTY = 0x70, TOTAL = 0x74, X = 0x76, FATHER_Y = 0x78, UNIT = 0x7a, COLONY = 0x7c, NATION = 0x7e,
    };
    frame_enter(0x7e);
    uint16_t show = frame_arg(0), text = local_address(TEXT);
    AX = U((int16_t)(int8_t)data_byte(INDEPENDENCE_YEAR_LOW) +
           (int16_t)(int8_t)data_byte(INDEPENDENCE_YEAR_HIGH) * 100);
    set_local_word(DECLARED, AX);
    static const uint16_t zeroed[] = {PRIOR, CITIZEN_POINTS, GOLD_POINTS, REBEL_POINTS, INDEPENDENCE, BELL_POINTS,
                                      BURNED_POINTS, FATHER_POINTS, EARLY_POINTS, TOTAL, NATION};
    for (unsigned i = 0; i < sizeof zeroed / sizeof zeroed[0]; i++)
        set_local_word(zeroed[i], 0);
    /* the other nations that won their independence before */
    for (; local_int(NATION) < 4; local_word_add(NATION, 1))
        if (local_word(NATION) != data_word(PLAYER_NATION) &&
            (data_byte(U(EUROPEAN_NATIONS + local_word(NATION) * EUROPEAN_NATION_SIZE + EUROPEAN_NATION_FLAGS)) &
             EUROPEAN_NATION_FLAG_NO_WAR))
            local_word_add(PRIOR, 1);
    set_local_word(NATION, data_word(PLAYER_NATION));
    uint16_t nation = local_word(NATION);

    if (show) {
        CF0(score_load_background);
        set_local_word(Y, 5);
        draw_table_string_centred(data_word(LABEL_COLONIZATION_SCORE), 0, 0x140, 5, highlight_colour());
        if (header_flag(HEADER_FLAG_SCORING_COMPLETE)) {
            set_local_word(Y, 0x61);
            draw_table_string_centred(data_word(LABEL_SCORING_COMPLETE), 0, 0x140, 0x61, text_colour());
            goto show_it;
        }
        local_word_add(Y, tiny_font_height() + 1);
        /* "Conquistador Name of the Spanish: Spring 1600" */
        text_clear(text);
        append_table_string(text, data_word(U(DIFFICULTY_NAMES + 2 * data_byte(DIFFICULTY))));
        append_space(text);
        CF(crt_strcat, text, player_record(nation));
        append_space(text);
        append_label(text, LABEL_OF_THE);
        append_space(text);
        append_table_string(text, CF(nation_original_adjective, nation));
        append_colon(text);
        append_table_string(text, data_word(U(SEASON_NAMES + 2 * data_word(SEASON))));
        append_space(text);
        append_number(text, data_word(YEAR));
        CF(tiny_text_draw_centered, text, SS, 0, 0x140, local_word(Y), highlight_colour());
        local_word_add(Y, tiny_font_height() + 1);
    }
    set_local_word(Y, 0x18);
    set_local_word(LEFT, 0x10);
    set_data_word(SCORE_ICON_X, 0x10);
    set_data_word(SCORE_ICON_Y, 0x20);

    /* the citizens: the colonists in the colonies (the Tories' too after the declaration) */
    for (set_local_word(COLONY, 0); local_int(COLONY) < (int16_t)data_word(COLONY_COUNT); local_word_add(COLONY, 1)) {
        CF(colony_select, local_word(COLONY));
        uint8_t owner = selected_colony_byte(COLONY_NATION);
        if (!(owner == (uint8_t)nation ||
              (header_flag(HEADER_FLAG_INDEPENDENCE) && owner == data_byte(TORY_NATION))))
            continue;
        for (set_local_word(K, 0); (int16_t)(int8_t)selected_colony_byte(COLONY_POPULATION) > local_int(K); local_word_add(K, 1)) {
            set_local_word(SPECIALTY, CF(selected_colony_colonist_specialty, local_word(K)));
            set_local_word(ICON, CF0(specialty_icon));
            if (show)
                call_near_function(score_draw_next_icon, 1, AX);
            count_citizen(CITIZEN_POINTS, SPECIALTY);
        }
    }
    /* and the units at work outside them */
    for (set_local_word(UNIT, 0); local_int(UNIT) < (int16_t)data_word(UNIT_COUNT); local_word_add(UNIT, 1)) {
        if (!((data_byte(unit_field(local_int(UNIT), UNIT_NATION)) & 0xf) == (uint8_t)nation ||
              (header_flag(HEADER_FLAG_INDEPENDENCE) && nation == data_word(TORY_NATION))))
            continue;
        if ((int16_t)CF(unit_job, local_word(UNIT)) < 0)
            continue;
        AX = local_word(UNIT);
        set_local_word(ICON, CF0(unit_icon));
        if ((int16_t)AX >= 0x4a && (int16_t)AX <= 0x4e) {
            AX = U((int16_t)(int8_t)data_byte(unit_field(local_int(UNIT), UNIT_SPECIALTY)));
            set_local_word(SPECIALTY, AX);
            set_local_word(ICON, CF0(specialty_icon));
        }
        if (show)
            call_near_function(score_draw_next_icon, 1, AX);
        count_citizen(CITIZEN_POINTS, SPECIALTY);
    }
    if (show) {
        text_clear(text);
        append_table_string(text, CF(nation_original_adjective, nation));
        append_space(text);
        append_label(text, LABEL_CITIZENS);
        append_colon(text);
        append_space(text);
        append_plus(text);
        append_number(text, local_word(CITIZEN_POINTS));
        draw_tiny(text, local_word(LEFT), local_word(Y), text_colour());
    }

    /* the founding fathers: 5 each, their names 4 to a line */
    set_local_word(X, 0x10);
    set_local_word(Y, data_word(SCORE_ICON_Y) + 0x14);
    set_local_word(FATHER_Y, local_word(Y) + tiny_font_height() + 1);
    for (set_local_word(FATHER, 0); local_int(FATHER) < 0x19; local_word_add(FATHER, 1)) {
        if (!CF(nation_has_founding_father, nation, local_word(FATHER)))
            continue;
        local_word_add(FATHER_POINTS, 5);
        if (!show)
            continue;
        text_clear(text);
        append_table_string(text, data_word(U(FATHERS + local_word(FATHER) * FATHER_SIZE)));
        if (local_int(FATHER_Y) <= 0x90)
            draw_tiny(text, local_word(X), local_word(FATHER_Y), text_colour());
        local_word_add(X, 0x48);
        if (local_int(X) > 0x12c) {
            set_local_word(X, 0x10);
            local_word_add(FATHER_Y, tiny_font_height() + 1);
        }
    }
    /* (drawn even when nothing is shown) */
    text_clear(text);
    append_table_string(text, CF(nation_original_adjective, nation));
    append_space(text);
    append_label(text, LABEL_CONTINENTAL_CONGRESS);
    append_colon(text);
    append_plus(text);
    append_number(text, local_word(FATHER_POINTS));
    draw_tiny(text, local_word(LEFT), local_word(Y), text_colour());
    if (local_int(Y) <= 0x90)
        set_local_word(Y, 0x96);
    else
        local_word_add(Y, tiny_font_height() + 1);
    set_local_word(LEFT, 0x10);
    set_local_word(X, 0x10);

    /* the gold: a point per 1000 */
    CF(european_nation_select, nation);
    uint16_t record = data_word(SELECTED_EUROPEAN_NATION_RECORD);
    int32_t gold = (int32_t)(data_word(U(record + EUROPEAN_NATION_GOLD)) |
                             (uint32_t)data_word(U(record + EUROPEAN_NATION_GOLD + 2)) << 16);
    if (gold >= 1000) {
        set_local_word(GOLD_POINTS, call_far_function_popping(crt_long_divide, 4, U(gold), U((uint32_t)gold >> 16), 1000, 0));
        if (show) {
            text_clear(text);
            append_label(text, LABEL_GOLD);
            append_colon(text);
            append_open(text);
            record = data_word(SELECTED_EUROPEAN_NATION_RECORD);
            CF(text_append_gold, text, SS, data_word(U(record + EUROPEAN_NATION_GOLD)),
               data_word(U(record + EUROPEAN_NATION_GOLD + 2)));
            append_close(text);
            append_space(text);
            append_plus(text);
            append_number(text, local_word(GOLD_POINTS));
            set_local_word(X, draw_tiny(text, 0x10, local_word(Y), text_colour()) + 0x14);
        }
    }
    /* the villages burned: minus (difficulty + 1) each */
    record = data_word(SELECTED_EUROPEAN_NATION_RECORD);
    uint8_t burned = data_byte(U(record + EUROPEAN_NATION_VILLAGES_BURNED));
    if (burned) {
        set_local_word(BURNED_POINTS, burned * (uint16_t)(0xffff - data_byte(DIFFICULTY)));
        if (show) {
            text_clear(text);
            append_number(text, burned);
            append_space(text);
            append_label(text, LABEL_VILLAGES_BURNED);
            append_colon(text);
            append_space(text);
            append_number(text, local_word(BURNED_POINTS));
            set_local_word(X, draw_tiny(text, local_word(X), local_word(Y), text_colour()) + 0x14);
        }
    }
    local_word_add(Y, tiny_font_height() + 1);
    set_local_word(X, local_word(LEFT));

    /* the rebel sentiment */
    if (data_word(REBEL_PERCENT)) {
        set_local_word(REBEL_POINTS, data_word(REBEL_PERCENT));
        if (show) {
            text_clear(text);
            append_label(text, LABEL_REBEL);
            append_space(text);
            append_label(text, LABEL_SENTIMENT);
            append_colon(text);
            append_space(text);
            append_plus(text);
            append_number(text, local_word(REBEL_POINTS));
            set_local_word(X, draw_tiny(text, local_word(X), local_word(Y), text_colour()) + 0x14);
        }
    }
    /* independence won: 2 per year declared before 1780 */
    if (header_flag(HEADER_FLAG_INDEPENDENCE_WON) && local_int(DECLARED) < 1780) {
        set_local_word(EARLY_POINTS, (uint16_t)(1780 - local_word(DECLARED)) << 1);
        if (show) {
            text_clear(text);
            append_label(text, LABEL_EARLY_REVOLUTION);
            append_space(text);
            append_open(text);
            append_table_string(text, data_word(U(SEASON_NAMES + 2 * data_word(SEASON))));
            append_space(text);
            append_number(text, data_word(YEAR));
            append_close(text);
            append_colon(text);
            append_space(text);
            append_plus(text);
            append_number(text, local_word(EARLY_POINTS));
            set_local_word(X, draw_tiny(text, local_word(X), local_word(Y), text_colour()) + 0x14);
        }
    }
    if (data_word(REBEL_PERCENT) || (header_flag(HEADER_FLAG_INDEPENDENCE_WON) && local_int(DECLARED) < 1780))
        local_word_add(Y, tiny_font_height() + 1);
    set_local_word(X, local_word(LEFT));

    /* the liberty bells: a point per 100 toward the next father, 100 at most (drawn even when
     * nothing is shown) */
    record = data_word(SELECTED_EUROPEAN_NATION_RECORD);
    if (header_flag(HEADER_FLAG_INTERVENTION) &&
        (int16_t)data_word(U(record + EUROPEAN_NATION_BELLS_TOWARD_FATHER)) >= 100) {
        int16_t points = (int16_t)data_word(U(record + EUROPEAN_NATION_BELLS_TOWARD_FATHER)) / 100;
        if (points > 100)
            points = 100;
        set_local_word(BELL_POINTS, points);
        text_clear(text);
        append_table_string(text, data_word(U(CARGO_NAMES + 2 * PRODUCTION_BELLS)));
        append_colon(text);
        append_plus(text);
        append_number(text, local_word(BELL_POINTS));
        set_local_word(X, draw_tiny(text, local_word(X), local_word(Y), text_colour()) + 0x14);
    }
    /* independence achieved: 100%, halved for each nation that achieved it before */
    if (header_flag(HEADER_FLAG_INDEPENDENCE_WON)) {
        set_local_word(INDEPENDENCE, 100 >> (local_byte(PRIOR) & 0x1f));
        if (show) {
            text_clear(text);
            append_label(text, LABEL_INDEPENDENCE);
            append_space(text);
            append_label(text, LABEL_ACHIEVED);
            if (local_word(PRIOR)) {
                append_space(text);
                append_open(text);
                append_number(text, local_word(PRIOR));
                append_space(text);
                append_label(text, LABEL_PRIOR_NATIONS);
                append_close(text);
            }
            append_colon(text);
            append_plus(text);
            append_number(text, local_word(INDEPENDENCE));
            CF(text_append_percent, text);
            set_local_word(X, draw_tiny(text, local_word(X), local_word(Y), text_colour()) + 0x14);
        }
    }
    if (header_flag(HEADER_FLAG_INTERVENTION) || header_flag(HEADER_FLAG_INDEPENDENCE_WON))
        local_word_add(Y, tiny_font_height() + 1);

    set_local_word(TOTAL, local_word(EARLY_POINTS) + local_word(FATHER_POINTS) + local_word(BURNED_POINTS) + local_word(BELL_POINTS) + local_word(REBEL_POINTS) +
                   local_word(GOLD_POINTS) + local_word(CITIZEN_POINTS));
    if (local_word(INDEPENDENCE)) {
        /* the total times (8 + 8 >> prior) / 8 */
        int16_t eighths = (int16_t)(8 >> (local_byte(PRIOR) & 0x1f));
        set_local_word(INDEPENDENCE, eighths);
        int32_t factor = (int32_t)eighths + 8, total = local_int(TOTAL);
        call_far_function_popping(crt_long_multiply, 4, U(total), U((uint32_t)total >> 16), U(factor),
                                  U((uint32_t)factor >> 16));
        int32_t product = (int32_t)((uint32_t)DX << 16 | AX) >> 3;
        AX = U(product);
        DX = U((uint32_t)product >> 16);
        set_local_word(TOTAL, AX);
    }
    set_local_word(X, local_word(LEFT));
    if (show) {
        text_clear(text);
        append_label(text, LABEL_TOTAL_SCORE);
        append_colon(text);
        append_number(text, local_word(TOTAL));
        set_local_word(X, draw_tiny(text, local_word(X), local_word(Y), highlight_colour()));
        /* a bar: 250 pixels, a pixel per 4 points */
        AX = U((AX & 0xff00) | data_byte(SCORE_BAR_BACKGROUND_COLOR));
        uint16_t colour = AX;
        AX = 0x23;
        DX = 0xba;
        BX = 0xfa;
        call_far_function_popping(fill_rectangle, 6, colour, 7, SURFACE_ARGS(SCREEN_SURFACE));
        colour = U((AX & 0xff00) | data_byte(TEXT_COLOR_DEFAULT));
        BX = CF(clamp, U(local_int(TOTAL) >> 2), 0, 0xfa);
        AX = 0x23;
        DX = 0xba;
        call_far_function_popping(fill_rectangle, 6, colour, 7, SURFACE_ARGS(SCREEN_SURFACE));
    }
show_it:
    if (show) {
        show_whole_screen();
        CF0(keyboard_flush);
        CF0(wait_for_key_or_click);
    }
    AX = local_word(TOTAL);
    frame_leave();
}

static void report_score_checked(void)
{
    report_score_body();
    RET_FAR(0);
}

/* The score (returned), shown (and a key or a click awaited) when `show` is set. */
LIFTED_FAR_UNCHECKED(report_score) /* int (int show) */
{
    static int verify = -1;
    if (check_unless_asking("report_score", &verify, orig_report_score, report_score_checked, arg_far(0) != 0))
        return;
    report_score_body();
}

/* ---- the end of the game ---- */

static void exploits_body(void)
{
    enum {
        RESULT = 0x02, SAVED_COLOURS = 0x0e, TEXT = 0x5e, FACTOR = 0x60, LINE = 0xb0, Y = 0xb4,
        SHEET_SEGMENT = 0xb6, SHEET = 0xb8, CYCLING = 0xba, I = 0xbc, SCORE = 0xbe, RANK = 0xc0,
        SURNAME = 0xc2, PALETTE_LAST_COLOURS = 0xce, PALETTE = 0x3c2, COLOUR = 0x3c4,
    };
    frame_enter(0x3c4);
    uint16_t text = local_address(TEXT);
    set_local_word(RANK, 0xffff);
    set_local_word(RESULT, 0);
    set_local_word(SHEET_SEGMENT, 0);
    set_local_word(SHEET, 0);
    if (frame_arg(1))
        set_data_word(frame_arg(1), 0xffff);
    set_local_word(CYCLING, data_word(PALETTE_CYCLING));
    set_data_word(PALETTE_CYCLING, 0);
    set_local_word(SCORE, CF(report_score, frame_arg(0)));
    if ((int16_t)AX <= 0)
        goto done;
    /* the score in percent of a game at this difficulty: 4 to 8 */
    set_local_word(FACTOR, data_byte(DIFFICULTY) + 4);
    if (data_byte(DIFFICULTY) >= 3)
        set_local_word(FACTOR, data_byte(DIFFICULTY) + 5);
    if (data_byte(DIFFICULTY) >= 4)
        local_word_add(FACTOR, 1);
    if (local_word(SCORE)) {
        set_local_word(RESULT, (int16_t)(uint16_t)((uint32_t)local_word(FACTOR) * local_word(SCORE)) / 100);
        /* the rank: the last n (1 to 24) with n * n / 3 below that, less one */
        for (set_local_word(I, 1); local_int(I) <= 0x18; local_word_add(I, 1)) {
            int16_t i = local_int(I);
            if ((int16_t)(uint16_t)(i * i) / 3 < local_int(RESULT))
                set_local_word(RANK, i - 1);
        }
    }
    set_local_word(RESULT, local_int(RESULT) >> 1);
    AX = local_word(RANK);
    if ((int16_t)AX > 0x17)
        AX = 0x17;
    set_local_word(RANK, AX);
    if (frame_arg(1))
        set_data_word(frame_arg(1), AX);
    if (local_int(RANK) < 0 || !frame_arg(0) || header_flag(HEADER_FLAG_SCORING_COMPLETE))
        goto done;

    /* WOODPAN2 with the rank's picture (SCOREnn.SS) */
    CF0(sprite_arena_reset);
    CF(crt_strcpy, text, EXPLOITS_SPRITE_PREFIX);
    if (local_int(RANK) < 9)
        CF(crt_strcat, text, EXPLOITS_SPRITE_ZERO);
    append_number(text, local_word(RANK) + 1);
    CF0(screen_clear);
    if (CF(picture_load, EXPLOITS_PICTURE_NAME, SURFACE_ARGS(SCREEN_SURFACE), 0, local_address(PALETTE), SS)) {
        AX = AX & 0xff00;
        call_far_function_popping(surface_fill, 4, SURFACE_ARGS(SCREEN_SURFACE));
    } else {
        call_far_function_popping(palette_set, 2, local_address(PALETTE), SS);
    }
    CF(crt_memcpy, local_address(SAVED_COLOURS), local_address(PALETTE_LAST_COLOURS), 0xc);
    set_data_word(SPRITE_PALETTE_DESTINATION, local_address(PALETTE));
    set_data_word(SPRITE_PALETTE_DESTINATION + 2, SS);
    BX = text;
    AX = 0;
    CF0(sprite_arena_load_sheet);
    set_local_word(SHEET, AX);
    set_local_word(SHEET_SEGMENT, DX);
    AX = 0;
    set_data_word(SPRITE_PALETTE_DESTINATION + 2, 0);
    set_data_word(SPRITE_PALETTE_DESTINATION, 0);
    CF(crt_memcpy, local_address(PALETTE_LAST_COLOURS), local_address(SAVED_COLOURS), 0xc);
    call_far_function_popping(palette_set, 2, local_address(PALETTE), SS);

    /* EXPLOITS (GAME.TXT): 3 lines with the country's name and the score */
    set_local_word(Y, 5);
    CF(text_file_open_section, GAME_TEXT_FILE, EXPLOITS_SECTION);
    CF(message_set_string, 0, U(player_record(data_word(PLAYER_NATION)) + PLAYER_COUNTRY_NAME), DS);
    int32_t result = local_int(RESULT);
    CF(message_set_number, 0, U(result), U((uint32_t)result >> 16));
    for (set_local_word(I, 0); local_int(I) < 3; local_word_add(I, 1)) {
        CF0(text_file_read_line);
        CF(message_expand_text, TEXT_FILE_LINE, text);
        CF(tiny_text_draw_centered, text, SS, 0, 0x140, local_word(Y), 0xfc);
        local_word_add(Y, tiny_font_height() + 1);
    }
    /* SCORE: the ranks up to the player's, upward from the bottom */
    CF(text_file_open_section, 0, EXPLOITS_RANKS_SECTION);
    for (set_local_word(I, 0); local_int(I) <= local_int(RANK); local_word_add(I, 1)) {
        set_local_word(Y, U((uint16_t)(0xffff - tiny_font_height()) * (uint16_t)(local_word(I) + 1) + 0xc3));
        set_local_word(COLOUR, 0xfe);
        if (local_word(I) == local_word(RANK))
            set_local_word(COLOUR, 0xfc);
        CF0(text_file_read_line);
        CF(crt_strcpy, text, CF0(text_file_read_field));
        CF(crt_strcpy, local_address(LINE), CF0(text_file_read_field));
        CF(tiny_text_draw_centered, text, SS, 0xa0, 0xa0, local_word(Y), local_byte(COLOUR));
    }
    CF0(text_file_close);
    /* the rank's second field with the player's last name */
    set_local_word(SURNAME, CF(crt_strrchr, player_record(data_word(PLAYER_NATION)), 0x20));
    if (!AX) {
        AX = player_record(data_word(PLAYER_NATION));
        set_local_word(SURNAME, AX);
    }
    CF(message_set_string, 0, AX, DS);
    CF(message_expand_text, local_address(LINE), text);
    set_local_word(Y, 0x8e);
    CF(tiny_text_draw_centered, text, SS, 0x22, 0x8c, 0x8e, 0xfc);
    show_whole_screen();
    if (local_word(SHEET_SEGMENT) | local_word(SHEET)) {
        FarPointer sheet = far_pointer(local_word(SHEET_SEGMENT), local_word(SHEET));
        uint16_t height = far_word(sheet, 0x48);
        DX = far_word(sheet, 0x46);
        AX = 1;
        BX = SCREEN_SURFACE;
        call_far_function_popping(sprite_draw_scaled, 4, 0x64, height, sheet.offset, sheet.segment);
    }
    AX = local_int(RANK) >= 0x17 ? 0x24 : local_int(RANK) > 6 ? 0x25 : 0x21;
    CF0(sound_command);
    CF(screen_show_bytes, 8);
    CF0(sprite_arena_reload);
    CF0(keyboard_flush);
    CF0(wait_for_key_or_click);
    CF0(screen_clear);
    call_far_function_popping(palette_set, 2, 0xfc00, 0xa000);
    set_data_word(PALETTE_CYCLING, local_word(CYCLING));
done:
    AX = local_word(RESULT);
    frame_leave();
}

static void exploits_checked(void)
{
    exploits_body();
    RET_FAR(0);
}

/* The game's end: the score (shown when `show` is set), the player's rank among 24 (in *rank when
 * rank is not NULL: -1 for none) with its picture and a key or a click awaited. Returns half the
 * score times 4 to 8 (by the difficulty) / 100 (0 without a score). (PALETTE_CYCLING stays 0 when
 * nothing is shown, as in the original.) */
LIFTED_FAR_UNCHECKED(score_show_exploits) /* int (int show, int *rank) */
{
    static int verify = -1;
    if (check_unless_asking("score_show_exploits", &verify, orig_score_show_exploits, exploits_checked,
                         arg_far(0) != 0))
        return;
    exploits_body();
}

/* ---- the Hall of Fame ----
 * HALLFAME.DAT: 5 records of 42 bytes (and a sixth on the stack for the one that falls out). */
enum {
    HALL_RECORD_SIZE = 0x2a,
    HALL_NAME = 0x00,           /* 24 bytes: the player's name */
    HALL_NATION = 0x18,         /* word: -1 for an empty place */
    HALL_DECLARED = 0x1a,       /* word: independence declared */
    HALL_WON = 0x1c,            /* word: independence won */
    HALL_YEAR = 0x1e,
    HALL_SEASON = 0x20,
    HALL_DIFFICULTY = 0x22,
    HALL_SCORE = 0x24,
    HALL_RATING = 0x26,         /* the places are in its order */
    HALL_RANK = 0x28,
};

/* Shows the Hall of Fame, with the game `entry` (a record, NULL for none) in its place if it makes
 * it, and writes HALLFAME.DAT back after a key or a click. */
LIFTED_FAR_UNCHECKED(hall_of_fame_show) /* int (struct record *entry) */
{
    enum {
        READ = 0x02, PLACE = 0x04, RECORDS = 0x100, RECORD_BEFORE_FIRST = 0x12a, TEXT = 0x150, LEFT = 0x152,
        ENTRY_PLACE = 0x154, J = 0x156, Y = 0x158, I = 0x15a, FILE = 0x15c, INDENT = 0x15e, COLOUR = 0x160,
    };
    frame_enter(0x160);
    PUSH(DI);
    PUSH(SI);
    uint16_t text = local_address(TEXT);
#define FIELD(record, field) U(local_address(RECORDS) + (record) * HALL_RECORD_SIZE + (field))
    set_local_word(READ, 0);
    set_local_word(FILE, CF(crt_fopen, HALL_OF_FAME_FILE, HALL_OF_FAME_READ_MODE));
    if (AX) {
        set_local_word(READ, 1);
        if (!CF(crt_fread, local_address(RECORDS), 0xd2, 1, AX))
            set_local_word(READ, 0);
        CF(crt_fclose, local_word(FILE));
        set_local_word(FILE, 0);
    }
    for (set_local_word(I, 0); local_int(I) < 6; local_word_add(I, 1)) {
        if (local_word(READ) && local_int(I) != 5)
            continue;
        SI = U(local_int(I) * HALL_RECORD_SIZE);
        uint16_t r = (uint16_t)local_int(I);
        WB(SS, FIELD(r, HALL_NAME), 0);
        WW(SS, FIELD(r, HALL_NATION), 0xffff);
        WW(SS, FIELD(r, HALL_SCORE), 0xffff);
        WW(SS, FIELD(r, HALL_RATING), 0xffff);
        WW(SS, FIELD(r, HALL_DIFFICULTY), 0);
        WW(SS, FIELD(r, HALL_YEAR), 0);
        WW(SS, FIELD(r, HALL_SEASON), 0);
        WW(SS, FIELD(r, HALL_DECLARED), 0);
        WW(SS, FIELD(r, HALL_WON), 0);
    }
    set_local_word(ENTRY_PLACE, 0xffff);
    if (frame_arg(0)) {
        /* the first place with a lower rating (or the last): those below move down one */
        for (set_local_word(I, 0); local_int(I) < 6; local_word_add(I, 1)) {
            SI = U(local_int(I) * HALL_RECORD_SIZE);
            if ((int16_t)RW(SS, FIELD(local_int(I), HALL_RATING)) < (int16_t)data_word(U(frame_arg(0) + HALL_RATING)) ||
                local_int(I) == 5)
                break;
        }
        if (local_int(I) < 6) {
            for (set_local_word(J, 5); local_int(J) > local_int(I); local_word_add(J, 0xffff)) {
                SI = U(local_address(RECORD_BEFORE_FIRST) + local_int(J) * HALL_RECORD_SIZE);
                DI = U(local_address(RECORDS) + local_int(J) * HALL_RECORD_SIZE);
                for (int w = 0; w < 0x15; w++, SI += 2, DI += 2)
                    WW(SS, DI, RW(DS, SI));
            }
            DI = FIELD(local_int(I), 0);
            SI = frame_arg(0);
            ES = SS;
            for (int w = 0; w < 0x15; w++, SI += 2, DI += 2)
                WW(SS, DI, RW(DS, SI));
            CX = 0;
            AX = local_word(I);
            set_local_word(ENTRY_PLACE, AX);
            set_frame_arg(0, 0);
        }
    }
    if (CF(picture_load_into_surface, HALL_OF_FAME_PICTURE_NAME, SURFACE_ARGS(SCREEN_SURFACE), 0))
        goto close;
    CF(string_table_entry_far, data_word(LABEL_HALL_OF_FAME));
    CF(large_text_draw_centered, AX, DX, 0, 0x140, 3, text_colour(), shadow_colour());
    set_local_word(Y, 0x10);
    set_local_word(LEFT, 0xa);
    for (set_local_word(I, 0); local_int(I) < 5; local_word_add(I, 1)) {
        uint16_t i = local_word(I);
        /* (the record shown is the i-th; the number and colour are the entry's sixth place's
         * when it fell out) */
        set_local_word(PLACE, i);
        if (i == 4 && local_word(ENTRY_PLACE) == 5)
            set_local_word(PLACE, 5);
        SI = U(i * HALL_RECORD_SIZE);
        if ((int16_t)RW(SS, FIELD(i, HALL_NATION)) < 0)
            continue;
        set_local_word(COLOUR, text_colour());
        if (local_word(PLACE) == local_word(ENTRY_PLACE))
            set_local_word(COLOUR, highlight_colour());
        local_word_add(Y, 4);
        /* "1. Conquistador Name of the (Free) English" */
        text_clear(text);
        append_number(text, local_word(PLACE) + 1);
        CF(text_append_full_stop, text);
        append_table_string(text, data_word(U(DIFFICULTY_NAMES + 2 * RW(SS, FIELD(i, HALL_DIFFICULTY)))));
        append_space(text);
        CF(crt_strcat, text, FIELD(i, HALL_NAME));
        append_space(text);
        append_label(text, LABEL_OF_THE);
        append_space(text);
        if (RW(SS, FIELD(i, HALL_DECLARED))) {
            append_label(text, LABEL_FREE);
            append_space(text);
        }
        append_table_string(text, CF(nation_original_adjective, RW(SS, FIELD(i, HALL_NATION))));
        CF(large_text_draw_colored, text, SS, local_word(LEFT), local_word(Y), local_word(COLOUR), shadow_colour());
        local_word_add(Y, large_font_height() + 2);
        set_local_word(INDENT, local_word(LEFT) + 0xf);
        /* "President, United States" / "General, Continental Army" / "Leader, English Colonies",
         * " to A.D. 1700. Score: 123" */
        text_clear(text);
        if (RW(SS, FIELD(i, HALL_WON))) {
            append_label(text, LABEL_PRESIDENT);
            CF(text_append_comma, text);
            CF(text_file_read_section_line, NAMES_FILE_NAME, INDEPENDENT_SECTION, RW(SS, FIELD(i, HALL_NATION)));
            CF(crt_strcat, text, TEXT_FILE_LINE);
        } else if (RW(SS, FIELD(i, HALL_DECLARED))) {
            append_label(text, LABEL_GENERAL);
        } else {
            append_label(text, LABEL_LEADER);
            CF(text_append_comma, text);
            append_table_string(text, CF(nation_original_adjective, RW(SS, FIELD(i, HALL_NATION))));
            append_space(text);
            append_label(text, LABEL_COLONIES);
        }
        append_space(text);
        append_label(text, LABEL_TO);
        append_space(text);
        append_label(text, LABEL_AD);
        append_space(text);
        SI = U(i * HALL_RECORD_SIZE);
        append_number(text, RW(SS, FIELD(i, HALL_YEAR)));
        CF(text_append_full_stop, text);
        append_label(text, LABEL_SCORE);
        append_colon(text);
        append_number(text, RW(SS, FIELD(i, HALL_SCORE)));
        CF(large_text_draw_colored, text, SS, local_word(INDENT), local_word(Y), local_word(COLOUR), shadow_colour());
        local_word_add(Y, large_font_height() + 2);
        /* "--- Colonization_Rating: 85% ---" */
        text_clear(text);
        CF(crt_strcat, text, HALL_OF_FAME_RATING_BEFORE);
        append_label(text, LABEL_COLONIZATION_RATING);
        append_colon(text);
        append_number(text, RW(SS, FIELD(i, HALL_RATING)));
        CF(text_append_percent, text);
        CF(crt_strcat, text, HALL_OF_FAME_RATING_AFTER);
        CF(large_text_draw_centered, text, SS, 0, 0x140, local_word(Y), local_word(COLOUR), shadow_colour());
        local_word_add(Y, large_font_height() + 1);
    }
    show_whole_screen();
    CF0(keyboard_flush);
    CF0(wait_for_key_or_click);
    set_local_word(FILE, CF(crt_fopen, HALL_OF_FAME_FILE_2, HALL_OF_FAME_WRITE_MODE));
    if (AX)
        CF(crt_fwrite, local_address(RECORDS), 0xd2, 1, AX);
close:
    if (local_word(FILE))
        CF(crt_fclose, local_word(FILE));
#undef FIELD
    SI = POP();
    DI = POP();
    frame_leave();
}

/* The end of the game: the player's record for the Hall of Fame (name, nation, independence
 * declared and won, the date, the difficulty, the score, the exploits' rating and rank), the
 * exploits shown, then the Hall of Fame. */
LIFTED_FAR_UNCHECKED(game_end_show_score) /* int (void) */
{
    enum {
        RANK = 0x02, RATING = 0x04, SCORE = 0x06, DIFFICULTY_ = 0x08, SEASON_ = 0x0a, YEAR_ = 0x0c,
        WON = 0x0e, DECLARED = 0x10, NATION = 0x12, NAME = 0x2a, RANK_OUT = 0x2c,
    };
    frame_enter(0x2c);
    CF(crt_strcpy, local_address(NAME), player_record(data_word(PLAYER_NATION)));
    set_local_word(NATION, data_word(PLAYER_NATION));
    set_local_word(DECLARED, data_byte(HEADER_FLAGS) & HEADER_FLAG_INDEPENDENCE);
    set_local_word(WON, data_byte(HEADER_FLAGS) & HEADER_FLAG_INDEPENDENCE_WON);
    set_local_word(YEAR_, data_word(YEAR));
    set_local_word(SEASON_, data_word(SEASON));
    set_local_word(DIFFICULTY_, data_byte(DIFFICULTY));
    set_local_word(SCORE, CF(report_score, 0));
    set_local_word(RATING, CF(score_show_exploits, 1, local_address(RANK_OUT)));
    set_local_word(RANK, local_word(RANK_OUT));
    CF(hall_of_fame_show, local_address(NAME));
    frame_leave();
}
