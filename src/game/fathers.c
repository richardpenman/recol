/* The founding fathers and the liberty bells (overlay 06): the bells a nation's colonies make
 * bring the founding father being elected into the Continental Congress; then the next one is
 * chosen among one candidate per category (the human player chooses, a computer player takes the
 * category with the most fathers left). Each father's effect begins when he joins. After the
 * declaration of independence the bells bring the foreign intervention instead.
 *
 * The election menu, the Continental Congress's picture and the messages wait for the human
 * player: those calls are not checked (LIFTED_FAR_CHECKED_WHEN), the computer players' are. */
#include "fathers.h"

/* ---- the fathers ---- */

/* Sets or clears the nation's bit of the father. */
LIFTED_FAR(nation_set_founding_father) /* void (int nation, int father, int joined) */
{
    int16_t nation = (int16_t)arg_far(0), father = (int16_t)arg_far(1);
    uint16_t bits = (uint16_t)(nation_field(nation, EUROPEAN_NATION_FATHERS) + (father >> 3));
    uint8_t bit = (uint8_t)(1 << (father & 7));
    if (arg_far(2))
        set_data_byte(bits, (uint8_t)(data_byte(bits) | bit));
    else
        set_data_byte(bits, (uint8_t)(data_byte(bits) & ~bit));
    return_void();
}

LIFTED_FAR(nation_lacks_founding_father) /* int (int nation, int father) */
{
    PUSH(BP);
    BP = SP;
    int joined = has_father((int16_t)frame_arg(0), (int16_t)frame_arg(1));
    BP = POP();
    return_word(!joined);
}

/* The era of the fathers' weights: 0 before 1600, 1 to 1699, 2 from 1700. */
static int16_t father_era(void)
{
    int16_t year = (int16_t)data_word(YEAR);
    return (int16_t)((year >= 1600) + (year >= 1700));
}

LIFTED_FAR(founding_father_era) /* int (void) */
{
    return_word((uint16_t)father_era());
}

/* The fathers of the category not yet in the nation's Congress who may come in this era (a
 * weight above 0). */
static void count_available_fathers_body(void)
{
    int16_t nation = frame_int(0);
    uint8_t category = (uint8_t)frame_arg(1);
    int16_t count = 0;
    for (int16_t father = 0; father < FOUNDING_FATHER_COUNT; father++)
        if (!has_father(nation, father) && father_category(father) == category &&
            father_weight(father, (int16_t)CALLF0(founding_father_era)))
            count++;
    return_word((uint16_t)count);
}

LIFTED_FAR(nation_count_available_fathers) /* int (int nation, int category) */
{
    frame_enter(4 + 2);
    count_available_fathers_body();
    frame_leave();
}

/* The fathers of the category in the nation's Congress. */
LIFTED_FAR(nation_count_fathers_in_category) /* int (int nation, int category) */
{
    frame_enter(4);
    int16_t nation = frame_int(0);
    uint8_t category = (uint8_t)frame_arg(1);
    int16_t count = 0;
    for (int16_t father = 0; father < FOUNDING_FATHER_COUNT; father++)
        if (has_father(nation, father) && father_category(father) == category)
            count++;
    frame_leave();
    return_word((uint16_t)count);
}

/* The father's name for a number past the fathers: "Independence" (the sixth category's name),
 * a space and the number less 24, written to the text (near). */
LIFTED_FAR(founding_father_independence_name) /* void (int number, char *text) */
{
    frame_enter(2);
    uint16_t text = frame_arg(1);
    WB(DS, text, 0);
    CALLF(text_append_table_string, text, data_word(FATHER_CATEGORY_INDEPENDENCE_NAME));
    CALLF(text_append_space, frame_arg(1));
    CALLF(text_append_number, frame_arg(1), DS, (uint16_t)(frame_arg(0) - 24));
    frame_leave();
    return_void();
}

/* The category with the most fathers who may come (the last of equals), 5 when all 25 joined. */
static int16_t category_with_most_fathers_left(int16_t nation)
{
    if (data_byte(nation_field(nation, EUROPEAN_NATION_FATHER_COUNT)) >= FOUNDING_FATHER_COUNT)
        return 5;
    int16_t best = -1, most = -1;
    for (int16_t category = 0; category < 5; category++) {
        int16_t count = (int16_t)CALLF(nation_count_available_fathers, U16(nation), U16(category));
        if (count >= most) {
            most = count;
            best = category;
        }
    }
    return best;
}

LIFTED_FAR(nation_category_with_most_fathers_left) /* int (int nation) */
{
    frame_enter(8);
    int16_t category = category_with_most_fathers_left(frame_int(0));
    frame_leave();
    return_word((uint16_t)category);
}

/* ---- the Continental Congress ---- */

/* The portraits of the nation's fathers (CC-nn.SS), in the Congress's order, on the screen. */
static void draw_fathers_body(void)
{
    enum { SHEET = 4, SHEET_SEGMENT = 2, NAME = 0x54, FATHER = 0x56, I = 0x58 };
    slw(SHEET_SEGMENT, 0);
    slw(SHEET, 0);
    for (slw(I, 0); li(I) < FOUNDING_FATHER_COUNT; lw_add(I, 1)) {
        slw(FATHER, data_byte((uint16_t)(FATHER_DISPLAY_ORDER + lw(I))));
        if (!has_father(frame_int(0), li(FATHER)))
            continue;
        CALLF(crt_strcpy, lea(NAME), CONGRESS_SPRITE_PREFIX);
        if (li(FATHER) < 10)
            CALLF(crt_strcat, lea(NAME), CONGRESS_SPRITE_ZERO);
        CALLF(text_append_number, lea(NAME), SS, lw(FATHER));
        CALLF0(sprite_arena_reset);
        BX = lea(NAME);
        AX = 0;
        CALLF0(sprite_arena_load_sheet);
        slw(SHEET, AX);
        slw(SHEET_SEGMENT, DX);
        if (DX | AX) {
            FarPointer sheet = far_pointer(lw(SHEET_SEGMENT), lw(SHEET));
            uint16_t height = far_word(sheet, 0x48);
            DX = far_word(sheet, 0x46);
            AX = 1;
            BX = SCREEN_SURFACE;
            call_far_function_popping(sprite_draw_scaled, 4, 0x64, height, sheet.offset, sheet.segment);
        }
    }
}

LIFTED_FAR(continental_congress_draw_fathers) /* void (int nation) */
{
    frame_enter(0x58);
    draw_fathers_body();
    frame_leave();
    return_void();
}

/* The Continental Congress (CCBKGD.PIK with the fathers' portraits): with a father (not -1), the
 * picture without him, then with him (faded in); until a key or a click. */
static void congress_show_body(void)
{
    enum { PALETTE = 0x300 };
    int16_t nation = frame_int(0), father = frame_int(1);
    set_data_word(PALETTE_CYCLING, 0);
    if (!CALLF(picture_load, CONGRESS_PICTURE_NAME, SURFACE_ARGS(BACKGROUND_SURFACE), 0, lea(PALETTE), SS)) {
        CALLF0(screen_clear);
        call_far_function_popping(palette_set, 2, lea(PALETTE), SS);
        AX = 0;
        DX = 0;
        BX = 0x140;
        call_far_function_popping(surface_copy_rectangle, 9, 0xc8, SURFACE_ARGS(SCREEN_SURFACE),
                                  SURFACE_ARGS(BACKGROUND_SURFACE));
        if (father >= 0)
            CALLF(nation_set_founding_father, U16(nation), U16(father), 0);
        CALLF(continental_congress_draw_fathers, U16(nation));
        AX = 0;
        DX = 0;
        BX = 0;
        call_far_function_popping(screen_show_rectangle, 3, 0xc8, 0x140, 0);
        if (father >= 0) {
            CALLF(nation_set_founding_father, U16(nation), U16(father), 1);
            CALLF(continental_congress_draw_fathers, U16(nation));
            CALLF(screen_show_bytes, 8);
        }
        CALLF0(wait_for_key_or_click);
        CALLF0(screen_clear);
        call_far_function_popping(palette_set, 2, 0xfc00, 0xa000);
    }
    /* (the palette cycles again unless the header's flag 0x100 holds it) */
    set_data_word(PALETTE_CYCLING, !(data_byte(HEADER_FLAGS_HIGH) & 1));
    CALLF0(sprite_arena_reload);
}

LIFTED_FAR_UNCHECKED(continental_congress_show) /* void (int nation, int father) */
{
    frame_enter(0x300);
    congress_show_body();
    frame_leave();
    return_void();
}

/* ---- a father joins ---- */

/* The father joins the nation's Congress (a negative father: none, the message names
 * "Independence n"): the human player sees the news (FREEDOM), the Congress and the father's
 * page of the Colonizopedia. His effect begins at once: Jakob Fugger lifts the boycotts, Sieur
 * de La Salle gives the colonies of 3 and more a stockade, John Paul Jones a frigate in Europe,
 * Pocahontas calms the natives, Simon Bolivar adds 20% to the rebels, Jean de Brebeuf makes the
 * missions Jesuit, Bartolome de las Casas frees the converts, Francisco Coronado shows the
 * colonies' surroundings, William Brewster clears the criminals and servants from the docks. */
static void add_founding_father_body(void)
{
    enum { TEXT = 0x50, ALARM = 0x56, SAVED_COLONY = 0x58, I = 0x5a, SPECIALTY = 0x5c, J = 0x5e, COLONY = 0x60 };
    int16_t nation = frame_int(0), father = frame_int(1);
    slw(SAVED_COLONY, data_word(SELECTED_COLONY));
    CALLF(european_nation_select, U16(nation));
    if (father >= 0) {
        CALLF(nation_set_founding_father, U16(nation), U16(father), 1);
        set_table_string(1, father_name(father));
        if ((int8_t)data_byte((uint16_t)(FATHER_FIRST_NATION + father)) < 0)
            set_data_byte((uint16_t)(FATHER_FIRST_NATION + father), (uint8_t)nation);
    } else {
        CALLF(founding_father_independence_name, U16(nation), lea(TEXT));
        CALLF(message_set_string, 1, lea(TEXT), SS);
    }
    if (is_human(nation) && father >= 0) {
        set_table_string(0, father_name(father));
        set_table_string(1, CALLF(nation_adjective, U16(nation)));
        CALLF(music_change_mood, 3);
        show_game_message(FREEDOM_SECTION);
        CALLF(continental_congress_show, U16(nation), U16(father));
        CALLF(pedia_show_father, U16(father));
        CALLF0(screen_redraw_all);
    }
    uint16_t record = data_word(SELECTED_EUROPEAN_NATION_RECORD);
    set_data_byte((uint16_t)(record + EUROPEAN_NATION_FATHER_COUNT),
                  (uint8_t)(data_byte((uint16_t)(record + EUROPEAN_NATION_FATHER_COUNT)) + 1));
    set_data_word((uint16_t)(record + EUROPEAN_NATION_FATHER_ELECTED), 0xffff);
    if (father == JAKOB_FUGGER)
        set_data_word((uint16_t)(record + EUROPEAN_NATION_BOYCOTTS), 0);
    if (father == SIEUR_DE_LA_SALLE)
        for (slw(I, 0); (int16_t)data_word(COLONY_COUNT) > li(I); lw_add(I, 1)) {
            CALLF(colony_select, lw(I));
            uint16_t colony = data_word(SELECTED_COLONY_RECORD);
            if (data_byte((uint16_t)(colony + COLONY_NATION)) == (uint8_t)nation &&
                (int8_t)data_byte((uint16_t)(colony + COLONY_POPULATION)) >= 3)
                CALLF(selected_colony_set_building, STOCKADE, 1);
        }
    if (father == JOHN_PAUL_JONES) {
        /* (a frigate in Europe, bound for the nation's landing place) */
        uint16_t europe = (uint16_t)(nation - 24);
        slw(J, CALLF(unit_create, FRIGATE, U16(nation), europe, europe));
        int16_t unit = li(J);
        if (unit >= 0) {
            set_unit_byte(unit, UNIT_ORDERS, ORDERS_NONE);
            set_unit_byte(unit, UNIT_GOTO_X, data_byte(nation_field(nation, EUROPEAN_NATION_LANDING_X)));
            set_unit_byte(unit, UNIT_GOTO_Y, data_byte(nation_field(nation, EUROPEAN_NATION_LANDING_Y)));
            set_unit_byte(unit, UNIT_UNKNOWN_16, 0);
        }
    }
    if (father == POCAHONTAS) {
        /* every tribe's alarm at the nation back to 0, every village's too */
        for (slw(I, 0); li(I) < 8; lw_add(I, 1)) {
            CALLF(tribe_select, lw(I));
            slw(ALARM, -(int16_t)data_word((uint16_t)(data_word(SELECTED_TRIBE_RECORD) + TRIBE_ALARM + nation * 2)));
            if (li(ALARM) < 0)
                CALLF(tribe_change_alarm, lw(I), U16(nation), lw(ALARM), 0);
        }
        for (slw(I, 0); (int16_t)data_word(VILLAGE_COUNT) > li(I); lw_add(I, 1)) {
            CALLF(village_select, lw(I));
            set_data_word((uint16_t)(data_word(SELECTED_VILLAGE_RECORD) + VILLAGE_ALARM + nation * 2), 0);
        }
    }
    if (father == SIMON_BOLIVAR && is_human(nation)) {
        int16_t percent = (int16_t)(data_word(REBEL_PERCENT) + 20);
        set_data_word(REBEL_PERCENT, (uint16_t)(percent > 100 ? 100 : percent));
    }
    if (father == JEAN_DE_BREBEUF)
        for (slw(I, 0); (int16_t)data_word(VILLAGE_COUNT) > li(I); lw_add(I, 1)) {
            CALLF(village_select, lw(I));
            uint16_t mission = (uint16_t)(data_word(SELECTED_VILLAGE_RECORD) + VILLAGE_MISSION);
            if ((int8_t)data_byte(mission) >= 0 && (data_byte(mission) & 0x0f) == nation)
                set_data_byte(mission, (uint8_t)(data_byte(mission) | VILLAGE_MISSION_JESUIT));
        }
    if (father == BARTOLOME_DE_LAS_CASAS) {
        /* the converts become free colonists: the units, then the colonists in the colonies */
        for (slw(J, 0); (int16_t)data_word(UNIT_COUNT) > li(J); lw_add(J, 1)) {
            int16_t unit = li(J);
            if ((unit_byte(unit, UNIT_NATION) & 0x0f) == (uint8_t)nation && unit_type_of(unit) == COLONIST &&
                unit_byte(unit, UNIT_SPECIALTY) == INDIAN_CONVERT)
                set_unit_byte(unit, UNIT_SPECIALTY, NO_SPECIALTY);
        }
        for (slw(I, 0); (int16_t)data_word(COLONY_COUNT) > li(I); lw_add(I, 1)) {
            CALLF(colony_select, lw(I));
            if (data_byte((uint16_t)(data_word(SELECTED_COLONY_RECORD) + COLONY_NATION)) != (uint8_t)nation)
                continue;
            for (slw(J, 0);
                 (int8_t)data_byte((uint16_t)(data_word(SELECTED_COLONY_RECORD) + COLONY_POPULATION)) > li(J);
                 lw_add(J, 1)) {
                slw(SPECIALTY, CALLF(selected_colony_colonist_specialty, lw(J)));
                if (lw(SPECIALTY) == INDIAN_CONVERT)
                    CALLF(selected_colony_set_colonist_specialty, lw(J), NO_SPECIALTY);
            }
        }
    }
    if (father == FRANCISCO_CORONADO)
        for (slw(COLONY, 0); (int16_t)data_word(COLONY_COUNT) > li(COLONY); lw_add(COLONY, 1)) {
            CALLF(colony_select, lw(COLONY));
            CALLF(colony_reveal_area, lw(COLONY), U16(nation));
        }
    if (father == WILLIAM_BREWSTER)
        for (slw(I, 0); li(I) < DOCK_RECRUIT_COUNT; lw_add(I, 1)) {
            uint16_t recruit = (uint16_t)(nation_field(nation, EUROPEAN_NATION_DOCK_RECRUITS) + lw(I));
            if (data_byte(recruit) == INDENTURED_SERVANT || data_byte(recruit) == PETTY_CRIMINAL)
                set_data_byte(recruit, NO_SPECIALTY);
        }
    CALLF(colony_select, lw(SAVED_COLONY));
    CALLF(map_view_redraw, 1);
}

static int father_shown(int16_t nation, int16_t father) { return father >= 0 && is_human(nation); }

LIFTED_FAR_CHECKED_WHEN(nation_add_founding_father, !father_shown((int16_t)arg_far(0), (int16_t)arg_far(1)))
/* void (int nation, int father) */
{
    frame_enter(0x60 + 2);
    add_founding_father_body();
    frame_leave();
    return_void();
}

/* ---- the election ---- */

/* The next father to be elected: one candidate per category, drawn by the weights of the era
 * among the fathers not yet in. The human player chooses among them (WHICHFREEDOM; F1 shows the
 * candidate's page of the Colonizopedia); a computer player takes the candidate of the category
 * with the most fathers left. */
static void choose_next_father_body(void)
{
    enum {
        CATEGORIES = 2, TEXT = 0x52, ERA = 0x54, CATEGORY_CHOSEN = 0x56, CHOICE = 0x58,
        MENU_SEGMENT = 0x5c, MENU = 0x5e, ROLL = 0x62, TOTAL = 0x64, CANDIDATE = 0x66,
        CATEGORY = 0x68, FATHER = 0x6a,
        CANDIDATES = 0x74,  /* a word per category (and past them, FATHER: "category" 5's) */
    };
    int16_t nation = frame_int(0);
    slw(MENU_SEGMENT, 0);
    slw(MENU, 0);
    CALLF(european_nation_select, U16(nation));
    slw(ERA, CALLF0(founding_father_era));
    slw(CATEGORIES, 0);
    for (slw(CATEGORY, 0); li(CATEGORY) < 5; lw_add(CATEGORY, 1)) {
        uint16_t candidate = (uint16_t)(lea(CANDIDATES) + 2 * lw(CATEGORY));
        WW(SS, candidate, 0xffff);
        slw(TOTAL, 0);
        if (!CALLF(nation_count_available_fathers, U16(nation), lw(CATEGORY)))
            continue;
        lw_add(CATEGORIES, 1);
        for (slw(FATHER, 0); li(FATHER) < FOUNDING_FATHER_COUNT; lw_add(FATHER, 1))
            if (!has_father(nation, li(FATHER)) && father_category(li(FATHER)) == (uint8_t)lw(CATEGORY))
                lw_add(TOTAL, father_weight(li(FATHER), li(ERA)));
        slw(ROLL, CALLF(random_between, 1, lw(TOTAL)));
        slw(CANDIDATE, -1);
        for (slw(FATHER, 0); li(CANDIDATE) < 0; lw_add(FATHER, 1)) {
            if (li(FATHER) >= FOUNDING_FATHER_COUNT)
                break;
            if (!has_father(nation, li(FATHER)) && father_category(li(FATHER)) == (uint8_t)lw(CATEGORY)) {
                lw_add(ROLL, -father_weight(li(FATHER), li(ERA)));
                if (li(ROLL) <= 0)
                    slw(CANDIDATE, lw(FATHER));
            }
        }
        WW(SS, candidate, lw(CANDIDATE));
    }
    uint16_t chosen = CALLF(nation_category_with_most_fathers_left, U16(nation));
    slw(CATEGORY_CHOSEN, chosen);
    if (is_human(nation)) {
        if (!lw(CATEGORIES))
            goto done;
        CALLF(music_change_mood, 3);
        for (;;) {
            FarPointer menu = load_game_message(WHICH_FREEDOM_SECTION);
            slw(MENU, menu.offset);
            slw(MENU_SEGMENT, menu.segment);
            if (far_pointer_is_null(menu))
                goto done;
            set_far_word(menu, 0x22, 8);
            if (lw(CATEGORIES))
                for (slw(CATEGORY, 0); li(CATEGORY) < 5; lw_add(CATEGORY, 1)) {
                    if (!CALLF(nation_count_available_fathers, U16(nation), lw(CATEGORY)))
                        continue;
                    /* "Thomas Paine (Political Adviser)" */
                    WB(SS, lea(TEXT), 0);
                    uint16_t father = RW(SS, (uint16_t)(lea(CANDIDATES) + 2 * lw(CATEGORY)));
                    CALLF(text_append_table_string, lea(TEXT), father_name((int16_t)father));
                    CALLF(text_append_space, lea(TEXT));
                    CALLF(text_append_open_parenthesis, lea(TEXT));
                    CALLF(text_append_table_string, lea(TEXT),
                          data_word((uint16_t)(FATHER_CATEGORY_NAMES + 2 * lw(CATEGORY))));
                    CALLF(text_append_space, lea(TEXT));
                    CALLF(text_append_table_string, lea(TEXT), data_word(LABEL_ADVISER));
                    CALLF(text_append_close_parenthesis, lea(TEXT));
                    CALLF(message_add_element, lw(MENU), lw(MENU_SEGMENT), lea(TEXT), SS, lw(CATEGORY) + 1);
                }
            set_data_word(MESSAGE_HELP_AVAILABLE, 1);
            /* (the original leaves message_run's arguments on the stack) */
            PUSH(lw(MENU_SEGMENT));
            PUSH(lw(MENU));
            slw(CHOICE, call_far_function(message_run, 0));
            call_far_function_popping(memory_free, 2, lw(MENU), lw(MENU_SEGMENT));
            slw(MENU_SEGMENT, 0);
            slw(MENU, 0);
            if (li(CHOICE) <= 0)
                continue;
            chosen = (uint16_t)(lw(CHOICE) - 1);
            slw(CATEGORY_CHOSEN, chosen);
            if (!data_word(MESSAGE_HELP_REQUESTED))
                break;
            CALLF(pedia_show_father, RW(SS, (uint16_t)(lea(CANDIDATES) + 2 * chosen)));
            CALLF0(screen_redraw_all);
        }
    }
    set_data_word(selected_nation_field(EUROPEAN_NATION_FATHER_ELECTED),
                  RW(SS, (uint16_t)(lea(CANDIDATES) + 2 * chosen)));
done:
    if (lw(MENU_SEGMENT) | lw(MENU))
        call_far_function_popping(memory_free, 2, lw(MENU), lw(MENU_SEGMENT));
}

LIFTED_FAR_CHECKED_WHEN(nation_choose_next_father, !is_human((int16_t)arg_far(0))) /* void (int nation) */
{
    frame_enter(0x74 + 2);
    choose_next_father_body();
    frame_leave();
    return_void();
}

/* ---- the liberty bells ---- */

/* The bells the next father needs: 8 times (difficulty + 3) * 2 for a human player, 14 -
 * difficulty for a computer player, half as much again from 1600, 1650, 1700 and 1750; times the
 * fathers in plus 1, plus 1 (halved for the first). After the declaration of independence:
 * those the intervention needs, 2000 + 1500 per difficulty level. */
static int16_t liberty_bells_needed(int16_t nation)
{
    uint8_t difficulty = data_byte(DIFFICULTY);
    int16_t bells = (int16_t)(is_human(nation) ? (difficulty + 3) * 2 : 14 - difficulty);
    bells = (int16_t)(bells << 3);
    int16_t year = (int16_t)data_word(YEAR);
    if (year >= 1600)
        bells = (int16_t)(bells + (bells >> 1));
    if (year >= 1650)
        bells = (int16_t)(bells + (bells >> 1));
    if (year >= 1700)
        bells = (int16_t)(bells + (bells >> 1));
    if (year >= 1750)
        bells = (int16_t)(bells + (bells >> 1));
    uint8_t fathers = data_byte(nation_field(nation, EUROPEAN_NATION_FATHER_COUNT));
    int16_t needed = (int16_t)((int16_t)(fathers + 1) * bells + 1);
    if (fathers == 0)
        needed = (int16_t)(needed >> 1);
    if (header_flag(HEADER_FLAG_INDEPENDENCE))
        needed = (int16_t)(difficulty * 1500 + 2000);
    return needed;
}

LIFTED_FAR(nation_liberty_bells_needed) /* int (int nation) */
{
    return_word((uint16_t)liberty_bells_needed((int16_t)arg_far(0)));
}

/* The bells the nation's colonies made: toward the next father (chosen first if none is being
 * elected), who joins when they are enough. After the declaration, toward the intervention
 * instead (the hint AMBUSHHINT and CONSIDER shown once): when they are enough, the intervening
 * nation declares war on the King. */
static void add_liberty_bells_body(void)
{
    int16_t nation = frame_int(0), bells = frame_int(1);
    CALLF(european_nation_select, U16(nation));
    uint16_t record = data_word(SELECTED_EUROPEAN_NATION_RECORD);
    uint16_t toward = (uint16_t)(record + EUROPEAN_NATION_BELLS_TOWARD_FATHER);
    set_data_word(toward, (uint16_t)(data_word(toward) + bells));
    set_data_word((uint16_t)(record + EUROPEAN_NATION_BELLS),
                  (uint16_t)(data_word((uint16_t)(record + EUROPEAN_NATION_BELLS)) + bells));
    if (!header_flag(HEADER_FLAG_INDEPENDENCE) &&
        (int16_t)data_word((uint16_t)(record + EUROPEAN_NATION_FATHER_ELECTED)) < 0) {
        CALLF(nation_choose_next_father, U16(nation));
    }
    if (header_flag(HEADER_FLAG_INDEPENDENCE) && !header_flag(HEADER_FLAG_INTERVENTION | HEADER_FLAG_AMBUSH_HINT) &&
        (int16_t)data_word(selected_nation_field(EUROPEAN_NATION_BELLS_TOWARD_FATHER)) > bells) {
        CALLF(message_set_country_name, 0, 1, data_word(INTERVENTION_NATION));
        set_message_number(0, (int16_t)CALLF(nation_liberty_bells_needed, U16(nation)));
        show_advisor(AMBUSH_HINT_SECTION, 1);
        show_advisor(CONSIDER_SECTION, 1);
        set_data_word(HEADER_FLAGS, data_word(HEADER_FLAGS) | HEADER_FLAG_AMBUSH_HINT);
    }
    int16_t needed = (int16_t)CALLF(nation_liberty_bells_needed, U16(nation));
    record = data_word(SELECTED_EUROPEAN_NATION_RECORD);
    if (needed > (int16_t)data_word((uint16_t)(record + EUROPEAN_NATION_BELLS_TOWARD_FATHER)))
        return;
    if (header_flag(HEADER_FLAG_INDEPENDENCE)) {
        if (header_flag(HEADER_FLAG_INTERVENTION))
            return;
        CALLF0(intervention_declare_war);
    } else {
        int16_t father = (int16_t)data_word((uint16_t)(record + EUROPEAN_NATION_FATHER_ELECTED));
        if (father >= 0)
            CALLF(nation_add_founding_father, U16(nation), U16(father), 0);
    }
    set_data_word(selected_nation_field(EUROPEAN_NATION_BELLS_TOWARD_FATHER), 0);
}

/* Whether adding the bells waits for the player: the human player's election or a father
 * joining, or anything after the declaration. */
static int bells_quiet(int16_t nation, int16_t bells)
{
    if (header_flag(HEADER_FLAG_INDEPENDENCE))
        return 0;
    if (!is_human(nation))
        return 1;
    int16_t elected = (int16_t)data_word(nation_field(nation, EUROPEAN_NATION_FATHER_ELECTED));
    int16_t toward = (int16_t)(data_word(nation_field(nation, EUROPEAN_NATION_BELLS_TOWARD_FATHER)) + bells);
    return elected >= 0 && toward < liberty_bells_needed(nation);
}

LIFTED_FAR_CHECKED_WHEN(nation_add_liberty_bells, bells_quiet((int16_t)arg_far(0), (int16_t)arg_far(1)))
/* void (int nation, int bells) */
{
    frame_enter(0);
    add_liberty_bells_body();
    frame_leave();
    return_void();
}
