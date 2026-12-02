/* The foreign affairs report (overlay 05): a band per European nation, its leader and its
 * people; with Jan de Witt (or the map revealed) its colonies, average colony, population,
 * military and naval power and merchant marine; its relations with the nations met; its rebels
 * and tories. After independence the report is not available. It waits for the player
 * (LIFTED_FAR_UNCHECKED). */
#include "reports.h"
#include "helpers.h"

static uint16_t nation_band_y(int16_t i) { return (uint16_t)(i * 0x2d); }

/* "Label: number" at x, y. */
static uint16_t draw_label_number(uint16_t text, uint16_t label, uint16_t number, uint16_t x, uint16_t y, uint16_t colour)
{
    text_clear(text);
    append_table_string(text, data_word(label));
    append_colon(text);
    append_number(text, number);
    return draw_tiny(text, x, y, colour);
}

LIFTED_FAR_UNCHECKED(report_foreign_affairs) /* void (int nation) */
{
    enum {
        TEXT = 0x50, NAVAL = 0x52, BAND_TOP = 0x56, X = 0x5a, TORIES = 0x5c, Y = 0x5e, MET = 0x60,
        RELATION_X = 0x62, N = 0x66, COLUMN = 0x68, REBELS = 0x6a, OTHER = 0x6c, PEACE = 0x70,
    };
    frame_enter(0x72);
    PUSH(SI);
    if (data_byte(HEADER_FLAGS) & HEADER_FLAG_INDEPENDENCE) {
        CF(message_show_with_advisor, FOREIGN_NOT_AVAILABLE_SECTION, 1);
        SI = POP();
        frame_leave();
        return;
    }
    uint16_t nation = frame_arg(0);
    CF(european_nation_select, nation);
    CF(report_load_background, 8);
    draw_table_string_centred(data_word(LABEL_FOREIGN_AFFAIRS_REPORT), 0, 0x140, 2, 0x90);
    set_local_word(X, 2);
    set_local_word(Y, 0xd);
    for (set_local_word(N, 0); local_int(N) < 4; local_word_add(N, 1)) {
        set_local_word(BAND_TOP, nation_band_y(local_int(N)) + local_word(Y) - 3);
        AX = 0;
        DX = 0x13f;
        BX = local_word(BAND_TOP);
        call_far_function_popping(surface_draw_horizontal_line, 5, 0x77, SURFACE_ARGS(SCREEN_SURFACE));
    }
    for (set_local_word(N, 0); local_int(N) < 4; local_word_add(N, 1)) {
        int16_t n = local_int(N);
        uint16_t record = (uint16_t)(EUROPEAN_NATIONS + n * EUROPEAN_NATION_SIZE);
        /* "Leader's Free English:" */
        text_clear(local_address(TEXT));
        CF(crt_strcat, local_address(TEXT), (uint16_t)(PLAYERS + n * PLAYER_SIZE));
        append_table_string(local_address(TEXT), data_word(LABEL_POSSESSIVE));
        append_space(local_address(TEXT));
        set_local_word(BAND_TOP, local_word(Y));
        set_local_word(COLUMN, draw_tiny(local_address(TEXT), local_word(X), local_word(Y), 0x92));
        text_clear(local_address(TEXT));
        if (data_byte((uint16_t)(record + EUROPEAN_NATION_FLAGS)) & EUROPEAN_NATION_FLAG_NO_WAR) {
            append_table_string(local_address(TEXT), data_word(LABEL_FREE));
            append_space(local_address(TEXT));
        }
        append_table_string(local_address(TEXT), CF(nation_adjective, local_word(N)));
        append_colon(local_address(TEXT));
        draw_tiny(local_address(TEXT), local_word(COLUMN), local_word(Y), 0x61);
        uint16_t height = tiny_font_height();
        local_word_add(Y, height + 1);
        if (data_word(TORY_NATION) == local_word(N)) {
            local_word_add(Y, height + 1);
            text_clear(local_address(TEXT));
            append_table_string(local_address(TEXT), data_word(LABEL_WITHDRAWN));
            CF(tiny_text_draw_centered, local_address(TEXT), SS, 0, 0x140, local_word(Y), 0x91);
            set_local_word(Y, local_word(BAND_TOP) + 0x2d);
            continue;
        }
        n = local_int(N);
        if (CF(nation_has_founding_father, nation, JAN_DE_WITT) || data_word(REVEAL_MAP)) {
            n = local_int(N);
            draw_label_number(local_address(TEXT), LABEL_COLONIES, data_byte((uint16_t)(NATION_COLONY_COUNTS + n)), local_word(X), local_word(Y), 0x91);
            SI = (uint16_t)(2 * local_int(N));
            draw_label_number(local_address(TEXT), LABEL_AVERAGE_COLONY, data_word((uint16_t)(NATION_AVERAGE_COLONY_SIZE + SI)), 0x50,
                              local_word(Y), 0x91);
            draw_label_number(local_address(TEXT), LABEL_POPULATION, data_byte((uint16_t)(NATION_PEOPLE + local_int(N))), 0xa0, local_word(Y), 0x91);
            local_word_add(Y, tiny_font_height() + 1);
            draw_label_number(local_address(TEXT), LABEL_MILITARY_POWER, (uint16_t)(data_word((uint16_t)(NATION_ATTACK + SI)) >> 3),
                              local_word(X), local_word(Y), 0x91);
            uint16_t counts = (uint16_t)(NATION_UNIT_TYPE_COUNTS + local_int(N) * 0x13);
            text_clear(local_address(TEXT));
            append_table_string(local_address(TEXT), data_word(LABEL_NAVAL_POWER));
            append_colon(local_address(TEXT));
            set_local_word(NAVAL, (data_byte((uint16_t)(counts + FRIGATE)) + data_byte((uint16_t)(counts + PRIVATEER))) << 3);
            append_number(local_address(TEXT), local_word(NAVAL));
            draw_tiny(local_address(TEXT), 0x50, local_word(Y), 0x91);
            text_clear(local_address(TEXT));
            append_table_string(local_address(TEXT), data_word(LABEL_MERCHANT_MARINE));
            append_colon(local_address(TEXT));
            append_number(local_address(TEXT), data_byte((uint16_t)(NATION_SHIP_HOLDS + local_int(N))));
            set_local_word(COLUMN, 0xa0);
            draw_tiny(local_address(TEXT), 0xa0, local_word(Y), 0x91);
        }
        local_word_add(Y, tiny_font_height() + 1);
        /* the relations with the nations met */
        set_local_word(COLUMN, local_word(X));
        set_local_word(MET, 0);
        for (set_local_word(OTHER, 0); local_int(OTHER) < 4; local_word_add(OTHER, 1)) {
            if (local_word(OTHER) == local_word(N))
                continue;
            if (!(CF(nation_relation, local_word(N), local_word(OTHER)) & RELATION_MET))
                continue;
            if (data_word(TORY_NATION) == local_word(OTHER))
                continue;
            set_local_word(MET, 1);
            text_clear(local_address(TEXT));
            append_table_string(local_address(TEXT), data_word((uint16_t)(COUNTRY_NAMES + 2 * local_word(OTHER))));
            append_colon(local_address(TEXT));
            set_local_word(RELATION_X, draw_tiny(local_address(TEXT), local_word(COLUMN), local_word(Y), 0x91));
            text_clear(local_address(TEXT));
            set_local_word(PEACE, CF(nation_relation, local_word(N), local_word(OTHER)) & RELATION_PEACE);
            append_table_string(local_address(TEXT), data_word(local_word(PEACE) ? LABEL_PEACE : LABEL_WAR));
            draw_tiny(local_address(TEXT), local_word(RELATION_X), local_word(Y), local_word(PEACE) ? 0xf : 0xc);
            if (local_int(COLUMN) < 0x50)
                set_local_word(COLUMN, 0x50);
            else
                local_word_add(COLUMN, 0x50);
        }
        if (local_word(MET))
            local_word_add(Y, tiny_font_height() + 1);
        set_local_word(COLUMN, local_word(X));
        record = (uint16_t)(EUROPEAN_NATIONS + local_int(N) * EUROPEAN_NATION_SIZE);
        if (!(data_byte((uint16_t)(record + EUROPEAN_NATION_FLAGS)) & EUROPEAN_NATION_FLAG_NO_WAR)) {
            SI = local_word(N);
            int16_t people = data_byte((uint16_t)(NATION_PEOPLE + SI));
            int16_t product = (int16_t)(people * data_byte((uint16_t)(record + EUROPEAN_NATION_REBEL_PERCENT)));
            set_local_word(REBELS, product / 100);
            set_local_word(TORIES, people - local_int(REBELS));
            draw_label_number(local_address(TEXT), LABEL_REBELS, local_word(REBELS), local_word(COLUMN), local_word(Y), 0x91);
            set_local_word(COLUMN, 0x50);
            draw_label_number(local_address(TEXT), LABEL_TORIES, local_word(TORIES), 0x50, local_word(Y), 0x91);
        }
        set_local_word(Y, local_word(BAND_TOP) + 0x2d);
    }
    report_finish();
    SI = POP();
    frame_leave();
}
