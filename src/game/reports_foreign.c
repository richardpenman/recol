/* The foreign affairs report (overlay 05): a band per European nation, its leader and its
 * people; with Jan de Witt (or the map revealed) its colonies, average colony, population,
 * military and naval power and merchant marine; its relations with the nations met; its rebels
 * and tories. After independence the report is not available. It waits for the player
 * (LIFTED_FAR_UNCHECKED). */
#include "reports.h"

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
    slw(X, 2);
    slw(Y, 0xd);
    for (slw(N, 0); li(N) < 4; lw_add(N, 1)) {
        slw(BAND_TOP, nation_band_y(li(N)) + lw(Y) - 3);
        AX = 0;
        DX = 0x13f;
        BX = lw(BAND_TOP);
        call_far_function_popping(surface_draw_horizontal_line, 5, 0x77, SURFACE_ARGS(SCREEN_SURFACE));
    }
    for (slw(N, 0); li(N) < 4; lw_add(N, 1)) {
        int16_t n = li(N);
        uint16_t record = (uint16_t)(EUROPEAN_NATIONS + n * EUROPEAN_NATION_SIZE);
        /* "Leader's Free English:" */
        text_clear(lea(TEXT));
        CF(crt_strcat, lea(TEXT), (uint16_t)(PLAYERS + n * PLAYER_SIZE));
        append_table_string(lea(TEXT), data_word(LABEL_POSSESSIVE));
        append_space(lea(TEXT));
        slw(BAND_TOP, lw(Y));
        slw(COLUMN, draw_tiny(lea(TEXT), lw(X), lw(Y), 0x92));
        text_clear(lea(TEXT));
        if (data_byte((uint16_t)(record + EUROPEAN_NATION_FLAGS)) & EUROPEAN_NATION_FLAG_NO_WAR) {
            append_table_string(lea(TEXT), data_word(LABEL_FREE));
            append_space(lea(TEXT));
        }
        append_table_string(lea(TEXT), CF(nation_adjective, lw(N)));
        append_colon(lea(TEXT));
        draw_tiny(lea(TEXT), lw(COLUMN), lw(Y), 0x61);
        uint16_t height = tiny_font_height();
        lw_add(Y, height + 1);
        if (data_word(TORY_NATION) == lw(N)) {
            lw_add(Y, height + 1);
            text_clear(lea(TEXT));
            append_table_string(lea(TEXT), data_word(LABEL_WITHDRAWN));
            CF(tiny_text_draw_centered, lea(TEXT), SS, 0, 0x140, lw(Y), 0x91);
            slw(Y, lw(BAND_TOP) + 0x2d);
            continue;
        }
        n = li(N);
        if (CF(nation_has_founding_father, nation, JAN_DE_WITT) || data_word(REVEAL_MAP)) {
            n = li(N);
            draw_label_number(lea(TEXT), LABEL_COLONIES, data_byte((uint16_t)(NATION_COLONY_COUNTS + n)), lw(X), lw(Y), 0x91);
            SI = (uint16_t)(2 * li(N));
            draw_label_number(lea(TEXT), LABEL_AVERAGE_COLONY, data_word((uint16_t)(NATION_AVERAGE_COLONY_SIZE + SI)), 0x50,
                              lw(Y), 0x91);
            draw_label_number(lea(TEXT), LABEL_POPULATION, data_byte((uint16_t)(NATION_PEOPLE + li(N))), 0xa0, lw(Y), 0x91);
            lw_add(Y, tiny_font_height() + 1);
            draw_label_number(lea(TEXT), LABEL_MILITARY_POWER, (uint16_t)(data_word((uint16_t)(NATION_ATTACK + SI)) >> 3),
                              lw(X), lw(Y), 0x91);
            uint16_t counts = (uint16_t)(NATION_UNIT_TYPE_COUNTS + li(N) * 0x13);
            text_clear(lea(TEXT));
            append_table_string(lea(TEXT), data_word(LABEL_NAVAL_POWER));
            append_colon(lea(TEXT));
            slw(NAVAL, (data_byte((uint16_t)(counts + FRIGATE)) + data_byte((uint16_t)(counts + PRIVATEER))) << 3);
            append_number(lea(TEXT), lw(NAVAL));
            draw_tiny(lea(TEXT), 0x50, lw(Y), 0x91);
            text_clear(lea(TEXT));
            append_table_string(lea(TEXT), data_word(LABEL_MERCHANT_MARINE));
            append_colon(lea(TEXT));
            append_number(lea(TEXT), data_byte((uint16_t)(NATION_SHIP_HOLDS + li(N))));
            slw(COLUMN, 0xa0);
            draw_tiny(lea(TEXT), 0xa0, lw(Y), 0x91);
        }
        lw_add(Y, tiny_font_height() + 1);
        /* the relations with the nations met */
        slw(COLUMN, lw(X));
        slw(MET, 0);
        for (slw(OTHER, 0); li(OTHER) < 4; lw_add(OTHER, 1)) {
            if (lw(OTHER) == lw(N))
                continue;
            if (!(CF(nation_relation, lw(N), lw(OTHER)) & RELATION_MET))
                continue;
            if (data_word(TORY_NATION) == lw(OTHER))
                continue;
            slw(MET, 1);
            text_clear(lea(TEXT));
            append_table_string(lea(TEXT), data_word((uint16_t)(COUNTRY_NAMES + 2 * lw(OTHER))));
            append_colon(lea(TEXT));
            slw(RELATION_X, draw_tiny(lea(TEXT), lw(COLUMN), lw(Y), 0x91));
            text_clear(lea(TEXT));
            slw(PEACE, CF(nation_relation, lw(N), lw(OTHER)) & RELATION_PEACE);
            append_table_string(lea(TEXT), data_word(lw(PEACE) ? LABEL_PEACE : LABEL_WAR));
            draw_tiny(lea(TEXT), lw(RELATION_X), lw(Y), lw(PEACE) ? 0xf : 0xc);
            if (li(COLUMN) < 0x50)
                slw(COLUMN, 0x50);
            else
                lw_add(COLUMN, 0x50);
        }
        if (lw(MET))
            lw_add(Y, tiny_font_height() + 1);
        slw(COLUMN, lw(X));
        record = (uint16_t)(EUROPEAN_NATIONS + li(N) * EUROPEAN_NATION_SIZE);
        if (!(data_byte((uint16_t)(record + EUROPEAN_NATION_FLAGS)) & EUROPEAN_NATION_FLAG_NO_WAR)) {
            SI = lw(N);
            int16_t people = data_byte((uint16_t)(NATION_PEOPLE + SI));
            int16_t product = (int16_t)(people * data_byte((uint16_t)(record + EUROPEAN_NATION_REBEL_PERCENT)));
            slw(REBELS, product / 100);
            slw(TORIES, people - li(REBELS));
            draw_label_number(lea(TEXT), LABEL_REBELS, lw(REBELS), lw(COLUMN), lw(Y), 0x91);
            slw(COLUMN, 0x50);
            draw_label_number(lea(TEXT), LABEL_TORIES, lw(TORIES), 0x50, lw(Y), 0x91);
        }
        slw(Y, lw(BAND_TOP) + 0x2d);
    }
    report_finish();
    SI = POP();
    frame_leave();
}
