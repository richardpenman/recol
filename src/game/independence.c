/* Independence (overlay 06): the rebels' sentiment, the King's Royal Expeditionary Force, the
 * war of succession that leaves the New World to three nations, the declaration of independence
 * (the other Europeans withdraw, the King's nation becomes the Tories), the Continental Army,
 * the Tory uprisings, the King's landings, the foreign intervention and the mercenaries.
 *
 * Most of these show the news to the human player and wait for a key: those calls are not checked
 * (LIFTED_FAR_UNCHECKED, or LIFTED_FAR_CHECKED_WHEN when the quiet cases can be told at the
 * entry); the parts they use are. The REF_UNIT_COUNTS, INTERVENTION_UNIT_COUNTS and
 * MERCENARY_FORCE hold 4 words each: regulars (or soldiers), cavalry (dragoons), men-of-war,
 * artillery (war_unit_type gives each kind's unit type for a nation). */
#include "fathers.h"

/* The kinds of the forces' words. */
enum { FORCE_REGULARS, FORCE_CAVALRY, FORCE_MEN_OF_WAR, FORCE_ARTILLERY };
static inline uint16_t force_word(uint16_t force, int kind) { return (uint16_t)(force + 2 * kind); }
static inline int16_t force_count(uint16_t force, int kind) { return (int16_t)data_word(force_word(force, kind)); }
static inline void force_add(uint16_t force, int kind, int n)
{
    set_data_word(force_word(force, kind), (uint16_t)(force_count(force, kind) + n));
}

static inline void set_player_control(int16_t nation, uint8_t control)
{
    set_data_byte((uint16_t)(player_record(nation) + PLAYER_CONTROL), control);
}
static inline uint16_t selected_colony_name(void) { return (uint16_t)(selected_colony() + COLONY_NAME); }
static inline int16_t tory_nation(void) { return (int16_t)data_word(TORY_NATION); }
static inline int16_t player_nation(void) { return (int16_t)data_word(PLAYER_NATION); }

static inline int16_t settlement_nation(int16_t x, int16_t y)
{
    return (int16_t)CALLF(map_settlement_nation, U16(x), U16(y));
}
/* The tile next to the selected colony in the direction (DIRECTION_DX, DIRECTION_DY). */
static inline int16_t colony_neighbour_x(int d) { return (int16_t)(direction_dx(d) + selected_colony_byte(COLONY_X)); }
static inline int16_t colony_neighbour_y(int d) { return (int16_t)(direction_dy(d) + selected_colony_byte(COLONY_Y)); }

/* The map view's 5x5 tiles around the selected colony drawn again. */
static void draw_colony_area(void)
{
    CALLF(map_view_draw_area, U16(selected_colony_byte(COLONY_X) - 2), U16(selected_colony_byte(COLONY_Y) - 2), 5, 5, 1);
}

/* ---- the rebels ---- */

/* The nation's rebels in percent: its colonies' liberty, weighted by their colonists. */
static void rebel_percent_body(void)
{
    enum { POPULATION = 0xa, SUM = 4 };
    int16_t nation = frame_int(0);
    int32_t population = 0, sum = 0;
    for (int16_t colony = 0; colony < (int16_t)data_word(COLONY_COUNT); colony++) {
        CALLF(colony_select, U16(colony));
        if (selected_colony_byte(COLONY_NATION) != (uint8_t)nation)
            continue;
        int32_t colonists = selected_colony_population();
        population += colonists;
        int32_t liberty = (int16_t)CALLF0(selected_colony_liberty_percent);
        call_far_function_popping(crt_long_multiply, 4, U16(colonists), U16((uint32_t)colonists >> 16),
                                  U16(liberty), U16((uint32_t)liberty >> 16));
        sum += (int32_t)((uint32_t)DX << 16 | AX);
    }
    set_local_word(POPULATION, (uint16_t)population);
    set_local_word(POPULATION - 2, (uint16_t)((uint32_t)population >> 16));
    set_local_word(SUM, (uint16_t)sum);
    set_local_word(SUM - 2, (uint16_t)((uint32_t)sum >> 16));
    if (population)
        call_far_function_popping(crt_long_divide_assign, 3, local_address(SUM), U16(population), U16((uint32_t)population >> 16));
    result_word(local_word(SUM));
}

LIFTED_FAR(nation_rebel_percent) /* int (int nation) */
{
    frame_enter(0xa + 4);
    rebel_percent_body();
    frame_leave();
}

/* The unit type of a kind of force for the nation: the King's regulars, cavalry, men-of-war and
 * artillery; the human player's soldiers... as the original computes them (dragoons before the
 * declaration, Continental Army and cavalry after). */
LIFTED_FAR(war_unit_type) /* int (int kind, int nation) */
{
    int16_t kind = (int16_t)arg_far(0), nation = (int16_t)arg_far(1);
    /* (the original's arithmetic on the independence flag: 0 after the declaration, -1 before,
       its low byte masked, then added to) */
    uint16_t before = header_flag(HEADER_FLAG_INDEPENDENCE) ? 0 : 0xffff;
    uint16_t type;
    switch (kind) {
    case FORCE_CAVALRY:
        type = is_human_european(nation) ? (uint16_t)(((before & 0xff00) | (before & 0xfd)) + 7) : CAVALRY;
        break;
    case FORCE_MEN_OF_WAR:
        type = MAN_O_WAR;
        break;
    case FORCE_ARTILLERY:
        type = ARTILLERY;
        break;
    default:
        type = is_human_european(nation) ? (uint16_t)(((before & 0xff00) | (before & 0xfb)) + 9) : REGULAR;
        break;
    }
    result_word(type);
}

/* ---- the war of succession ---- */

/* The nation leaves the New World: at peace with the player and the Tories, its units gone, its
 * player withdrawn (control 2). */
LIFTED_FAR(nation_withdraw) /* void (int nation) */
{
    frame_enter(2);
    int16_t nation = frame_int(0);
    CALLF(nations_remove_relation_flags, U16(nation), U16(player_nation()), 0x0b);
    CALLF(nations_remove_relation_flags, U16(nation), U16(tory_nation()), 0x0b);
    CALLF(nations_add_relation_flags, U16(nation), U16(player_nation()), RELATION_MET | RELATION_PEACE);
    CALLF(nations_add_relation_flags, U16(nation), U16(tory_nation()), RELATION_MET | RELATION_PEACE);
    for (int16_t unit = (int16_t)(data_word(UNIT_COUNT) - 1); unit >= 0; unit--)
        if ((unit_byte(unit, UNIT_NATION) & 0x0f) == (uint8_t)nation)
            CALLF(unit_delete, U16(unit));
    set_player_control(nation, 2);
    frame_leave();
    result_none();
}

/* The King seizes the nation's units off the map (in Europe and sailing to or from it); each
 * ship's loss is told (SEIZURE). */
/* Whether a ship of the nation is off the map: its seizure is told. */
static int seizure_told(int16_t nation)
{
    for (int16_t unit = (int16_t)(data_word(UNIT_COUNT) - 1); unit >= 0; unit--)
        if ((unit_byte(unit, UNIT_NATION) & 0x0f) == (uint8_t)nation && is_ship_type(unit_type_of(unit)) &&
            !CALLF(map_is_inner_tile, unit_byte(unit, UNIT_X), unit_byte(unit, UNIT_Y)))
            return 1;
    return 0;
}

LIFTED_FAR_CHECKED_WHEN(nation_seize_units_in_europe, !seizure_told((int16_t)arg_far(0))) /* void (int nation) */
{
    frame_enter(2 + 2);
    int16_t nation = frame_int(0);
    for (int16_t unit = (int16_t)(data_word(UNIT_COUNT) - 1); unit >= 0; unit--) {
        if ((unit_byte(unit, UNIT_NATION) & 0x0f) != (uint8_t)nation ||
            CALLF(map_is_inner_tile, unit_byte(unit, UNIT_X), unit_byte(unit, UNIT_Y)))
            continue;
        if (is_ship_type(unit_type_of(unit))) {
            set_table_string(0, unit_type_name(unit_type_of(unit)));
            show_advisor(SEIZURE_SECTION, 0);
        }
        CALLF(unit_delete, U16(unit));
    }
    frame_leave();
    result_none();
}

/* The nation of the Tories (the King's loyalists) in the minimap's colour 15. */
LIFTED_FAR(tory_nation_set_color) /* void (void) */
{
    set_data_byte((uint16_t)(NATION_COLORS + tory_nation()), 15);
    result_none();
}

LIFTED_FAR(nation_colors_reset) /* void (void) */
{
    set_data_byte(NATION_COLORS + 0, 12);
    set_data_byte(NATION_COLORS + 1, 9);
    set_data_byte(NATION_COLORS + 2, 14);
    set_data_byte(NATION_COLORS + 3, 13);
    result_none();
}

/* When independence draws near, the two strongest computer players (ships 3, colonies 2, people
 * 1) other than the human player's stay; the strongest of the others gives way to the second:
 * his land seen, his settlements, colonies and missions pass to it, his units on the map too (the
 * others are lost), his player withdraws and his nation becomes the Tories' (SUCCESSION). */
static void war_of_succession_body(void)
{
    enum {
        OCCUPATION_SEGMENT = 2, OCCUPATION = 4, LOSER_BIT = 6, WINNER = 8, LOSER = 0xa, X = 0xc,
        Y = 0xe, I = 0x10, ORDER = 0x14, SCORES = 0x1c, UNIT = 0x1e, VISIBILITY_SEGMENT = 0x20,
        VISIBILITY = 0x22, WINNER_BIT = 0x24,
    };
    if (data_byte(MULTIPLAYER_FLAGS) & 0x80)
        return;
    for (set_local_word(I, 0); local_int(I) < EUROPEAN_NATION_COUNT; local_word_add(I, 1)) {
        int16_t nation = local_int(I);
        WB(SS, (uint16_t)(local_address(ORDER) + nation), (uint8_t)nation);
        WW(SS, (uint16_t)(local_address(SCORES) + 2 * nation),
           (uint16_t)(nation_statistic(NATION_SHIP_COUNT, nation) * 3 + nation_statistic(NATION_COLONY_COUNTS, nation) * 2 +
                      nation_statistic(NATION_PEOPLE, nation)));
    }
    AX = 4;
    call_far_function_popping(sort_keys_with_bytes, 4, local_address(SCORES), SS, local_address(ORDER), SS);
    set_local_word(WINNER, -1);
    set_local_word(LOSER, -1);
    for (set_local_word(I, 0); local_int(LOSER) < 0; local_word_add(I, 1)) {
        if (local_int(I) >= EUROPEAN_NATION_COUNT)
            break;
        uint8_t nation = RB(SS, (uint16_t)(local_address(ORDER) + local_word(I)));
        if (!is_human_european(nation))
            set_local_word(LOSER, nation);
    }
    for (set_local_word(I, 0); local_int(WINNER) < 0; local_word_add(I, 1)) {
        if (local_int(I) >= EUROPEAN_NATION_COUNT)
            break;
        uint8_t nation = RB(SS, (uint16_t)(local_address(ORDER) + local_word(I)));
        if (nation != (uint8_t)local_word(LOSER) && !is_human_european(nation))
            set_local_word(WINNER, nation);
    }
    int16_t loser = local_int(LOSER), winner = local_int(WINNER);
    CALLF(music_change_mood, 3);
    CALLF(message_set_country_name, 0, 1, U16(loser));
    CALLF(message_set_string, 1, (uint16_t)(player_record(loser) + PLAYER_COUNTRY_NAME), DS);
    set_table_string(2, CALLF(nation_people_name, U16(winner)));
    set_table_string(3, CALLF(nation_people_name, U16(loser)));
    show_advisor(SUCCESSION_SECTION, 2);
    /* the map: what the loser saw, the winner sees; the loser's tiles are the winner's */
    CALLF(map_visibility_pointer, 0, 0);
    set_local_word(VISIBILITY, AX);
    set_local_word(VISIBILITY_SEGMENT, DX);
    CALLF(map_occupation_pointer, 0, 0);
    set_local_word(OCCUPATION, AX);
    set_local_word(OCCUPATION_SEGMENT, DX);
    set_local_word(LOSER_BIT, 0x10 << (loser & 0x1f));
    set_local_word(WINNER_BIT, 0x10 << (winner & 0x1f));
    for (set_local_word(Y, 0); local_int(Y) < (int16_t)data_word(MAP_HEIGHT); local_word_add(Y, 1))
        for (set_local_word(X, 0); local_int(X) < (int16_t)data_word(MAP_WIDTH); local_word_add(X, 1)) {
            FarPointer seen = far_pointer(local_word(VISIBILITY_SEGMENT), local_word(VISIBILITY));
            if (local_word(LOSER_BIT) & far_byte(seen, 0))
                set_far_byte(seen, 0, (uint8_t)(far_byte(seen, 0) | (uint8_t)local_word(WINNER_BIT)));
            FarPointer occupation = far_pointer(local_word(OCCUPATION_SEGMENT), local_word(OCCUPATION));
            if ((far_byte(occupation, 0) >> 4) == loser)
                set_far_byte(occupation, 0, (uint8_t)((far_byte(occupation, 0) & 0x0f) | (uint8_t)(winner << 4)));
            local_word_add(VISIBILITY, 1);
            local_word_add(OCCUPATION, 1);
        }
    for (set_local_word(UNIT, data_word(UNIT_COUNT) - 1); local_int(UNIT) >= 0; local_word_add(UNIT, -1)) {
        int16_t unit = local_int(UNIT);
        if ((unit_byte(unit, UNIT_NATION) & 0x0f) != (uint8_t)loser)
            continue;
        set_local_word(X, unit_byte(unit, UNIT_X));
        set_local_word(Y, unit_byte(unit, UNIT_Y));
        if (CALLF(map_is_inner_tile, local_word(X), local_word(Y))) {
            set_unit_byte(unit, UNIT_NATION, (uint8_t)winner);
            CALLF(map_set_occupant_nation, local_word(X), local_word(Y), U16(winner));
        } else {
            CALLF(unit_delete, U16(unit));
        }
    }
    for (set_local_word(I, data_word(COLONY_COUNT) - 1); local_int(I) >= 0; local_word_add(I, -1)) {
        CALLF(colony_select, local_word(I));
        uint16_t colony = selected_colony();
        if (data_byte((uint16_t)(colony + COLONY_NATION)) != (uint8_t)loser)
            continue;
        set_data_byte((uint16_t)(colony + COLONY_NATION), (uint8_t)winner);
        set_data_word((uint16_t)(colony + COLONY_LIBERTY_NUMERATOR + 2), 0);
        set_data_word((uint16_t)(colony + COLONY_LIBERTY_NUMERATOR), 0);
        CALLF(map_set_occupant_nation, data_byte((uint16_t)(colony + COLONY_X)), data_byte((uint16_t)(colony + COLONY_Y)),
              U16(winner));
    }
    for (set_local_word(I, 0); (int16_t)data_word(VILLAGE_COUNT) > local_int(I); local_word_add(I, 1)) {
        CALLF(village_select, local_word(I));
        uint16_t mission = (uint16_t)(data_word(SELECTED_VILLAGE_RECORD) + VILLAGE_MISSION);
        if ((data_byte(mission) & 0x0f) == loser)
            set_data_byte(mission, (uint8_t)((data_byte(mission) & 0xf0) | (uint8_t)winner));
    }
    CALLF(nation_gather_statistics, U16(loser));
    CALLF(nation_gather_statistics, U16(winner));
    set_player_control(loser, 2);
    set_data_word(TORY_NATION, U16(loser));
    CALLF(map_view_redraw, 1);
}

LIFTED_FAR_CHECKED_WHEN(war_of_succession, data_byte(MULTIPLAYER_FLAGS) & 0x80) /* void (void) */
{
    frame_enter(0x24 + 2);
    war_of_succession_body();
    frame_leave();
    result_none();
}

/* ---- the King's landings ---- */

/* The units of other nations than the Tories on the tile are captured: a human player's lose them
 * with a message (SEIZURELAND; SEIZURESEA for a ship at sea), the others' are just gone. */
static void capture_rebel_units_body(void)
{
    int16_t x = frame_int(0), y = frame_int(1);
    for (int16_t unit = (int16_t)(data_word(UNIT_COUNT) - 1); unit >= 0; unit--) {
        if (unit_byte(unit, UNIT_X) != (uint8_t)x || unit_byte(unit, UNIT_Y) != (uint8_t)y)
            continue;
        uint8_t nation = unit_byte(unit, UNIT_NATION) & 0x0f;
        if (nation == data_byte(TORY_NATION))
            continue;
        if (is_human_european(nation)) {
            uint8_t type = unit_type_of(unit);
            set_table_string(0, unit_type_name(type));
            if (!water_tile(unit_byte(unit, UNIT_X), unit_byte(unit, UNIT_Y)))
                show_advisor(SEIZURE_LAND_SECTION, 1);
            else if (is_ship_type(unit_type_of(unit)))
                show_advisor(SEIZURE_SEA_SECTION, 0);
        }
        CALLF(unit_delete, U16(unit));
    }
}

/* Whether a human player's units (not the Tories') are on the tile: their capture is told. */
static int capture_told(int16_t x, int16_t y)
{
    for (int16_t unit = (int16_t)(data_word(UNIT_COUNT) - 1); unit >= 0; unit--) {
        uint8_t nation = unit_byte(unit, UNIT_NATION) & 0x0f;
        if (unit_byte(unit, UNIT_X) == (uint8_t)x && unit_byte(unit, UNIT_Y) == (uint8_t)y &&
            nation != data_byte(TORY_NATION) && is_human_european(nation))
            return 1;
    }
    return 0;
}

LIFTED_FAR_CHECKED_WHEN(tile_capture_rebel_units, !capture_told((int16_t)arg_far(0), (int16_t)arg_far(1)))
/* void (int x, int y) */
{
    frame_enter(2 + 4);
    capture_rebel_units_body();
    frame_leave();
    result_none();
}

/* The selected colony's defence against a landing: its muskets (in hundreds) plus 1, its land
 * units' strengths in 16ths; doubled with a fortress, half again with a fort; at least 1. */
static void colony_defence_strength_body(void)
{
    enum { UNIT = 2 };
    uint16_t colony = selected_colony();
    int16_t strength = (int16_t)((int16_t)(data_word((uint16_t)(colony + COLONY_GOODS + 2 * MUSKETS)) + 50) / 100 + 1);
    for (set_local_word(UNIT, stack_at(data_byte(colony), data_byte((uint16_t)(colony + 1)))); local_int(UNIT) >= 0;
         set_local_word(UNIT, next_unit_on_tile(local_int(UNIT))))
        if (!is_ship_type(unit_type_of(local_int(UNIT))))
            strength = (int16_t)(strength + ((int16_t)CALLF(unit_combat_strength, local_word(UNIT), 1) >> 4));
    if (CALLF(current_colony_has_building, FORTRESS))
        strength = (int16_t)(strength << 1);
    else if (CALLF(current_colony_has_building, FORT))
        strength = (int16_t)((int16_t)(strength * 3) >> 1);
    result_word((uint16_t)(strength < 1 ? 1 : strength));
}

LIFTED_FAR(selected_colony_defence_strength) /* int (void) */
{
    frame_enter(4);
    colony_defence_strength_body();
    frame_leave();
}

/* ---- the Tory uprisings ---- */

/* Now and then (1 in difficulty + 2 times not), the Tories rise near the human player's colony
 * where they are strongest: its tories (by the colonists and liberty) less its units' attack,
 * none next to Tory units or with no free land around. As many Tory soldiers as the last colony
 * weighed gave (as the original counts them) appear on the free tiles around it, some veterans,
 * some dragoons (TORYUPRISING). A colony rises once (COLONY_FLAG_TORY_UPRISING). */
static void tory_uprising_body(void)
{
    enum {
        FREE_TILES = 2, BEST_COLONY = 4, TORIES = 6, CREATED = 8, D = 0xa, PLACED = 0xc, X = 0xe, Y = 0x10,
        UNIT = 0x12, BEST_SCORE = 0x14, SCORE = 0x16, COLONY = 0x18,
    };
    int16_t nation = frame_int(0);
    set_local_word(BEST_COLONY, -1);
    uint16_t odds = (uint16_t)(data_byte(DIFFICULTY) + 1);
    set_local_word(BEST_SCORE, 0);
    if (!CALLF(random_between, 0, odds))
        return;
    for (set_local_word(COLONY, 0); local_int(COLONY) < (int16_t)data_word(COLONY_COUNT); local_word_add(COLONY, 1)) {
        CALLF(colony_select, local_word(COLONY));
        if (selected_colony_byte(COLONY_NATION) != (uint8_t)nation ||
            (selected_colony_byte(COLONY_FLAGS) & COLONY_FLAG_TORY_UPRISING))
            continue;
        set_local_word(TORIES, (int16_t)(100 - (int16_t)CALLF0(selected_colony_liberty_percent)) * 2);
        int16_t tories = (int16_t)(selected_colony_population() * local_int(TORIES));
        set_local_word(SCORE, tories / 100 + data_byte(DIFFICULTY) + 1);
        for (set_local_word(UNIT, stack_at(selected_colony_byte(COLONY_X), selected_colony_byte(COLONY_Y))); local_int(UNIT) >= 0;
             set_local_word(UNIT, next_unit_on_tile(local_int(UNIT))))
            local_word_add(SCORE, -unit_type_byte(unit_type_of(local_int(UNIT)), UNIT_TYPE_ATTACK));
        set_local_word(FREE_TILES, 0);
        for (set_local_word(D, 0); local_int(D) < DIRECTION_COUNT; local_word_add(D, 1)) {
            set_local_word(Y, colony_neighbour_y(local_int(D)));
            set_local_word(X, colony_neighbour_x(local_int(D)));
            if (water_tile(local_int(X), local_int(Y)) || settlement_nation(local_int(X), local_int(Y)) >= 0)
                continue;
            set_local_word(UNIT, stack_at(local_int(X), local_int(Y)));
            if (local_int(UNIT) < 0)
                local_word_add(FREE_TILES, 1);
            else if ((unit_byte(local_int(UNIT), UNIT_NATION) & 0x0f) == data_byte(TORY_NATION))
                set_local_word(SCORE, -1);
        }
        if (!local_word(FREE_TILES))
            set_local_word(SCORE, -1);
        if (local_int(BEST_SCORE) < local_int(SCORE)) {
            set_local_word(BEST_SCORE, local_word(SCORE));
            set_local_word(BEST_COLONY, local_word(COLONY));
        }
    }
    if (local_int(BEST_COLONY) < 0)
        return;
    CALLF(colony_select, local_word(BEST_COLONY));
    set_data_byte((uint16_t)(selected_colony() + COLONY_FLAGS),
                  (uint8_t)(selected_colony_byte(COLONY_FLAGS) | COLONY_FLAG_TORY_UPRISING));
    set_local_word(CREATED, 0);
    while (local_int(SCORE) > 0) {
        set_local_word(PLACED, 0);
        for (set_local_word(D, 0); local_int(SCORE) > 0; local_word_add(D, 1)) {
            if (local_int(D) >= DIRECTION_COUNT)
                break;
            set_local_word(Y, colony_neighbour_y(local_int(D)));
            set_local_word(X, colony_neighbour_x(local_int(D)));
            if (water_tile(local_int(X), local_int(Y)) || settlement_nation(local_int(X), local_int(Y)) >= 0)
                continue;
            set_local_word(UNIT, CALLF(map_unit_nation, local_word(X), local_word(Y)));
            if (local_int(UNIT) >= 0 && local_int(UNIT) != (int8_t)data_byte(TORY_NATION))
                continue;
            set_local_word(UNIT, CALLF(unit_create, SOLDIER, data_word(TORY_NATION), local_word(X), local_word(Y)));
            if (local_int(UNIT) >= 0) {
                set_local_word(CREATED, 1);
                set_local_word(PLACED, 1);
                if ((local_word(SCORE) & 1) && CALLF(random_between, 0, data_byte(DIFFICULTY) + 1))
                    set_unit_byte(local_int(UNIT), UNIT_SPECIALTY, VETERAN_SOLDIER);
                if (local_int(SCORE) % 3 == 0 && CALLF(random_between, 0, data_byte(DIFFICULTY) + 1))
                    set_unit_byte(local_int(UNIT), UNIT_TYPE, DRAGOON);
            }
            local_word_add(SCORE, -1);
        }
        if (!local_word(PLACED))
            set_local_word(SCORE, 0);
    }
    if (!local_word(CREATED)) {
        set_data_byte((uint16_t)(selected_colony() + COLONY_FLAGS),
                      (uint8_t)(selected_colony_byte(COLONY_FLAGS) & ~COLONY_FLAG_TORY_UPRISING));
        return;
    }
    CALLF(map_view_redraw_tile, selected_colony_byte(COLONY_X), selected_colony_byte(COLONY_Y));
    CALLF(message_set_string, 0, selected_colony_name(), DS);
    show_advisor(TORY_UPRISING_SECTION, 1);
}

/* Whether the nation has a colony (from the records) with the flags and without the others. */
static int has_colony_with(int16_t nation, uint8_t flags, uint8_t without)
{
    for (int16_t colony = 0; colony < (int16_t)data_word(COLONY_COUNT); colony++) {
        uint16_t record = (uint16_t)(COLONIES + colony * COLONY_SIZE);
        uint8_t colony_flags = data_byte((uint16_t)(record + COLONY_FLAGS));
        if (data_byte((uint16_t)(record + COLONY_NATION)) == (uint8_t)nation && (colony_flags & flags) == flags &&
            !(colony_flags & without))
            return 1;
    }
    return 0;
}

LIFTED_FAR_CHECKED_WHEN(tory_uprising, !has_colony_with((int16_t)arg_far(0), 0, COLONY_FLAG_TORY_UPRISING))
/* void (int nation) */
{
    frame_enter(0x18 + 2);
    tory_uprising_body();
    frame_leave();
    result_none();
}

/* ---- the King's landings ---- */

/* The Royal Expeditionary Force lands near the human player's coastal colony it judges weakest
 * (its tories and colonists against the units in it, then its defences less the Tory units
 * around it), from the sea tile with the most free land around it: a man-of-war arrives there
 * (INVASION), and the regulars, cavalry and artillery land around, onto the weakest rebel stacks
 * (captured: found in a first pass, taken in a second) or the free tiles. Without men-of-war the
 * King gets one when he has none at sea; with only ships left (or 4 units at most) the force is
 * gone afterwards. */
static void ref_land_invasion_body(void)
{
    enum {
        TOTAL = 2, X2 = 4, CLEAR = 6, TYPE = 8, CAVALRY_LANDED = 0xa, LAND_X = 0xc, Y2 = 0xe, X = 0x10,
        ATTACKING = 0x12, ADJACENT = 0x14, LAND_Y = 0x16, Y = 0x18, MORE = 0x1a, REGION = 0x1c, FOUND = 0x1e,
        D = 0x20, WEAKEST = 0x22, REGION2 = 0x24, D2 = 0x26, COUNT = 0x28, LANDED = 0x2a,
        ARTILLERY_LANDED = 0x2c, TARGET = 0x2e, AROUND_X = 0x30, SCORE = 0x32, AROUND_Y = 0x34, J = 0x36,
        ORDER = 0x40, ROUND = 0x42, TORY_PERCENT = 0x44, K = 0x46, CAPTURE = 0x48, UNIT = 0x4a,
        SCORES = 0x5e, STACK_TOTAL = 0x60, KIND = 0x62, LIMIT = 0x64, BEST_ADJACENT = 0x66, COLONY = 0x68,
        DEFENCES = 0x7c, SIZE = 0x7e, DISTANCE_Y = 0x80, DISTANCE_X = 0x82,
    };
    int16_t nation = frame_int(0);
    set_local_word(CLEAR, 0);
    if (!force_count(REF_UNIT_COUNTS, FORCE_MEN_OF_WAR)) {
        if (!nation_unit_type_count(tory_nation(), MAN_O_WAR))
            force_add(REF_UNIT_COUNTS, FORCE_MEN_OF_WAR, 1);
        goto end;
    }
    set_local_word(TOTAL, force_count(REF_UNIT_COUNTS, FORCE_REGULARS) + force_count(REF_UNIT_COUNTS, FORCE_CAVALRY) +
                   force_count(REF_UNIT_COUNTS, FORCE_ARTILLERY) + force_count(REF_UNIT_COUNTS, FORCE_MEN_OF_WAR));
    if (local_int(TOTAL) <= 4 || local_int(TOTAL) == force_count(REF_UNIT_COUNTS, FORCE_MEN_OF_WAR))
        set_local_word(CLEAR, 1);
    if (force_count(REF_UNIT_COUNTS, FORCE_MEN_OF_WAR) == local_int(TOTAL))
        goto end;

    /* the coastal colonies (10 at most), by the tories in them against their defenders */
    set_local_word(COUNT, 0);
    for (set_local_word(COLONY, 0); (int16_t)data_word(COLONY_COUNT) > local_int(COLONY); local_word_add(COLONY, 1)) {
        CALLF(colony_select, local_word(COLONY));
        if (selected_colony_byte(COLONY_NATION) != (uint8_t)nation ||
            !(selected_colony_byte(COLONY_FLAGS) & COLONY_FLAG_COASTAL) || local_int(COUNT) >= 10)
            continue;
        set_local_word(TORY_PERCENT, 100 - (int16_t)CALLF0(selected_colony_liberty_percent));
        set_local_word(SCORE, selected_colony_population() * (local_int(TORY_PERCENT) + 25));
        PUSH(10);   /* (unit_stack_total's second argument, pushed first) */
        set_local_word(UNIT, stack_at(selected_colony_byte(COLONY_X), selected_colony_byte(COLONY_Y)));
        PUSH(local_word(UNIT));
        int16_t defenders = (int16_t)call_far_function(unit_stack_total, 0);
        SP = (uint16_t)(SP + 4);
        local_word_add(SCORE, defenders * -75);
        if (local_int(SCORE) < local_int(TORY_PERCENT))
            set_local_word(SCORE, local_word(TORY_PERCENT));
        WW(SS, (uint16_t)(local_address(SCORES) + 2 * local_word(COUNT)), local_word(SCORE));
        WB(SS, (uint16_t)(local_address(ORDER) + local_word(COUNT)), (uint8_t)local_word(COLONY));
        local_word_add(COUNT, 1);
    }
    if (local_word(COUNT)) {
        AX = local_word(COUNT);
        call_far_function_popping(sort_keys_with_bytes, 4, local_address(SCORES), SS, local_address(ORDER), SS);
    }
    /* their defences, less the units with an attack on Tory stacks around them (as the original
       reads it, a stack is taken for the Tories' by the last unit looked at) */
    for (set_local_word(J, 0); local_int(COUNT) > local_int(J); local_word_add(J, 1)) {
        set_local_word(COLONY, RB(SS, (uint16_t)(local_address(ORDER) + local_word(J))));
        CALLF(colony_select, local_word(COLONY));
        uint16_t defence = (uint16_t)(local_address(DEFENCES) + 2 * local_word(J));
        WW(SS, defence, CALLF0(selected_colony_defence_strength));
        for (set_local_word(D, 0); local_int(D) < DIRECTION_COUNT; local_word_add(D, 1)) {
            set_local_word(AROUND_Y, colony_neighbour_y(local_int(D)));
            set_local_word(AROUND_X, colony_neighbour_x(local_int(D)));
            if (water_tile(local_int(AROUND_X), local_int(AROUND_Y)))
                continue;
            if ((unit_byte(local_int(UNIT), UNIT_NATION) & 0x0f) != data_byte(TORY_NATION))
                continue;
            for (set_local_word(UNIT, stack_at(local_int(AROUND_X), local_int(AROUND_Y))); local_int(UNIT) >= 0; set_local_word(UNIT, next_unit_on_tile(local_int(UNIT)))) {
                if ((int16_t)RW(SS, defence) <= 0)
                    break;
                if (unit_type_byte(unit_type_of(local_int(UNIT)), UNIT_TYPE_ATTACK))
                    WW(SS, defence, (uint16_t)(RW(SS, defence) - 1));
            }
        }
    }
    /* the target: from the best score down, the first the force can take (its regulars, and the
       cavalry and artillery it lands at once, at least the defence); then again with the
       landing capped at a man-of-war's holds; at last the best */
    set_local_word(MORE, 1);
    for (set_local_word(ROUND, 0); local_word(MORE) && local_int(ROUND) < 3; local_word_add(ROUND, 1))
        for (set_local_word(K, 0); local_int(K) < local_int(COUNT) && local_word(MORE);) {
            set_local_word(MORE, 0);
            int16_t index = (int16_t)(local_int(COUNT) - local_int(K) - 1);
            set_local_word(COLONY, RB(SS, (uint16_t)(local_address(ORDER) + index)));
            CALLF(colony_select, local_word(COLONY));
            set_local_word(TARGET, RW(SS, (uint16_t)(local_address(DEFENCES) + 2 * index)));
            set_local_word(SIZE, local_int(TARGET) < 1 ? 1 : local_int(TARGET));
            set_local_word(LIMIT, (local_int(SIZE) >> 3) < 1 ? 1 : (local_int(SIZE) >> 3));
            int16_t regulars = force_count(REF_UNIT_COUNTS, FORCE_REGULARS);
            int16_t cavalry = force_count(REF_UNIT_COUNTS, FORCE_CAVALRY);
            int16_t artillery = force_count(REF_UNIT_COUNTS, FORCE_ARTILLERY);
            if (cavalry + artillery <= regulars)
                set_local_word(LIMIT, 1);
            set_local_word(CAVALRY_LANDED, cavalry > local_int(LIMIT) ? local_int(LIMIT) : cavalry);
            set_local_word(ARTILLERY_LANDED, artillery > local_int(LIMIT) ? local_int(LIMIT) : artillery);
            if (local_word(ROUND)) {
                int16_t holds = unit_type_byte(MAN_O_WAR, UNIT_TYPE_CARGO);
                set_local_word(SIZE, holds > local_int(SIZE) ? local_int(SIZE) : holds);
            }
            if (local_int(ROUND) >= 2)
                continue;
            if (regulars + local_int(CAVALRY_LANDED) + local_int(ARTILLERY_LANDED) < local_int(SIZE)) {
                local_word_add(K, 1);
                set_local_word(MORE, 1);
            }
        }
    {
        int16_t holds = unit_type_byte(MAN_O_WAR, UNIT_TYPE_CARGO);
        set_local_word(SIZE, holds > local_int(SIZE) ? local_int(SIZE) : holds);
    }
    if (local_int(K) >= local_int(COUNT))
        goto end;

    /* the ocean tile next to it with the most free land of its region around (a rebel
       man-of-war there leaves 1) */
    set_local_word(REGION, CALLF(map_land_region, selected_colony_byte(COLONY_X), selected_colony_byte(COLONY_Y)));
    set_local_word(BEST_ADJACENT, 0);
    for (set_local_word(D, 0); local_int(D) < DIRECTION_COUNT; local_word_add(D, 1)) {
        set_local_word(Y, colony_neighbour_y(local_int(D)));
        set_local_word(ADJACENT, 0);
        set_local_word(X, colony_neighbour_x(local_int(D)));
        if (!water_tile(local_int(X), local_int(Y)) || (uint8_t)CALLF(map_region, local_word(X), local_word(Y)) != 1)
            continue;
        for (set_local_word(D2, 0); local_int(D2) < DIRECTION_COUNT; local_word_add(D2, 1)) {
            set_local_word(Y2, direction_dy(local_int(D2)) + local_int(Y));
            set_local_word(X2, direction_dx(local_int(D2)) + local_int(X));
            if (!water_tile(local_int(X2), local_int(Y2)) && (int16_t)CALLF(map_land_region, local_word(X2), local_word(Y2)) == local_int(REGION) &&
                settlement_nation(local_int(X2), local_int(Y2)) < 0)
                local_word_add(ADJACENT, 1);
        }
        if (!local_word(ADJACENT))
            continue;
        set_local_word(UNIT, stack_at(local_int(X), local_int(Y)));
        if (local_int(UNIT) >= 0 && (unit_byte(local_int(UNIT), UNIT_NATION) & 0x0f) != data_byte(TORY_NATION))
            for (; local_int(UNIT) >= 0; set_local_word(UNIT, next_unit_on_tile(local_int(UNIT))))
                if (unit_type_of(local_int(UNIT)) == MAN_O_WAR)
                    set_local_word(ADJACENT, 1);
        if (local_int(ADJACENT) < 0)
            continue;
        if (local_int(BEST_ADJACENT) < local_int(ADJACENT)) {
            set_local_word(BEST_ADJACENT, local_word(ADJACENT));
            set_local_word(LAND_X, local_word(X));
            set_local_word(LAND_Y, local_word(Y));
        }
    }
    if (local_int(BEST_ADJACENT) <= 0)
        goto end;

    /* the man-of-war arrives */
    CALLF(tile_capture_rebel_units, local_word(LAND_X), local_word(LAND_Y));
    force_add(REF_UNIT_COUNTS, FORCE_MEN_OF_WAR, -1);
    set_local_word(UNIT, CALLF(unit_create, MAN_O_WAR, data_word(TORY_NATION), local_word(LAND_X), local_word(LAND_Y)));
    if (local_int(UNIT) < 0)
        goto end;
    CALLF(unit_set_seen_by, local_word(UNIT), U16(nation));
    CALLF(map_view_centre_on, local_word(LAND_X), local_word(LAND_Y), 0);
    CALLF(music_change_mood, 3);
    CALLF(message_set_string, 0, selected_colony_name(), DS);
    show_advisor(INVASION_SECTION, 1);
    set_local_word(CLEAR, 0);
    set_local_word(ARTILLERY_LANDED, 0);
    set_local_word(CAVALRY_LANDED, 0);
    {
        int16_t limit = (int16_t)(local_int(TARGET) >> 3);
        if (limit < 1)
            limit = 1;
        if (force_count(REF_UNIT_COUNTS, FORCE_REGULARS) >= 2 && limit > 2)
            limit = 2;
        set_local_word(LIMIT, limit);
    }
    if (force_count(REF_UNIT_COUNTS, FORCE_CAVALRY) + force_count(REF_UNIT_COUNTS, FORCE_ARTILLERY) <=
        force_count(REF_UNIT_COUNTS, FORCE_REGULARS))
        set_local_word(LIMIT, 1);
    if (local_int(SIZE) < 3)
        set_local_word(SIZE, 3);

    /* the troops land around the man-of-war, next to the colony */
    set_local_word(FOUND, 0);
    set_local_word(ATTACKING, 0);
    set_local_word(WEAKEST, 99);
    while (local_word(SIZE)) {
        set_local_word(LANDED, 0);
        for (set_local_word(D, 0); local_int(D) < DIRECTION_COUNT; local_word_add(D, 1)) {
            set_local_word(Y, direction_dy(local_int(D)) + local_int(LAND_Y));
            set_local_word(X, direction_dx(local_int(D)) + local_int(LAND_X));
            if (water_tile(local_int(X), local_int(Y)) || settlement_nation(local_int(X), local_int(Y)) >= 0)
                continue;
            uint16_t colony = selected_colony();
            set_local_word(DISTANCE_X, local_int(X) - data_byte(colony));
            int16_t distance = local_int(DISTANCE_X) > 0 ? local_int(DISTANCE_X) : (int16_t)(data_byte(colony) - local_int(X));
            if (distance > 1)
                continue;
            set_local_word(DISTANCE_Y, local_int(Y) - data_byte((uint16_t)(colony + 1)));
            distance = local_int(DISTANCE_Y) > 0 ? local_int(DISTANCE_Y) : (int16_t)(data_byte((uint16_t)(colony + 1)) - local_int(Y));
            if (distance > 1)
                continue;
            set_local_word(REGION2, CALLF(map_land_region, local_word(X), local_word(Y)));
            if (local_int(REGION2) != local_int(REGION) || local_int(SIZE) <= 0)
                continue;
            set_local_word(KIND, FORCE_REGULARS);
            set_local_word(CAPTURE, 0);
            if ((uint8_t)CALLF(map_occupant_nation, local_word(X), local_word(Y)) != data_byte(TORY_NATION)) {
                PUSH(2);    /* (unit_stack_total's second argument, pushed first) */
                set_local_word(UNIT, stack_at(local_int(X), local_int(Y)));
                PUSH(local_word(UNIT));
                set_local_word(STACK_TOTAL, call_far_function(unit_stack_total, 0));
                SP = (uint16_t)(SP + 4);
                if (!local_word(ATTACKING)) {
                    if (local_int(STACK_TOTAL) < local_int(WEAKEST)) {
                        set_local_word(FOUND, 1);
                        set_local_word(WEAKEST, local_word(STACK_TOTAL));
                    }
                    continue;
                }
                if (local_int(STACK_TOTAL) > local_int(WEAKEST))
                    continue;
                set_local_word(CAPTURE, 1);
            } else if (local_int(LIMIT) > local_int(CAVALRY_LANDED) && force_count(REF_UNIT_COUNTS, FORCE_CAVALRY)) {
                local_word_add(CAVALRY_LANDED, 1);
                set_local_word(KIND, FORCE_CAVALRY);
            } else if (local_int(LIMIT) > local_int(ARTILLERY_LANDED) && force_count(REF_UNIT_COUNTS, FORCE_ARTILLERY)) {
                local_word_add(ARTILLERY_LANDED, 1);
                set_local_word(KIND, FORCE_ARTILLERY);
            }
            if (force_count(REF_UNIT_COUNTS, local_int(KIND)) <= 0)
                continue;
            set_local_word(TYPE, CALLF(war_unit_type, local_word(KIND), data_word(TORY_NATION)));
            set_local_word(UNIT, CALLF(unit_create, local_word(TYPE), data_word(TORY_NATION), U16(ASIDE_LIFTED), U16(ASIDE_LIFTED)));
            if (local_int(UNIT) < 0) {
                set_local_word(SIZE, 0);
                break;
            }
            CALLF(unit_use_up_moves, local_word(UNIT));
            CALLF(unit_set_seen_by, local_word(UNIT), U16(nation));
            CALLF(unit_animate_move, local_word(UNIT), 0xc0, 0xffff, local_word(LAND_X), local_word(LAND_Y), local_word(X), local_word(Y));
            if (local_word(CAPTURE)) {
                CALLF(tile_capture_rebel_units, local_word(X), local_word(Y));
                set_local_word(UNIT, stack_at(ASIDE_LIFTED, ASIDE_LIFTED));
            }
            CALLF(unit_stack_move_to, local_word(UNIT), local_word(X), local_word(Y));
            draw_colony_area();
            force_add(REF_UNIT_COUNTS, local_int(KIND), -1);
            local_word_add(SIZE, -1);
            set_local_word(LANDED, 1);
        }
        if (local_word(LANDED)) {
            set_local_word(ATTACKING, 0);
            set_local_word(FOUND, 0);
            set_local_word(WEAKEST, 99);
        } else if (local_word(FOUND) && !local_word(ATTACKING)) {
            set_local_word(ATTACKING, 1);
        } else {
            set_local_word(SIZE, 0);
        }
    }
end:
    if (local_word(CLEAR))
        for (set_local_word(KIND, 0); local_int(KIND) < 4; local_word_add(KIND, 1))
            set_data_word(force_word(REF_UNIT_COUNTS, local_int(KIND)), 0);
}

/* Whether the landing is quiet: no man-of-war to land with, only ships left, or no coastal
 * colony to land at. */
static int landing_quiet(int16_t nation)
{
    int16_t men_of_war = force_count(REF_UNIT_COUNTS, FORCE_MEN_OF_WAR);
    int16_t total = (int16_t)(force_count(REF_UNIT_COUNTS, FORCE_REGULARS) + force_count(REF_UNIT_COUNTS, FORCE_CAVALRY) +
                              force_count(REF_UNIT_COUNTS, FORCE_ARTILLERY) + men_of_war);
    return !men_of_war || total == men_of_war || !has_colony_with(nation, COLONY_FLAG_COASTAL, 0);
}

LIFTED_FAR_CHECKED_WHEN(ref_land_invasion, landing_quiet((int16_t)arg_far(0))) /* void (int nation) */
{
    frame_enter(0x82 + 2);
    ref_land_invasion_body();
    frame_leave();
    result_none();
}

/* ---- the foreign intervention and the mercenaries ---- */

/* A force lands to help the human player (the intervention, or the mercenaries he paid for):
 * near one of his coastal colonies (10 at most; by chance, weighted by their colonists), from the
 * ocean tile next to it with the most free land of its region around, not next to the King's
 * men-of-war. A man-of-war arrives (INTERVENE, MERCS), then up to 6 veterans (regulars, at most 2
 * cavalry and 2 artillery) move into the colony; the mercenaries' ship leaves again. */
static void foreign_force_arrive_body(void)
{
    enum {
        UNIT_NATION = 2, X2 = 4, COUNT_OF_KIND = 6, TYPE = 8, LAND_X = 0xa, Y2 = 0xc, X = 0xe, SCORE = 0x10,
        LAND_Y = 0x12, Y = 0x14, TOTAL = 0x16, MORE = 0x18, SHIP = 0x1a, REGION = 0x1c, D = 0x1e, D2 = 0x20,
        COUNT = 0x22, I = 0x24, ORDER = 0x2e, ROLL = 0x30, UNIT = 0x32, POPULATIONS = 0x46,
        LANDING = 0x4e,     /* a word per kind of force (the men-of-war's unused) */
        KIND = 0x50, BEST = 0x52, COLONY = 0x54, NATION = 0x56,
    };
    int mercenaries = frame_arg(0) != 0;
    set_local_word(NATION, player_nation());
    set_local_word(COUNT, 0);
    set_local_word(TOTAL, 0);
    for (set_local_word(COLONY, 0); (int16_t)data_word(COLONY_COUNT) > local_int(COLONY); local_word_add(COLONY, 1)) {
        CALLF(colony_select, local_word(COLONY));
        if (selected_colony_byte(COLONY_NATION) != (uint8_t)local_word(NATION) ||
            !(selected_colony_byte(COLONY_FLAGS) & COLONY_FLAG_COASTAL) || local_int(COUNT) >= 10)
            continue;
        WW(SS, (uint16_t)(local_address(POPULATIONS) + 2 * local_word(COUNT)), U16(selected_colony_population()));
        local_word_add(TOTAL, selected_colony_population());
        WB(SS, (uint16_t)(local_address(ORDER) + local_word(COUNT)), (uint8_t)local_word(COLONY));
        local_word_add(COUNT, 1);
    }
    if (!local_word(COUNT))
        return;
    set_local_word(ROLL, CALLF(random_between, 1, local_word(TOTAL)));
    set_local_word(COLONY, -1);
    for (set_local_word(I, 0); local_int(COLONY) < 0; local_word_add(I, 1)) {
        if (local_int(I) >= local_int(COUNT))
            break;
        local_word_add(ROLL, -(int16_t)RW(SS, (uint16_t)(local_address(POPULATIONS) + 2 * local_word(I))));
        if (local_int(ROLL) <= 0)
            set_local_word(COLONY, RB(SS, (uint16_t)(local_address(ORDER) + local_word(I))));
    }
    if (local_int(COLONY) < 0)
        return;
    CALLF(colony_select, local_word(COLONY));
    set_local_word(REGION, CALLF(map_land_region, selected_colony_byte(COLONY_X), selected_colony_byte(COLONY_Y)));
    set_local_word(BEST, 0);
    for (set_local_word(D, 0); local_int(D) < DIRECTION_COUNT; local_word_add(D, 1)) {
        set_local_word(Y, colony_neighbour_y(local_int(D)));
        set_local_word(SCORE, 1);
        set_local_word(X, colony_neighbour_x(local_int(D)));
        if (!water_tile(local_int(X), local_int(Y)) || (uint8_t)CALLF(map_region, local_word(X), local_word(Y)) != 1)
            continue;
        set_local_word(UNIT, stack_at(local_int(X), local_int(Y)));
        if (local_int(UNIT) >= 0 && (unit_byte(local_int(UNIT), UNIT_NATION) & 0x0f) == data_byte(TORY_NATION))
            for (; local_int(UNIT) >= 0; set_local_word(UNIT, next_unit_on_tile(local_int(UNIT))))
                if (unit_type_of(local_int(UNIT)) == MAN_O_WAR)
                    local_word_add(SCORE, -999);
        if (local_int(SCORE) < 0)
            continue;
        set_local_word(UNIT_NATION, CALLF(map_unit_nation, local_word(X), local_word(Y)));
        if (local_int(UNIT_NATION) >= 0 && local_int(UNIT_NATION) != local_int(NATION))
            continue;
        for (set_local_word(D2, 0); local_int(D2) < DIRECTION_COUNT; local_word_add(D2, 1)) {
            set_local_word(Y2, direction_dy(local_int(D2)) + local_int(Y));
            set_local_word(X2, direction_dx(local_int(D2)) + local_int(X));
            if (!water_tile(local_int(X2), local_int(Y2)) && (int16_t)CALLF(map_land_region, local_word(X2), local_word(Y2)) == local_int(REGION) &&
                settlement_nation(local_int(X2), local_int(Y2)) < 0)
                local_word_add(SCORE, 1);
        }
        if (local_int(BEST) < local_int(SCORE)) {
            set_local_word(BEST, local_word(SCORE));
            set_local_word(LAND_X, local_word(X));
            set_local_word(LAND_Y, local_word(Y));
        }
    }
    if (local_int(BEST) <= 0)
        return;
    if (!mercenaries)
        force_add(INTERVENTION_UNIT_COUNTS, FORCE_MEN_OF_WAR, -1);
    set_local_word(UNIT, CALLF(unit_create, MAN_O_WAR, local_word(NATION), local_word(LAND_X), local_word(LAND_Y)));
    set_local_word(SHIP, local_word(UNIT));
    if (local_int(UNIT) < 0)
        return;
    CALLF(unit_set_seen_by, local_word(UNIT), local_word(NATION));
    CALLF(map_view_centre_on, local_word(LAND_X), local_word(LAND_Y), 0);
    CALLF(message_set_string, 0, selected_colony_name(), DS);
    if (!mercenaries) {
        CALLF(music_set_next_mood, 3);
        set_table_string(1, CALLF(nation_adjective, data_word(INTERVENTION_NATION)));
        AX = 0x3f;
        CALLF0(sound_command);
        show_advisor(INTERVENE_SECTION, 1);
    } else {
        set_table_string(1, CALLF(nation_adjective, data_word(MERCENARY_NATION)));
        show_advisor(MERCS_SECTION, 1);
    }
    set_local_word(MORE, 1);
    uint16_t landing = local_address(LANDING);
    WW(SS, force_word(landing, FORCE_REGULARS), 6);
    WW(SS, force_word(landing, FORCE_CAVALRY), 0);
    WW(SS, force_word(landing, FORCE_ARTILLERY), 0);
    for (int kind = FORCE_CAVALRY; kind <= FORCE_ARTILLERY; kind += FORCE_ARTILLERY - FORCE_CAVALRY) {
        int16_t count = force_count(INTERVENTION_UNIT_COUNTS, kind);
        if (count)
            WW(SS, force_word(landing, kind), U16(count > 2 ? 2 : count));
    }
    WW(SS, force_word(landing, FORCE_REGULARS),
       (uint16_t)(6 - (RW(SS, force_word(landing, FORCE_CAVALRY)) + RW(SS, force_word(landing, FORCE_ARTILLERY)))));
    for (set_local_word(KIND, 0); local_word(MORE) && local_int(KIND) <= FORCE_ARTILLERY; local_word_add(KIND, 1)) {
        if (local_int(KIND) == FORCE_MEN_OF_WAR)
            continue;
        int16_t count = (int16_t)RW(SS, force_word(landing, local_int(KIND)));
        int16_t left = force_count(INTERVENTION_UNIT_COUNTS, local_int(KIND));
        set_local_word(COUNT_OF_KIND, count > left ? left : count);
        set_local_word(TYPE, CALLF(war_unit_type, local_word(KIND), local_word(NATION)));
        if (mercenaries)
            set_local_word(COUNT_OF_KIND, force_count(MERCENARY_FORCE, local_int(KIND)));
        for (set_local_word(I, 0); local_int(I) < local_int(COUNT_OF_KIND); local_word_add(I, 1)) {
            set_local_word(UNIT, CALLF(unit_create, local_word(TYPE), local_word(NATION), U16(ASIDE_LIFTED), U16(ASIDE_LIFTED)));
            if (local_int(UNIT) < 0) {
                set_local_word(MORE, 0);
                break;
            }
            set_unit_byte(local_int(UNIT), UNIT_SPECIALTY, VETERAN_SOLDIER);
            CALLF(unit_set_seen_by, local_word(UNIT), local_word(NATION));
            uint8_t colony_x = selected_colony_byte(COLONY_X), colony_y = selected_colony_byte(COLONY_Y);
            CALLF(unit_animate_move, local_word(UNIT), 0xc0, 0xffff, local_word(LAND_X), local_word(LAND_Y), colony_x, colony_y);
            CALLF(unit_stack_move_to, local_word(UNIT), selected_colony_byte(COLONY_X), selected_colony_byte(COLONY_Y));
            draw_colony_area();
            if (!mercenaries)
                force_add(INTERVENTION_UNIT_COUNTS, local_int(KIND), -1);
        }
    }
    if (mercenaries && local_int(SHIP) >= 0)
        CALLF(unit_delete, local_word(SHIP));
}

LIFTED_FAR_CHECKED_WHEN(foreign_force_arrive, !has_colony_with((int16_t)data_word(PLAYER_NATION), COLONY_FLAG_COASTAL, 0))
/* void (int mercenaries) */
{
    frame_enter(0x56 + 2);
    foreign_force_arrive_body();
    frame_leave();
    result_none();
}

/* The intervening nation declares war on the King (INTERVENTION, with its FRIEND line and the
 * player's largest coastal colony). */
static void intervention_declare_war_body(void)
{
    enum { BEST = 2, POPULATION = 4, COLONY = 6 };
    set_local_word(POPULATION, -1);
    set_local_word(BEST, 0);
    for (set_local_word(COLONY, 0); local_int(COLONY) < (int16_t)data_word(COLONY_COUNT); local_word_add(COLONY, 1)) {
        CALLF(colony_select, local_word(COLONY));
        if (selected_colony_byte(COLONY_NATION) != data_byte(PLAYER_NATION) ||
            !(data_byte((uint16_t)(COLONIES + local_int(COLONY) * COLONY_SIZE + COLONY_FLAGS)) & COLONY_FLAG_COASTAL) ||
            selected_colony_population() <= (int8_t)local_word(POPULATION))
            continue;
        set_local_word(POPULATION, selected_colony_population());
        set_local_word(BEST, local_word(COLONY));
    }
    CALLF(music_change_mood, 3);
    CALLF(message_set_country_name, 0, 1, data_word(INTERVENTION_NATION));
    CALLF(message_set_country_name, 1, 0, data_word(PLAYER_NATION));
    CALLF(text_file_read_section_line, GAME_TEXT_FILE, FRIEND_SECTION, data_word(INTERVENTION_NATION));
    CALLF(message_set_string, 2, TEXT_FILE_LINE, DS);
    CALLF(message_set_string, 3, (uint16_t)(COLONIES + local_int(BEST) * COLONY_SIZE + COLONY_NAME), DS);
    set_table_string(4, CALLF(nation_adjective, data_word(INTERVENTION_NATION)));
    show_advisor(INTERVENTION_SECTION, 1);
    set_data_word(HEADER_FLAGS, data_word(HEADER_FLAGS) | HEADER_FLAG_INTERVENTION);
}

LIFTED_FAR_UNCHECKED(intervention_declare_war) /* void (void) */
{
    frame_enter(6);
    intervention_declare_war_body();
    frame_leave();
}

/* ---- the declaration ---- */

/* The character class of a (signed) character (CTYPE_CLASSES: 1 upper case, 2 lower case, 8 and
 * 0x10 spaces and punctuation). */
static uint8_t char_class(uint8_t c) { return data_byte((uint16_t)(CTYPE_CLASSES + (int8_t)c)); }

/* The Declaration of Independence (DECOIND.PIK): the player's name signed below it, letter by
 * letter (DEC-UPPx.SS, DEC-LOWx.SS, each letter's frames 5 ticks apart unless a key or a click
 * hurries them), ended by a flourish (DEC-SQIG.SS); until a key or a click. */
static void declaration_show_body(void)
{
    enum {
        CHAR = 2, STEP_X = 4, NAME = 0x54, DONE = 0x56, STEP_Y = 0x58, SHEET_SEGMENT = 0x5a, SHEET = 0x5c,
        UPPER_NAME = 0xac, LOWER_SHEETS = 0x118, LETTER = 0x11a, LOWER_USED = 0x134, P = 0x136,
        START_HIGH = 0x138, START = 0x13a, FLOURISH_SEGMENT = 0x13c, FLOURISH = 0x13e,
        UPPER_SHEETS = 0x1a6, LOWER_NAME = 0x1f6, NOW_HIGH = 0x1f8, NOW = 0x1fa, X = 0x1fc,
        PALETTE = 0x4fc, Y = 0x4fe, UPPER_USED = 0x518, KEY = 0x51a, CAPITAL = 0x51c, FRAMES = 0x51e,
    };
    if (CALLF(picture_load, DECLARATION_PICTURE_NAME, SURFACE_ARGS(BACKGROUND_SURFACE), 0, local_address(PALETTE), SS))
        return;
    CALLF0(screen_clear);
    set_data_word(PALETTE_CYCLING, 0);
    call_far_function_popping(palette_set, 2, local_address(PALETTE), SS);
    AX = 0;
    DX = 0;
    BX = 0x140;
    call_far_function_popping(surface_copy_rectangle, 9, 0xc8, SURFACE_ARGS(SCREEN_SURFACE), SURFACE_ARGS(BACKGROUND_SURFACE));
    AX = 0;
    DX = 0;
    BX = 0;
    call_far_function_popping(screen_show_rectangle, 3, 0xc8, 0x140, 0);
    CALLF0(sprite_arena_reset);
    /* the leader's name, its words capitalized; the letters it uses */
    CALLF(crt_strcpy, local_address(NAME), player_record(player_nation()) + PLAYER_LEADER_NAME);
    CALLF(crt_strlwr, local_address(NAME));
    CALLF(crt_memset, local_address(UPPER_USED), 0, 26);
    CALLF(crt_memset, local_address(LOWER_USED), 0, 26);
    set_local_word(CAPITAL, 1);
    for (set_local_word(P, local_address(NAME)); RB(SS, local_word(P)); local_word_add(P, 1)) {
        uint8_t c = RB(SS, local_word(P)), class = char_class(c);
        if (!(class & 3)) {
            set_local_word(CAPITAL, 1);
            continue;
        }
        if (local_word(CAPITAL) && (class & 2))
            WB(SS, local_word(P), (uint8_t)(c - 0x20));
        set_local_word(CAPITAL, 0);
    }
    for (set_local_word(P, local_address(NAME)); RB(SS, local_word(P)); local_word_add(P, 1)) {
        uint8_t c = RB(SS, local_word(P)), class = char_class(c);
        if (!(class & 3))
            continue;
        uint8_t letter = (uint8_t)(c - ((class & 1) ? 'A' : 'a'));
        WB(SS, local_address(CHAR), letter);
        WB(SS, (uint16_t)(local_address((class & 1) ? UPPER_USED : LOWER_USED) + (int8_t)letter), 1);
    }
    /* their sprites */
    CALLF(crt_strcpy, local_address(UPPER_NAME), DECLARATION_UPPER_SPRITE);
    CALLF(crt_strcpy, local_address(LOWER_NAME), DECLARATION_LOWER_SPRITE);
    for (set_local_word(LETTER, 0); local_int(LETTER) < 26; local_word_add(LETTER, 1)) {
        WB(SS, (uint16_t)(local_address(UPPER_NAME) + 7), (uint8_t)('A' + local_word(LETTER)));
        WB(SS, (uint16_t)(local_address(LOWER_NAME) + 7), (uint8_t)('a' + local_word(LETTER)));
        if (RB(SS, (uint16_t)(local_address(UPPER_USED) + local_word(LETTER)))) {
            BX = local_address(UPPER_NAME);
            AX = 0;
            CALLF0(sprite_arena_load_sheet);
            WW(SS, (uint16_t)(local_address(UPPER_SHEETS) + 4 * local_word(LETTER)), AX);
            WW(SS, (uint16_t)(local_address(UPPER_SHEETS) + 4 * local_word(LETTER) + 2), DX);
            if (!(DX | AX))
                goto finish;
        }
        if (RB(SS, (uint16_t)(local_address(LOWER_USED) + local_word(LETTER)))) {
            BX = local_address(LOWER_NAME);
            AX = 0;
            CALLF0(sprite_arena_load_sheet);
            WW(SS, (uint16_t)(local_address(LOWER_SHEETS) + 4 * local_word(LETTER)), AX);
            WW(SS, (uint16_t)(local_address(LOWER_SHEETS) + 4 * local_word(LETTER) + 2), DX);
            if (!(DX | AX))
                goto finish;
        }
    }
    BX = DECLARATION_FLOURISH_SPRITE;
    AX = 0;
    CALLF0(sprite_arena_load_sheet);
    set_local_word(FLOURISH, AX);
    set_local_word(FLOURISH_SEGMENT, DX);
    if (!(DX | AX))
        return;
    /* the signature, from (126, 148) rising to the right; the flourish past x 220 or at a
       character other than a letter, a space or a punctuation mark */
    set_local_word(X, 0x7e);
    set_local_word(Y, 0x94);
    set_local_word(DONE, 0);
    for (set_local_word(P, local_address(NAME)); !local_word(DONE) && RB(SS, local_word(P)); local_word_add(P, 1)) {
        set_local_word(STEP_X, 0);
        set_local_word(SHEET_SEGMENT, 0);
        set_local_word(SHEET, 0);
        int flourish = local_int(X) >= 0xdc;
        if (!flourish) {
            uint8_t c = RB(SS, local_word(P)), class = char_class(c);
            if (class & 0x18) {
                set_local_word(STEP_X, 3);
                set_local_word(STEP_Y, -1);
            } else if (!(class & 3)) {
                flourish = 1;
            } else {
                int upper = class & 1;
                uint16_t sheet = (uint16_t)(local_address(upper ? UPPER_SHEETS : LOWER_SHEETS) + 4 * ((int8_t)c - (upper ? 'A' : 'a')));
                set_local_word(SHEET, RW(SS, sheet));
                set_local_word(SHEET_SEGMENT, RW(SS, (uint16_t)(sheet + 2)));
                set_local_word(FRAMES, upper ? 10 : 7);
                set_local_word(STEP_Y, upper ? -3 : -2);
            }
        }
        if (flourish) {
            set_local_word(SHEET, local_word(FLOURISH));
            set_local_word(SHEET_SEGMENT, local_word(FLOURISH_SEGMENT));
            set_local_word(FRAMES, 10);
            set_local_word(DONE, 1);
            set_local_word(STEP_Y, -4);
        }
        set_local_word(KEY, 0);
        if (local_word(SHEET_SEGMENT) | local_word(SHEET)) {
            CALLF0(mouse_reset_events);
            set_local_word(STEP_X, far_word(far_pointer(local_word(SHEET_SEGMENT), local_word(SHEET)), 0x4a));
            for (set_local_word(LETTER, 0); local_int(FRAMES) > local_int(LETTER); local_word_add(LETTER, 1)) {
                AX = (uint16_t)(local_word(LETTER) + 2);
                BX = SCREEN_SURFACE;
                DX = local_word(X);
                call_far_function_popping(sprite_draw, 3, local_word(Y), local_word(SHEET), local_word(SHEET_SEGMENT));
                AX = 0;
                DX = 0;
                BX = 0;
                call_far_function_popping(screen_show_rectangle, 3, 0xc8, 0x140, 0);
                set_data_word(TIMER_TICKS + 2, 0);
                set_data_word(TIMER_TICKS, 0);
                CALLF0(timer_ticks);
                set_local_word(START, AX);
                set_local_word(START_HIGH, DX);
                do {
                    AX = 0;
                    CALLF0(mouse_poll);
                    if (data_word(MOUSE_RELEASED))
                        set_local_word(KEY, 1);
                    if (CALLF0(key_available)) {
                        CALLF0(key_read);
                        set_local_word(KEY, 1);
                    }
                    DX = local_word(KEY) ? 0 : 1;
                    AX = 0;
                    CALLF0(wait_for_next_tick);
                    CALLF0(timer_ticks);
                    set_local_word(NOW, AX);
                    set_local_word(NOW_HIGH, DX);
                    int32_t elapsed = (int32_t)(((uint32_t)local_word(NOW_HIGH) << 16 | local_word(NOW)) -
                                                ((uint32_t)local_word(START_HIGH) << 16 | local_word(START)));
                    if (elapsed >= 5)
                        break;
                } while (!local_word(KEY));
            }
        }
        local_word_add(X, local_int(STEP_X));
        local_word_add(Y, local_int(STEP_Y));
    }
finish:
    CALLF0(sprite_arena_reload);
    CALLF0(wait_for_key_or_click);
    CALLF0(screen_clear);
    call_far_function_popping(palette_set, 2, 0xfc00, 0xa000);
    set_data_word(PALETTE_CYCLING, !(data_byte(HEADER_FLAGS_HIGH) & 1));
    CALLF0(screen_redraw_all);
}

LIFTED_FAR_UNCHECKED(declaration_of_independence_show) /* void (void) */
{
    frame_enter(0x51e + 2);
    declaration_show_body();
    frame_leave();
}

/* The human player declares independence: the year kept, a war of succession first if there was
 * none, the Declaration signed. The strongest of the other computer players intervenes later,
 * the next offers mercenaries; the intervention force is reckoned from the intervening nation's
 * people, field strength, attack and warships. The others withdraw, the King seizes the units in
 * Europe, the King's nation becomes the Tories (a computer player at war with the rebels, seeing
 * what they saw), the rebels' units' moves are used up (INDEPENDENCE). */
static void declare_independence_body(void)
{
    enum {
        MASK = 4, TORY_BIT = 6, ZERO = 8, X = 0xa, Y = 0xc, I = 0xe, ORDER = 0x12, SCORES = 0x1a,
        UNIT = 0x31c, PLAYER_BIT = 0x31e, VISIBILITY_SEGMENT = 0x320, VISIBILITY = 0x322, NATION = 0x324,
    };
    set_local_word(NATION, player_nation());
    CALLF(european_nation_select, local_word(NATION));
    int16_t year = (int16_t)data_word(YEAR);
    set_data_byte(INDEPENDENCE_YEAR_LOW, (uint8_t)(year % 100));
    set_data_byte(INDEPENDENCE_YEAR_HIGH, (uint8_t)(year / 100));
    set_local_word(ZERO, 0);
    set_data_word(selected_nation_field(EUROPEAN_NATION_BELLS_TOWARD_FATHER), 0);
    if (tory_nation() < 0)
        CALLF0(war_of_succession);
    CALLF(music_change_mood, 3);
    CALLF0(declaration_of_independence_show);
    /* the other nations by strength (ships 3, colonies 2, people 1) */
    for (set_local_word(I, 0); local_int(I) < EUROPEAN_NATION_COUNT; local_word_add(I, 1)) {
        int16_t nation = local_int(I);
        WB(SS, (uint16_t)(local_address(ORDER) + nation), (uint8_t)nation);
        WW(SS, (uint16_t)(local_address(SCORES) + 2 * nation),
           (uint16_t)(nation_statistic(NATION_SHIP_COUNT, nation) * 3 + nation_statistic(NATION_COLONY_COUNTS, nation) * 2 +
                      nation_statistic(NATION_PEOPLE, nation)));
    }
    AX = 4;
    call_far_function_popping(sort_keys_with_bytes, 4, local_address(SCORES), SS, local_address(ORDER), SS);
    set_data_word(MERCENARY_NATION, 0xffff);
    for (set_local_word(I, 0); (int16_t)data_word(MERCENARY_NATION) < 0 && local_int(I) < EUROPEAN_NATION_COUNT; local_word_add(I, 1)) {
        uint8_t nation = RB(SS, (uint16_t)(local_address(ORDER) + local_word(I)));
        if (nation == data_byte(PLAYER_NATION) || nation == data_byte(TORY_NATION))
            continue;
        if ((int16_t)data_word(INTERVENTION_NATION) < 0)
            set_data_word(INTERVENTION_NATION, nation);
        else
            set_data_word(MERCENARY_NATION, nation);
    }
    /* the intervention force, halved, its regulars and cavalry within what its men-of-war carry */
    int16_t helper = (int16_t)data_word(INTERVENTION_NATION);
    int16_t difficulty = data_byte(DIFFICULTY);
    int16_t warships = (int16_t)(nation_unit_type_count(helper, PRIVATEER) + nation_unit_type_count(helper, FRIGATE));
    int16_t easier = (int16_t)((int16_t)(4 - difficulty) >> 1);
    int16_t regulars = (int16_t)(nation_statistic(NATION_PEOPLE, helper) / 10 - difficulty + 8);
    int16_t cavalry = (int16_t)((int16_t)(nation_statistic(NATION_FIELD_STRENGTH, helper) + 1) >> 4) + easier + 1;
    int16_t artillery = (int16_t)(easier + (uint16_t)(data_word((uint16_t)(NATION_ATTACK + 2 * helper)) + 1) / 32 + 3);
    int16_t men_of_war = (int16_t)(easier + warships + 3);
    regulars = (int16_t)((regulars + 1) / 2);
    cavalry = (int16_t)((cavalry + 1) / 2);
    artillery = (int16_t)((artillery + 1) / 2);
    men_of_war = (int16_t)((men_of_war + 1) / 2);
    int16_t carried = (int16_t)(men_of_war * 2);
    set_data_word(force_word(INTERVENTION_UNIT_COUNTS, FORCE_MEN_OF_WAR), U16(men_of_war));
    artillery = carried > artillery ? artillery : carried;
    set_data_word(force_word(INTERVENTION_UNIT_COUNTS, FORCE_ARTILLERY), U16(artillery));
    cavalry = carried > cavalry ? cavalry : carried;
    set_data_word(force_word(INTERVENTION_UNIT_COUNTS, FORCE_CAVALRY), U16(cavalry));
    int16_t room = (int16_t)(men_of_war * 6 - artillery - cavalry);
    set_data_word(force_word(INTERVENTION_UNIT_COUNTS, FORCE_REGULARS), U16(room > regulars ? regulars : room));
    /* the others withdraw; the King seizes the units in Europe */
    for (set_local_word(I, 0); local_int(I) < EUROPEAN_NATION_COUNT; local_word_add(I, 1))
        if (local_int(I) != player_nation() && local_int(I) != tory_nation())
            CALLF(nation_withdraw, local_word(I));
    CALLF(nation_seize_units_in_europe, data_word(PLAYER_NATION));
    CALLF0(tory_nation_set_color);
    set_data_word(HEADER_FLAGS, data_word(HEADER_FLAGS) | HEADER_FLAG_INDEPENDENCE);
    /* the Tories see what the rebels saw (each tile's visibility byte first loses the bits of
       the Tories' nation number, as the original masks it) */
    CALLF(map_visibility_pointer, 0, 0);
    set_local_word(VISIBILITY, AX);
    set_local_word(VISIBILITY_SEGMENT, DX);
    set_local_word(PLAYER_BIT, 0x10 << (data_byte(PLAYER_NATION) & 0x1f));
    set_local_word(TORY_BIT, 0x10 << (data_byte(TORY_NATION) & 0x1f));
    set_local_word(MASK, ~data_word(TORY_NATION));
    for (set_local_word(Y, 0); (int16_t)data_word(MAP_HEIGHT) > local_int(Y); local_word_add(Y, 1))
        for (set_local_word(X, 0); (int16_t)data_word(MAP_WIDTH) > local_int(X); local_word_add(X, 1)) {
            FarPointer seen = far_pointer(local_word(VISIBILITY_SEGMENT), local_word(VISIBILITY));
            set_far_byte(seen, 0, (uint8_t)(far_byte(seen, 0) & (uint8_t)local_word(MASK)));
            if (local_word(PLAYER_BIT) & far_byte(seen, 0))
                set_far_byte(seen, 0, (uint8_t)(far_byte(seen, 0) | (uint8_t)local_word(TORY_BIT)));
            local_word_add(VISIBILITY, 1);
        }
    set_player_control(tory_nation(), 1);
    CALLF(nations_add_relation_flags, local_word(NATION), data_word(TORY_NATION), 0x22);
    CALLF(nations_remove_relation_flags, local_word(NATION), data_word(TORY_NATION), RELATION_PEACE);
    CALLF(map_view_redraw, 1);
    CALLF(message_set_string, 0, player_record(local_int(NATION)) + PLAYER_LEADER_NAME, DS);
    show_advisor(INDEPENDENCE_SECTION, 1);
    for (set_local_word(UNIT, data_word(UNIT_COUNT) - 1); local_int(UNIT) >= 0; local_word_add(UNIT, -1))
        if ((unit_byte(local_int(UNIT), UNIT_NATION) & 0x0f) == (uint8_t)local_word(NATION))
            CALLF(unit_use_up_moves, local_word(UNIT));
    set_data_word(nation_field(local_int(NATION), EUROPEAN_NATION_UNKNOWN_16), 0);
    set_data_word(nation_field(tory_nation(), EUROPEAN_NATION_UNKNOWN_16), 0);
    /* (the Tories lose Hernan Cortes's bit, read directly) */
    uint16_t bits = (uint16_t)(nation_field(tory_nation(), EUROPEAN_NATION_FATHERS) + (HERNAN_CORTES >> 3));
    set_data_byte(bits, (uint8_t)(data_byte(bits) & ~(1 << (HERNAN_CORTES & 7))));
}

LIFTED_FAR_UNCHECKED(nation_declare_independence) /* void (void) */
{
    frame_enter(0x324 + 4);
    declare_independence_body();
    frame_leave();
}

/* ---- the King's forces, the Continental Army, each turn ---- */

/* The King's war chest grows each turn before the declaration (10 + 8 per difficulty level,
 * doubled from 1600, 1700 and 1750); at 1800 he buys a unit for the Royal Expeditionary Force,
 * of the kind it lacks most (cavalry for a third of the regulars, artillery for a quarter, a
 * man-of-war for a tenth of all), and tells the player (KINGBUY). */
static int16_t royal_fund_increase(void)
{
    int16_t increase = (int16_t)(data_byte(DIFFICULTY) * 8 + 10);
    int16_t year = (int16_t)data_word(YEAR);
    if (year >= 1600)
        increase = (int16_t)(increase << 1);
    if (year >= 1700)
        increase = (int16_t)(increase << 1);
    if (year >= 1750)
        increase = (int16_t)(increase << 1);
    return increase;
}

static void king_expand_ref_body(void)
{
    enum { TYPE = 2, INCREASE = 4, KIND = 8 };
    int16_t nation = frame_int(0);
    CALLF(european_nation_select, U16(nation));
    if (header_flag(HEADER_FLAG_INDEPENDENCE))
        return;
    set_local_word(INCREASE, royal_fund_increase());
    uint16_t fund = selected_nation_field(EUROPEAN_NATION_ROYAL_FUND);
    int32_t total = (int32_t)(((uint32_t)data_word((uint16_t)(fund + 2)) << 16 | data_word(fund)) + local_int(INCREASE));
    set_data_word(fund, (uint16_t)total);
    set_data_word((uint16_t)(fund + 2), (uint16_t)((uint32_t)total >> 16));
    if (total < 1800)
        return;
    int16_t regulars = force_count(REF_UNIT_COUNTS, FORCE_REGULARS);
    set_local_word(KIND, FORCE_REGULARS);
    if ((regulars + 2) / 3 > force_count(REF_UNIT_COUNTS, FORCE_CAVALRY))
        set_local_word(KIND, FORCE_CAVALRY);
    if (regulars / 4 > force_count(REF_UNIT_COUNTS, FORCE_ARTILLERY))
        set_local_word(KIND, FORCE_ARTILLERY);
    if ((regulars + force_count(REF_UNIT_COUNTS, FORCE_CAVALRY) + force_count(REF_UNIT_COUNTS, FORCE_ARTILLERY) + 5) / 10 >
        force_count(REF_UNIT_COUNTS, FORCE_MEN_OF_WAR))
        set_local_word(KIND, FORCE_MEN_OF_WAR);
    set_local_word(TYPE, CALLF(war_unit_type, local_word(KIND), data_word(TORY_NATION)));
    force_add(REF_UNIT_COUNTS, local_int(KIND), 1);
    if (!header_flag(HEADER_FLAG_INDEPENDENCE)) {
        set_table_string(0, unit_type_name((uint8_t)local_word(TYPE)));
        show_advisor(KING_BUY_SECTION, 1);
        uint16_t record = data_word(SELECTED_EUROPEAN_NATION_RECORD);
        uint16_t chest = (uint16_t)(record + EUROPEAN_NATION_ROYAL_FUND);
        int32_t left = (int32_t)((uint32_t)data_word((uint16_t)(chest + 2)) << 16 | data_word(chest)) - 1800;
        set_data_word(chest, (uint16_t)left);
        set_data_word((uint16_t)(chest + 2), (uint16_t)((uint32_t)left >> 16));
        /* (the bells gain the nation's colonist units: as the original does) */
        uint16_t bells = (uint16_t)(record + EUROPEAN_NATION_BELLS);
        set_data_word(bells, (uint16_t)(data_word(bells) + nation_statistic(NATION_COLONIST_UNITS, nation)));
    } else {
        CALLF(music_set_next_mood, 3);
        CALLF(message_set_string, 0, (uint16_t)(player_record(player_nation()) + PLAYER_COUNTRY_NAME), DS);
        set_table_string(1, unit_type_name((uint8_t)local_word(TYPE)));
        set_table_string(2, data_word((uint16_t)(HOME_PORT_NAMES + 2 * player_nation())));
        show_advisor(KING_MOBILIZE_SECTION, 1);
    }
}

/* Whether the King's chest stays below 1800 (or the declaration came): nothing is told. */
static int royal_fund_quiet(int16_t nation)
{
    if (header_flag(HEADER_FLAG_INDEPENDENCE))
        return 1;
    uint16_t fund = nation_field(nation, EUROPEAN_NATION_ROYAL_FUND);
    int32_t total = (int32_t)(((uint32_t)data_word((uint16_t)(fund + 2)) << 16 | data_word(fund)) + royal_fund_increase());
    return total < 1800;
}

LIFTED_FAR_CHECKED_WHEN(nation_king_expand_ref, royal_fund_quiet((int16_t)arg_far(0))) /* void (int nation) */
{
    frame_enter(8 + 2);
    king_expand_ref_body();
    frame_leave();
    result_none();
}

/* After the declaration, the colonies of half liberty or more call veteran soldiers and dragoons
 * to the Continental Army (Continental Army, Continental cavalry): the more liberty, the more of
 * their colonists' half (MOBILIZE, MOBILIZE2). */
static void mobilize_continental_army_body(void)
{
    enum { LEFT = 2, LIBERTY = 6, CONVERTED = 8, UNIT = 0xa, COLONY = 0xc };
    int16_t nation = frame_int(0);
    CALLF(music_change_mood, 3);
    for (set_local_word(COLONY, 0); local_int(COLONY) < (int16_t)data_word(COLONY_COUNT); local_word_add(COLONY, 1)) {
        CALLF(colony_select, local_word(COLONY));
        if (selected_colony_byte(COLONY_NATION) != (uint8_t)nation)
            continue;
        set_local_word(LIBERTY, CALLF0(selected_colony_liberty_percent));
        if (local_int(LIBERTY) < 50)
            continue;
        int8_t population = selected_colony_population();
        int16_t half = (int8_t)(population >> 1);
        int16_t called = (int16_t)((int16_t)(population * (local_int(LIBERTY) - 50)) / 50);
        if (called > half)
            called = half;
        set_local_word(LEFT, called < 1 ? 1 : called);
        set_local_word(CONVERTED, 0);
        for (set_local_word(UNIT, stack_at(selected_colony_byte(COLONY_X), selected_colony_byte(COLONY_Y)));
             local_int(LEFT) > 0 && local_int(UNIT) >= 0; set_local_word(UNIT, next_unit_on_tile(local_int(UNIT)))) {
            int16_t unit = local_int(UNIT);
            uint8_t type = unit_type_of(unit);
            if ((type != SOLDIER && type != DRAGOON) || unit_byte(unit, UNIT_SPECIALTY) != VETERAN_SOLDIER)
                continue;
            local_word_add(LEFT, -1);
            CALLF(message_set_string, 0, selected_colony_name(), DS);
            set_table_string(1, unit_type_name(unit_type_of(unit)));
            set_unit_byte(unit, UNIT_TYPE, unit_type_of(unit) == SOLDIER ? CONTINENTAL_ARMY : CONTINENTAL_CAVALRY);
            local_word_add(CONVERTED, 1);
        }
        if (!local_word(CONVERTED))
            continue;
        CALLF(map_view_redraw_tile, selected_colony_byte(COLONY_X), selected_colony_byte(COLONY_Y));
        if (local_word(CONVERTED) == 1) {
            show_advisor(MOBILIZE_SECTION, 1);
        } else {
            set_message_number(0, local_int(CONVERTED));
            show_advisor(MOBILIZE_2_SECTION, 1);
        }
    }
}

LIFTED_FAR_UNCHECKED(nation_mobilize_continental_army) /* void (int nation) */
{
    frame_enter(0xc + 2);
    mobilize_continental_army_body();
    frame_leave();
}

/* The mercenaries' offer: its text ("3 Regulars, Cavalry") and price; when the player has the
 * gold and accepts, the gold is paid and the force arrives. */
static void offer_mercenaries(uint16_t text, int32_t price, uint16_t section)
{
    uint16_t gold = selected_nation_field(EUROPEAN_NATION_GOLD);
    int32_t treasury = (int32_t)((uint32_t)data_word((uint16_t)(gold + 2)) << 16 | data_word(gold));
    if (treasury < price)
        return;
    CALLF(message_set_country_name, 0, 0, data_word(MERCENARY_NATION));
    set_message_number(0, price);
    CALLF(message_set_string, 1, text, SS);
    if (show_advisor(section, 1) != 2)
        return;
    gold = data_word(SELECTED_EUROPEAN_NATION_RECORD) + EUROPEAN_NATION_GOLD;
    treasury = (int32_t)((uint32_t)data_word((uint16_t)(gold + 2)) << 16 | data_word(gold)) - price;
    set_data_word(gold, (uint16_t)treasury);
    set_data_word((uint16_t)(gold + 2), (uint16_t)((uint32_t)treasury >> 16));
    CALLF(foreign_force_arrive, 1);
}

/* A turn of the war: the Tories' (the King's force lands, or the Tories rise when none is left;
 * his force grows with George Washington's bit in the player's fathers, read directly); the
 * rebels' (the Continental Army mobilized once; then the intervention's landings, or now and then
 * mercenaries offered: 2 or more regulars and cavalry or artillery, 100 x (difficulty + 3) x 2 +
 * 0 to 600 each, artillery and cavalry counting double; MERCENARIES). */
static void war_of_independence_turn_body(void)
{
    enum { TEXT = 0x50, PRICE = 0x54, I = 0x56, FORCE = 0x58, ARTILLERY_LEFT = 0x5a };
    int16_t nation = frame_int(0);
    CALLF(european_nation_select, U16(nation));
    if (tory_nation() == nation) {
        uint16_t bits = (uint16_t)(nation_field(player_nation(), EUROPEAN_NATION_FATHERS) + (GEORGE_WASHINGTON >> 3));
        if (data_byte(bits) & (1 << (GEORGE_WASHINGTON & 7)))
            CALLF(nation_king_expand_ref, U16(nation));
        set_local_word(ARTILLERY_LEFT, force_count(REF_UNIT_COUNTS, FORCE_ARTILLERY) > 0);
        set_local_word(FORCE, (force_count(REF_UNIT_COUNTS, FORCE_CAVALRY) > 0) + local_int(ARTILLERY_LEFT) +
                       force_count(REF_UNIT_COUNTS, FORCE_REGULARS));
        if (local_word(FORCE))
            CALLF(ref_land_invasion, data_word(PLAYER_NATION));
        else
            CALLF(tory_uprising, data_word(PLAYER_NATION));
        return;
    }
    uint16_t flags = selected_nation_field(EUROPEAN_NATION_FLAGS);
    if (!(data_byte(flags) & EUROPEAN_NATION_FLAG_ARMY_MOBILIZED)) {
        CALLF(nation_mobilize_continental_army, U16(nation));
        flags = selected_nation_field(EUROPEAN_NATION_FLAGS);
        set_data_byte(flags, (uint8_t)(data_byte(flags) | EUROPEAN_NATION_FLAG_ARMY_MOBILIZED));
        return;
    }
    if (header_flag(HEADER_FLAG_INTERVENTION) && force_count(INTERVENTION_UNIT_COUNTS, FORCE_MEN_OF_WAR)) {
        CALLF(foreign_force_arrive, 0);
        return;
    }
    if (CALLF(random_between, 0, 2))
        return;
    for (set_local_word(I, 0); local_int(I) < 4; local_word_add(I, 1))
        set_data_word(force_word(MERCENARY_FORCE, local_int(I)), 0);
    set_data_word(force_word(MERCENARY_FORCE, FORCE_REGULARS),
                  CALLF(random_between, 2, U16(((int16_t)(4 - data_byte(DIFFICULTY)) >> 1) + 2)));
    if (CALLF(random_between, 0, 1))
        set_data_word(force_word(MERCENARY_FORCE, FORCE_CAVALRY), 1);
    else
        set_data_word(force_word(MERCENARY_FORCE, FORCE_ARTILLERY), 1);
    set_local_word(PRICE, ((int16_t)CALLF(random_between, 0, 6) + (data_byte(DIFFICULTY) + 3) * 2) * 100);
    set_local_word(PRICE, (int16_t)(((force_count(MERCENARY_FORCE, FORCE_ARTILLERY) + force_count(MERCENARY_FORCE, FORCE_CAVALRY)) * 2 +
                          force_count(MERCENARY_FORCE, FORCE_REGULARS)) * local_int(PRICE)));
    WB(SS, local_address(TEXT), 0);
    CALLF(text_append_number, local_address(TEXT), SS, data_word(force_word(MERCENARY_FORCE, FORCE_REGULARS)));
    CALLF(text_append_space, local_address(TEXT));
    CALLF(text_append_table_string, local_address(TEXT), unit_type_name(REGULAR));
    if (force_count(MERCENARY_FORCE, FORCE_CAVALRY)) {
        CALLF(text_append_comma, local_address(TEXT));
        CALLF(text_append_table_string, local_address(TEXT), unit_type_name(CAVALRY));
    }
    if (force_count(MERCENARY_FORCE, FORCE_ARTILLERY)) {
        CALLF(text_append_comma, local_address(TEXT));
        CALLF(text_append_table_string, local_address(TEXT), unit_type_name(ARTILLERY));
    }
    offer_mercenaries(local_address(TEXT), local_int(PRICE), MERCENARIES_SECTION);
}

LIFTED_FAR_UNCHECKED(war_of_independence_turn) /* void (int nation) */
{
    frame_enter(0x5a + 4);
    war_of_independence_turn_body();
    frame_leave();
}

/* Before the declaration, 1 turn in 21, a nation at peace with the player (or his own) offers
 * mercenaries: 1 to 4 dragoons, or 1 to 3 and 1 or 2 artillery; 100 x (difficulty + 4) x 2 + 0
 * to 600 each, artillery counting double (MERCENARIES). */
static void mercenaries_offer_body(void)
{
    enum { TEXT = 0x50, PRICE = 0x54, I = 0x56 };
    if (header_flag(HEADER_FLAG_INDEPENDENCE) || CALLF(random_between, 0, 20))
        return;
    set_data_word(MERCENARY_NATION, CALLF(random_between, 0, 3));
    if ((int16_t)data_word(MERCENARY_NATION) != player_nation() &&
        !(CALLF(nation_relation, data_word(MERCENARY_NATION), data_word(PLAYER_NATION)) & RELATION_PEACE))
        return;
    for (set_local_word(I, 0); local_int(I) < 4; local_word_add(I, 1))
        set_data_word(force_word(MERCENARY_FORCE, local_int(I)), 0);
    set_data_word(force_word(MERCENARY_FORCE, FORCE_REGULARS), CALLF(random_between, 1, 3));
    if (CALLF(random_between, 0, 1)) {
        force_add(MERCENARY_FORCE, FORCE_REGULARS, 1);
    } else {
        set_data_word(force_word(MERCENARY_FORCE, FORCE_ARTILLERY), 1);
        if (!CALLF(random_between, 0, 1))
            force_add(MERCENARY_FORCE, FORCE_ARTILLERY, 1);
    }
    set_local_word(PRICE, ((int16_t)CALLF(random_between, 0, 6) + (data_byte(DIFFICULTY) + 4) * 2) * 100);
    set_local_word(PRICE, (int16_t)(((force_count(MERCENARY_FORCE, FORCE_ARTILLERY) + force_count(MERCENARY_FORCE, FORCE_CAVALRY)) * 2 +
                          force_count(MERCENARY_FORCE, FORCE_REGULARS)) * local_int(PRICE)));
    WB(SS, local_address(TEXT), 0);
    CALLF(text_append_number, local_address(TEXT), SS, data_word(force_word(MERCENARY_FORCE, FORCE_REGULARS)));
    CALLF(text_append_space, local_address(TEXT));
    CALLF(text_append_table_string, local_address(TEXT), unit_type_name(DRAGOON));
    if (force_count(MERCENARY_FORCE, FORCE_CAVALRY)) {
        CALLF(text_append_comma, local_address(TEXT));
        CALLF(text_append_table_string, local_address(TEXT), unit_type_name(CAVALRY));
    }
    if (force_count(MERCENARY_FORCE, FORCE_ARTILLERY)) {
        CALLF(text_append_comma, local_address(TEXT));
        if (force_count(MERCENARY_FORCE, FORCE_ARTILLERY) > 1) {
            CALLF(text_append_number, local_address(TEXT), SS, data_word(force_word(MERCENARY_FORCE, FORCE_ARTILLERY)));
            CALLF(text_append_space, local_address(TEXT));
        }
        CALLF(text_append_table_string, local_address(TEXT), unit_type_name(ARTILLERY));
    }
    offer_mercenaries(local_address(TEXT), local_int(PRICE), MERCENARIES_SECTION_2);
}

LIFTED_FAR_CHECKED_WHEN(mercenaries_offer, header_flag(HEADER_FLAG_INDEPENDENCE)) /* void (void) */
{
    frame_enter(0x56 + 4);
    mercenaries_offer_body();
    frame_leave();
    result_none();
}

/* ---- the rebels' sentiment ---- */

/* The player's nation, and after the declaration the Tories: the war goes on for them. */
static int independence_involved(int16_t nation)
{
    return nation == player_nation() || (header_flag(HEADER_FLAG_INDEPENDENCE) && nation == tory_nation());
}

/* Each nation's turn: after the declaration, the war's turn; before, the nation's rebels in
 * percent (EUROPEAN_NATION_REBEL_PERCENT); for the player's nation the King's force grows, half
 * rebels bring the war of succession, and with 4 people or more each tens of percent gained or
 * lost is told (REBELUP, REBELUP50, REBELDOWN). */
static void update_rebel_sentiment_body(void)
{
    enum { INVOLVED = 2, PERCENT = 0xe };
    int16_t nation = frame_int(0);
    set_local_word(INVOLVED, independence_involved(nation));
    if (header_flag(HEADER_FLAG_INDEPENDENCE)) {
        if (local_word(INVOLVED))
            CALLF(war_of_independence_turn, U16(nation));
        return;
    }
    if (local_word(INVOLVED))
        CALLF(nation_king_expand_ref, U16(nation));
    set_local_word(PERCENT, CALLF(nation_rebel_percent, U16(nation)));
    set_data_byte(nation_field(nation, EUROPEAN_NATION_REBEL_PERCENT), (uint8_t)local_word(PERCENT));
    if (!local_word(INVOLVED))
        return;
    set_data_word(REBEL_PERCENT, local_word(PERCENT));
    if (local_int(PERCENT) >= 50 && tory_nation() < 0)
        CALLF0(war_of_succession);
    if (nation_statistic(NATION_PEOPLE, nation) < 4)
        return;
    int16_t percent = (int16_t)data_word(REBEL_PERCENT);
    if (percent / 10 > (int16_t)data_word(REBEL_PERCENT_ANNOUNCED)) {
        CALLF(music_change_mood, 3);
        set_message_number(0, (int16_t)data_word(REBEL_PERCENT));
        CALLF(message_set_country_name, 0, 0, data_word(PLAYER_NATION));
        show_advisor((int16_t)data_word(REBEL_PERCENT) >= 50 ? REBEL_UP_50_SECTION : REBEL_UP_SECTION, 1);
    } else if ((percent + 4) / 10 < (int16_t)data_word(REBEL_PERCENT_ANNOUNCED)) {
        CALLF(music_change_mood, 1);
        set_message_number(0, (int16_t)data_word(REBEL_PERCENT));
        CALLF(message_set_country_name, 0, 0, data_word(PLAYER_NATION));
        show_advisor(REBEL_DOWN_SECTION, 1);
    } else {
        return;
    }
    set_data_word(REBEL_PERCENT_ANNOUNCED, U16((int16_t)data_word(REBEL_PERCENT) / 10));
}

LIFTED_FAR_CHECKED_WHEN(nation_update_rebel_sentiment, !independence_involved((int16_t)arg_far(0)))
/* void (int nation) */
{
    frame_enter(0x12);
    update_rebel_sentiment_body();
    frame_leave();
    result_none();
}

/* The menu's DECLARE INDEPENDENCE: refused after the declaration (ALREADYREVOLUTION) or below
 * half rebels (TOOTORY); in a multi-player game the player declaring becomes the only human
 * player (MULTIREV); then confirmed (DECLARE). */
static void menu_declare_independence_body(void)
{
    if (header_flag(HEADER_FLAG_INDEPENDENCE)) {
        show_advisor(ALREADY_REVOLUTION_SECTION, 1);
        return;
    }
    if ((int16_t)data_word(REBEL_PERCENT) < 50) {
        set_message_number(0, (int16_t)data_word(REBEL_PERCENT));
        show_advisor(TOO_TORY_SECTION, 1);
        return;
    }
    if (data_byte(MULTIPLAYER_FLAGS) & 0x80) {
        if (show_advisor(MULTI_REVOLUTION_SECTION, 1) != 1)
            return;
        set_data_byte(MULTIPLAYER_FLAGS, data_byte(MULTIPLAYER_FLAGS) & 0x7f);
        set_data_word(PLAYER_NATION, data_word(PLAYING_NATION));
    }
    CALLF(message_set_country_name, 0, 0, data_word(PLAYER_NATION));
    if (show_advisor(DECLARE_SECTION, 1) == 2)
        CALLF0(nation_declare_independence);
}

LIFTED_FAR_UNCHECKED(menu_declare_independence) /* void (void) */
{
    frame_enter(2);
    menu_declare_independence_body();
    frame_leave();
}
