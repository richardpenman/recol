/* The colony screen (overlay 02): the job menu of the selected colonist. Each job it can take with
 * what it would make there (worked out by trying it: on its tile, on the best free tile, in the
 * building), the equipment a job outside the colony needs (the colonist's own put back into the
 * stock meanwhile), in pages of 16 when there are many; an expert can also be demoted. Waits for
 * the player: not checked against the original.
 *
 * The original's frame is kept for the variables passed by address and for one it reads before
 * setting (the specialty, at BP-0x134, compared on the first page of the menu of the jobs
 * outside the colony): what the stack held there. */
#include "game.h"
#include "lift.h"
#include "colony_screen.h"
#include "helpers.h"

enum {
    JOB_MENU_JOBS = 0x19,           /* the jobs offered: 0 to 24 */
    JOB_MENU_DEMOTE = 0x61,         /* the line "no longer an expert" (LOBOTOMIZE) */
    JOB_MENU_OTHER_PAGE = 0x62,
};

static uint16_t selected_colonist(void) { return data_word(COLONY_SCREEN_SELECTED_COLONIST); }
static void set_selected_colonist(uint16_t colonist) { set_data_word(COLONY_SCREEN_SELECTED_COLONIST, colonist); }

static uint16_t set_job(uint16_t job)
{
    uint16_t colonist = call_far_function(selected_colony_set_colonist_job, 2, selected_colonist(), job);
    set_selected_colonist(colonist);
    return colonist;
}

/* The unit on the colony's tile that the selected colonist number stands for. */
static uint16_t tile_unit(void)
{
    int16_t population = (int8_t)selected_colony_byte(COLONY_POPULATION);
    return call_far_function(selected_colony_tile_colonist, 1, (uint16_t)-(int16_t)(population - selected_colonist()));
}

static void add_to_goods(const int16_t *amounts, int sign)
{
    for (int16_t cargo = 0; cargo < CARGO_COUNT; cargo++) {
        uint16_t goods = (uint16_t)(selected_colony() + COLONY_GOODS + 2 * cargo);
        set_data_word(goods, (uint16_t)(data_word(goods) + sign * amounts[cargo]));
    }
}

LIFTED_FAR_UNCHECKED(colony_screen_colonist_job_menu) /* void (int outside): the jobs outside the colony */
{
    uint16_t saved = SP;
    uint16_t outside_argument = (uint16_t)(SP + 4);     /* (changed in place) */
    uint16_t frame = (uint16_t)(SP - 2);    /* the original's BP */
    uint16_t text = (uint16_t)(frame - 0x5c), cargo_of = (uint16_t)(frame - 0xc6),
             tile_job = (uint16_t)(frame - 0xd0), tile_x = (uint16_t)(frame - 0xf4),
             tile_y = (uint16_t)(frame - 0x12e), shown_specialty = (uint16_t)(frame - 0x134),
             equipment = (uint16_t)(frame - 0x13e);
    WW(SS, frame, BP);
    WW(SS, (uint16_t)(frame - 0x14a), SI);
    SP = (uint16_t)(frame - 0x14a);
    int forced_outside = 0, on_tile = 0;
    int16_t equipment_stock[CARGO_COUNT], made_on_tile[9], made[JOB_MENU_JOBS];
    uint8_t offered[CARGO_COUNT];
    FarPointer menu = far_pointer(0, 0);
    int16_t chosen = 0, current;
    int demotable, choice, continental = 0;
    for (;;) {      /* (again after the Colonizopedia) */
        int16_t population = (int8_t)selected_colony_byte(COLONY_POPULATION);
        if (population <= (int16_t)selected_colonist() && (int8_t)selected_colony_byte(COLONY_POPULATION) >= 0x20) {
            WW(SS, outside_argument, 1);  /* a unit on the tile of a full colony: only the jobs outside */
            forced_outside = 1;
        }
        demotable = call_far_function(specialty_is_expert, 1,
                                      call_far_function(selected_colony_colonist_specialty, 1, selected_colonist())) != 0;
        set_data_word(COLONY_SCREEN_BLINK, 0);
        call_far_function(colony_screen_blink, 0);
        int16_t first = RW(SS, outside_argument) ? FREE_COLONIST : 0, count = RW(SS, outside_argument) ? 6 : JOB_MENU_JOBS;
        current = (int16_t)call_far_function(selected_colony_colonist_job, 1, selected_colonist());
        /* the equipment the colonist has (a pioneer's tools: what he carries), back in the stock
         * while the menu is open */
        for (int16_t cargo = 0; cargo < CARGO_COUNT; cargo++)
            equipment_stock[cargo] = 0;
        int16_t items = (int16_t)call_far_function(job_equipment_cargoes, 2, equipment, (uint16_t)current);
        for (int16_t i = 0; i < items; i++) {
            int16_t cargo = (int16_t)RW(SS, (uint16_t)(equipment + 2 * i));
            if (cargo == TOOLS) {
                uint16_t unit = tile_unit();
                equipment_stock[TOOLS] = (int16_t)(equipment_stock[TOOLS] +
                                                   data_byte((uint16_t)(UNITS + unit * UNIT_SIZE + UNIT_TOOLS)));
            } else if (cargo != 0) {
                equipment_stock[cargo] = (int16_t)(equipment_stock[cargo] + 50);
            }
        }
        add_to_goods(equipment_stock, 1);
        /* what each piece of equipment is offered in: tools in twenties (20 to 100), 50 horses and
           50 muskets */
        for (int16_t cargo = 0; cargo < CARGO_COUNT; cargo++)
            offered[cargo] = 0;
        int16_t tools = (int16_t)data_word((uint16_t)(selected_colony() + COLONY_GOODS + 2 * TOOLS));
        offered[TOOLS] = (uint8_t)call_far_function(clamp, 3, (uint16_t)(tools / 20 * 20), 20, 100);
        offered[HORSES] = 50;
        offered[MUSKETS] = 50;
        int16_t available = 0;
        for (int16_t job = first; job < first + count; job++)
            if (call_far_function(selected_colony_job_availability, 1, (uint16_t)job) || job == current)
                available++;
        /* a continental soldier or dragoon on the tile stays continental */
        continental = 0;
        if ((int8_t)selected_colony_byte(COLONY_POPULATION) <= (int16_t)selected_colonist() &&
            (current == JOB_SOLDIER || current == JOB_DRAGOON)) {
            uint16_t unit = tile_unit();
            uint8_t type = data_byte((uint16_t)(UNITS + unit * UNIT_SIZE + UNIT_TYPE));
            if (type == CONTINENTAL_ARMY || type == CONTINENTAL_CAVALRY)
                continental = 1;
        }
        set_data_word(COLONY_SCREEN_JOB_MENU_OPEN, 1);
        if ((int8_t)selected_colony_byte(COLONY_POPULATION) <= (int16_t)selected_colonist()) {
            AX = tile_unit();
            call_far_function(unit_place_on_tile, 0);
        }
        if (!forced_outside) {
            /* what the colonist makes in each job: on its tile, on the best free tile, indoors */
            if (call_far_function(selected_colony_colonist_tile, 3, selected_colonist(), tile_x, tile_y)) {
                on_tile = 1;
                for (int16_t job = 0; job <= 8; job++) {
                    set_job((uint16_t)job);
                    made_on_tile[job] = (int16_t)call_far_function(selected_colony_tile_production, 4, RW(SS, tile_x),
                                                                   RW(SS, tile_y), tile_job, 0);
                }
            }
            for (int16_t job = 0; job < 0x13; job++) {
                call_far_function(selected_colony_free_colonist_tile, 1, selected_colonist());
                set_job((uint16_t)job);
                uint16_t cargo_slot = (uint16_t)(cargo_of + 2 * job);
                if (job < 9) {
                    WW(SS, cargo_slot, (uint16_t)(job < 8 ? job : FOOD));
                    if (call_far_function(selected_colony_place_colonist_on_best_tile, 2, selected_colonist(), (uint16_t)job))
                        made[job] = 0;
                    else
                        made[job] = (int16_t)data_word(BEST_TILE_PRODUCTION);
                } else {
                    made[job] = (int16_t)call_far_function(selected_colony_colonist_production, 2, selected_colonist(), cargo_slot);
                    if (job == ELDER_STATESMAN) {
                        uint8_t nation = selected_colony_byte(COLONY_NATION);
                        if (call_far_function(nation_has_founding_father, 2, nation, THOMAS_JEFFERSON))
                            made[job] = (int16_t)(made[job] + (made[job] >> 1));
                        nation = selected_colony_byte(COLONY_NATION);
                        if (call_far_function(nation_has_founding_father, 2, nation, THOMAS_PAINE)) {
                            int8_t tax = (int8_t)data_byte((uint16_t)(EUROPEAN_NATIONS + selected_colony_byte(COLONY_NATION) * EUROPEAN_NATION_SIZE +
                                                                      EUROPEAN_NATION_TAX_RATE));
                            made[job] = (int16_t)(made[job] + (int16_t)(tax * made[job]) / 100);
                        }
                        if (call_far_function(current_colony_has_building, 1, NEWSPAPER))
                            made[job] = (int16_t)(made[job] << 1);
                        else if (call_far_function(current_colony_has_building, 1, PRINTING_PRESS))
                            made[job] = (int16_t)(made[job] + (made[job] >> 1));
                    }
                }
            }
        }
        if (on_tile)
            call_far_function(selected_colony_set_tile_worker, 3, RW(SS, tile_x), RW(SS, tile_y), selected_colonist() & 0xff);
        if (current == HARDY_PIONEER) {
            uint16_t goods = (uint16_t)(selected_colony() + COLONY_GOODS + 2 * TOOLS);
            set_data_word(goods, (uint16_t)(data_word(goods) - equipment_stock[TOOLS]));
            equipment_stock[TOOLS] = 0;
        }
        set_job((uint16_t)current);
        int16_t page = 0, pages = 1, per_page = JOB_MENU_JOBS;
        FarPointer font = data_far_pointer(TINY_FONT);
        if (available > 0xd && available > 0x10) {
            pages = 2;
            per_page = 0x10;
        }
        do {
            call_far_function(message_create, 3, 0x800, font.offset, font.segment);
            menu = far_pointer(DX, AX);
            if (!(menu.segment | menu.offset))
                goto end;
            set_far_byte(menu, 0xa, (uint8_t)(far_byte(menu, 0xa) | 1));
            WW(menu.segment, (uint16_t)(menu.offset + 0x22), 8);
            call_far_function(message_set_width, 3, menu.offset, menu.segment, 0xbe);
            /* the title: "<label> <expert name> (<job>):" */
            WB(SS, text, 0);
            call_far_function(text_append_table_string, 2, text, data_word(LABEL_JOB_MENU_TITLE));
            int16_t specialty = (int16_t)call_far_function(selected_colony_colonist_specialty, 1, selected_colonist());
            call_far_function(text_append_space, 1, text);
            if (specialty == NO_SPECIALTY)
                specialty = FREE_COLONIST;
            call_far_function(text_append_table_string, 2, text,
                              data_word((uint16_t)(JOBS + specialty * JOB_SIZE + JOB_EXPERT_NAME)));
            int16_t job_now = (int16_t)call_far_function(selected_colony_colonist_job, 1, selected_colonist());
            if (job_now != specialty && job_now != FREE_COLONIST) {
                call_far_function(text_append_open_parenthesis, 1, text);
                call_far_function(text_append_table_string, 2, text, data_word((uint16_t)(JOBS + job_now * JOB_SIZE + JOB_NAME)));
                call_far_function(text_append_close_parenthesis, 1, text);
            }
            call_far_function(text_append_colon, 1, text);
            call_far_function(message_add_line, 4, menu.offset, menu.segment, text, SS);
            /* the page's first job */
            int16_t job = first;
            for (int16_t skip = (int16_t)(page * per_page); skip > 0; skip--) {
                while (!call_far_function(selected_colony_job_availability, 1, (uint16_t)job) && job != current)
                    job++;
                job++;
            }
            while (!call_far_function(selected_colony_job_availability, 1, (uint16_t)job) && job != current)
                job++;
            int16_t left = per_page;
            if (pages > 1 && page > 0) {
                call_far_function(string_table_entry_far, 1, data_word(LABEL_MORE));
                call_far_function(message_add_element, 5, menu.offset, menu.segment, AX, DX, JOB_MENU_OTHER_PAGE);
            }
            if (demotable && page == 0 && !RW(SS, outside_argument)) {
                call_far_function(string_table_entry_far, 1, data_word(LABEL_DEMOTE));
                call_far_function(message_add_element, 5, menu.offset, menu.segment, AX, DX, JOB_MENU_DEMOTE);
            }
            if (RW(SS, outside_argument) && page == 0 && current < first) {
                /* the job it has now, inside the colony */
                WB(SS, text, 0);
                call_far_function(text_append_table_string, 2, text, data_word((uint16_t)(JOBS + current * JOB_SIZE + JOB_NAME)));
                call_far_function(message_add_element, 5, menu.offset, menu.segment, text, SS, (uint16_t)(current + 1));
                if ((int16_t)RW(SS, shown_specialty) == current)
                    call_far_function(message_element_set_highlighted, 4, menu.offset, menu.segment, (uint16_t)(current + 1), 1);
                call_far_function(message_select_element, 3, menu.offset, menu.segment, (uint16_t)(current + 1));
            }
            do {
                int16_t availability = (int16_t)call_far_function(selected_colony_job_availability, 1, (uint16_t)job);
                if (job == current)
                    availability = -2;
                if (availability != 0) {
                    WB(SS, text, 0);
                    call_far_function(text_append_table_string, 2, text, data_word((uint16_t)(JOBS + job * JOB_SIZE + JOB_NAME)));
                    call_far_function(crt_strcat, 2, text, PRODUCTION_MENU_SEPARATOR_2);
                    if (job < 0x13 && job != EXPERT_TEACHER) {
                        call_far_function(crt_strcat, 2, text, JOB_MENU_EQUALS);
                        if (on_tile && job <= 8) {
                            call_far_function(text_append_number, 3, text, SS, (uint16_t)made_on_tile[job]);
                            call_far_function(crt_strcat, 2, text, JOB_MENU_SLASH);
                        }
                        call_far_function(text_append_number, 3, text, SS, (uint16_t)made[job]);
                        call_far_function(text_append_space, 1, text);
                        call_far_function(text_append_table_string, 2, text,
                                          data_word((uint16_t)(CARGO_NAMES + 2 * (int16_t)RW(SS, (uint16_t)(cargo_of + 2 * job)))));
                    }
                    items = (int16_t)call_far_function(job_equipment_cargoes, 2, equipment, (uint16_t)job);
                    if (items >= 0 && job != current) {
                        for (int16_t i = 0; i < items; i++) {
                            int16_t cargo = (int16_t)RW(SS, (uint16_t)(equipment + 2 * i));
                            call_far_function(text_append_space, 1, text);
                            call_far_function(text_append_open_parenthesis, 1, text);
                            call_far_function(text_append_number, 3, text, SS, offered[cargo]);
                            call_far_function(text_append_space, 1, text);
                            call_far_function(string_table_entry_far, 1, data_word((uint16_t)(CARGO_NAMES + 2 * cargo)));
                            call_far_function(crt_far_strcat, 4, text, SS, AX, DX);
                            call_far_function(text_append_close_parenthesis, 1, text);
                        }
                    }
                    uint16_t line = (uint16_t)(job + 1);
                    call_far_function(message_add_element, 5, menu.offset, menu.segment, text, SS, line);
                    int16_t own = (int16_t)call_far_function(selected_colony_colonist_specialty, 1, selected_colonist());
                    WW(SS, shown_specialty, (uint16_t)own);
                    if (availability == -1)
                        call_far_function(message_element_set_disabled, 4, menu.offset, menu.segment, line, 1);
                    else if (job == own || (job == JOB_DRAGOON && own == JOB_SOLDIER))
                        call_far_function(message_element_set_highlighted, 4, menu.offset, menu.segment, line, 1);
                    if (job == current)
                        call_far_function(message_select_element, 3, menu.offset, menu.segment, line);
                    left--;
                }
                job++;
            } while (left > 0 && job < JOB_MENU_JOBS);
            if (pages > 1 && page == 0) {
                call_far_function(string_table_entry_far, 1, data_word(LABEL_MORE));
                call_far_function(message_add_element, 5, menu.offset, menu.segment, AX, DX, JOB_MENU_OTHER_PAGE);
            }
            set_data_word(MESSAGE_HELP_AVAILABLE, 1);
            choice = (int16_t)call_far_function(message_run, 2, menu.offset, menu.segment);
            call_far_function_popping(memory_free, 2, menu.offset, menu.segment);
            menu = far_pointer(0, 0);
            if (choice == JOB_MENU_OTHER_PAGE)
                page = (int16_t)(1 - page);
            if (data_word(MESSAGE_HELP_REQUESTED) && choice == JOB_MENU_DEMOTE)
                choice = JOB_MENU_OTHER_PAGE;
        } while (choice == JOB_MENU_OTHER_PAGE);
        if (data_word(MESSAGE_HELP_REQUESTED)) {
            set_data_word(MESSAGE_HELP_REQUESTED, 0);
            if (choice > 0) {
                add_to_goods(equipment_stock, -1);
                call_far_function(pedia_show_job, 1, (uint16_t)(choice - 1));
                call_far_function(colony_screen_reload, 0);
                continue;
            }
        }
        break;
    }
    add_to_goods(equipment_stock, -1);
    set_data_word(COLONY_SCREEN_JOB_MENU_OPEN, 0);
    if (choice == JOB_MENU_DEMOTE) {
        call_far_function(message_set_table_string, 2, 0,
                          data_word((uint16_t)(JOBS + (int16_t)RW(SS, shown_specialty) * JOB_SIZE + JOB_EXPERT_NAME)));
        if (call_far_function(message_show_with_advisor, 2, DEMOTE_SECTION, 5) == 1)
            call_far_function(selected_colony_set_colonist_specialty, 2, selected_colonist(), NO_SPECIALTY);
        chosen = current;
    } else if (choice > 0) {
        chosen = (int16_t)(choice - 1);
        if (call_far_function(selected_colony_approve_job_change, 2, selected_colonist(), (uint16_t)chosen) == 0 &&
            current >= 9 && chosen < 9)
            call_far_function(selected_colony_place_colonist_on_best_tile, 2, selected_colonist(), (uint16_t)chosen);
    } else {
        chosen = current;
        set_job((uint16_t)current);
    }
    if (continental && (chosen == JOB_SOLDIER || chosen == JOB_DRAGOON)) {
        uint16_t unit = tile_unit();
        set_data_byte((uint16_t)(UNITS + unit * UNIT_SIZE + UNIT_TYPE),
                      chosen == JOB_SOLDIER ? CONTINENTAL_ARMY : CONTINENTAL_CAVALRY);
    }
    call_far_function(colony_screen_redraw_and_check_shortage, 0);
    if (chosen >= FREE_COLONIST)
        set_data_word(COLONY_SCREEN_JOINED_COLONIST, 0xffff);
end:
    set_data_word(COLONY_SCREEN_JOB_MENU_OPEN, 0);
    SP = saved;
    return_nothing();
}
