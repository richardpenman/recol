/* The colonies' and the nations' turns (overlay 03): a colony's messages to its player, what it
 * builds completed, its mines depleted, its fort firing on enemy ships; a colony founded or
 * removed, a unit joining one, what the nations know of each other's colonies, the native
 * converts who leave a lonely post. */
#include "natives.h"    /* (the frame and result helpers) */

/* The original's locals (bp - offset). */
static inline uint16_t lea(uint16_t offset) { return frame_local(offset); }
static inline uint16_t lw(uint16_t offset) { return RW(SS, frame_local(offset)); }
static inline void slw(uint16_t offset, uint16_t value) { WW(SS, frame_local(offset), value); }

static inline uint16_t selected_colony(void) { return data_word(SELECTED_COLONY_RECORD); }
static inline uint8_t selected_colony_byte(uint16_t field) { return data_byte((uint16_t)(selected_colony() + field)); }
static inline void set_selected_colony_byte(uint16_t field, uint8_t value)
{
    set_data_byte((uint16_t)(selected_colony() + field), value);
}
static inline uint16_t colony_record_of(int16_t colony) { return (uint16_t)(COLONIES + colony * COLONY_SIZE); }
static inline uint8_t colony_byte_of(int16_t colony, uint16_t field)
{
    return data_byte((uint16_t)(colony_record_of(colony) + field));
}
static inline uint8_t unit_type_field(int16_t unit, uint16_t field) { return unit_type_byte(unit_type_of(unit), field); }
static inline int colony_has(uint16_t building) { return CALLF(current_colony_has_building, building) != 0; }
/* COLONY_ZOOM_REQUESTED as the messages pass it on: 1 the first time (the message offers to show
 * the colony), 0 once asked. */
static inline uint16_t zoom_not_yet_requested(void) { return data_byte(COLONY_ZOOM_REQUESTED) == 0; }

/* A GAME.TXT message about the selected colony (its name %STRING0), shown when it is the human
 * player's: the map view redrawn at x, y (the colony's tile when x is 0; the arguments changed in
 * place) unless the colony screen is open, the advisor, a sound; with `buttons` (and the map
 * shown) the choice of continuing the turn or zooming to the colony. Returns (a byte) 1 when the
 * player chose to zoom, setting the colony screen's information panel to info_mode (if not -1). */
static void selected_colony_show_message_body(void)
{
    uint16_t section = frame_arg(0), buttons = frame_arg(1);
    int16_t info_mode = (int16_t)frame_arg(2);
    uint16_t advisor = frame_arg(5);
    int16_t sound = (int16_t)frame_arg(6);
    uint8_t zoom = 0;
    FarPointer message = far_pointer(0, 0);
    if (data_byte(SELECTED_COLONY_IS_PLAYERS)) {
        if (!data_word(COLONY_SCREEN_OPEN)) {
            if (frame_arg(3) == 0) {
                WW(SS, (uint16_t)(BP + 0xc), selected_colony_byte(COLONY_X));
                WW(SS, (uint16_t)(BP + 0xe), selected_colony_byte(COLONY_Y));
            }
            CALLF(map_view_redraw_area, frame_arg(3), frame_arg(4), frame_arg(3), frame_arg(4), 0);
        }
        CALLF(message_set_string, 0, U16(selected_colony() + COLONY_NAME), DS);
        set_data_word(MESSAGE_ADVISOR, advisor);
        message = load_game_message(section);
        if (!far_pointer_is_null(message)) {
            if (buttons && !data_word(COLONY_SCREEN_OPEN)) {
                add_message_line(message, table_string(data_word(LABEL_CONTINUE_TURN)), 1);
                add_message_line(message, table_string(data_word(LABEL_ZOOM_TO_COLONY)), 2);
            }
            if (sound > 0) {
                AX = U16(sound);
                CALLF0(sound_command);
            }
            if (call_far_function_popping(message_run, 2, message.offset, message.segment) == 2) {
                zoom = 1;
                if (info_mode >= 0)
                    set_data_byte(COLONY_SCREEN_INFO_MODE, (uint8_t)info_mode);
            }
        }
    }
    set_data_word(MESSAGE_ADVISOR, 0xffff);
    if (!far_pointer_is_null(message))
        call_far_function_popping(memory_free, 2, message.offset, message.segment);
    return_word(0);
    return_byte(zoom);
}

LIFTED_FAR_CHECKED_WHEN(selected_colony_show_message, !data_byte(SELECTED_COLONY_IS_PLAYERS))
/* char (section, int buttons, int info_mode, int x, int y, int advisor, int sound) */
{
    frame_open(8, 0);
    selected_colony_show_message_body();
    frame_close();
}

/* A message about the selected colony with the zoom buttons, the information panel at 2 (what is
 * being built) and the advisor 5; the player's wish to zoom kept in COLONY_ZOOM_REQUESTED. */
static void show_colony_news(uint16_t section)
{
    uint8_t zoom = (uint8_t)CALLF(selected_colony_show_message, section, zoom_not_yet_requested(), 2, 0, 0, 5, 0);
    set_data_byte(COLONY_ZOOM_REQUESTED, (uint8_t)(data_byte(COLONY_ZOOM_REQUESTED) | zoom));
}

/* What the selected colony builds is done: a building (a warehouse or a capitol raises a level),
 * or a unit (a wagon train only while the nation has fewer than its colonies: NOMOREWAGONS); the
 * hammers start again and the player hears of it (BUILT, with the music's mood). */
static void selected_colony_complete_production_body(void)
{
    int16_t what = 0;
    int16_t kind = (int16_t)CALLF(production_decode, U16((int8_t)selected_colony_byte(COLONY_PRODUCING)), lea(8));
    what = (int16_t)lw(8);
    if (kind == PRODUCING_NOTHING) {
        return_void();
        return;
    }
    if (kind == PRODUCING_BUILDING) {
        if (colony_has(U16(what))) {
            return_void();
            return;
        }
        if (what == WAREHOUSE_EXPANSION && selected_colony_byte(COLONY_STORAGE_LEVEL) >= 2) {
            show_colony_news(NO_MORE_WAREHOUSE_SECTION);
            return_void();
            return;
        }
        int set_building = 1;
        if (what == WAREHOUSE || what == WAREHOUSE_EXPANSION) {
            set_selected_colony_byte(COLONY_STORAGE_LEVEL, (uint8_t)(selected_colony_byte(COLONY_STORAGE_LEVEL) + 1));
            if (what == WAREHOUSE_EXPANSION) {
                set_selected_colony_byte(COLONY_FLAGS, (uint8_t)(selected_colony_byte(COLONY_FLAGS) | COLONY_FLAG_CHOOSE_PRODUCTION));
                set_building = 0;
            }
        } else if (what == CAPITOL || what == CAPITOL_EXPANSION) {
            set_selected_colony_byte(COLONY_UNKNOWN_96, (uint8_t)(selected_colony_byte(COLONY_UNKNOWN_96) + 1));
            if (what == CAPITOL_EXPANSION)
                set_building = 0;
        }
        if (set_building) {
            CALLF(selected_colony_set_building, U16(what), 1);
            set_selected_colony_byte(COLONY_FLAGS, (uint8_t)(selected_colony_byte(COLONY_FLAGS) | COLONY_FLAG_CHOOSE_PRODUCTION));
        }
    } else if (kind == PRODUCING_UNIT) {
        uint8_t nation = selected_colony_byte(COLONY_NATION);
        uint8_t colonies = data_byte((uint16_t)(NATION_COLONY_COUNTS + nation));
        if (what == WAGON_TRAIN &&
            data_byte((uint16_t)(NATION_UNIT_TYPE_COUNTS + nation * UNIT_TYPE_COUNT + WAGON_TRAIN)) >= colonies) {
            CALLF(message_set_number, 0, colonies, 0);
            show_colony_news(NO_MORE_WAGONS_SECTION);
            set_selected_colony_byte(COLONY_FLAGS, (uint8_t)(selected_colony_byte(COLONY_FLAGS) | COLONY_FLAG_CHOOSE_PRODUCTION));
            return_void();
            return;
        }
        slw(0xa, what);
        slw(4, CALLF(unit_create, U16(what), nation, selected_colony_byte(COLONY_X), selected_colony_byte(COLONY_Y)));
        nation = selected_colony_byte(COLONY_NATION);
        uint16_t count = (uint16_t)(NATION_UNIT_TYPE_COUNTS + nation * UNIT_TYPE_COUNT + what);
        set_data_byte(count, (uint8_t)(data_byte(count) + 1));
        if (what == ARTILLERY && !human_nation(nation)) {
            uint16_t built = (uint16_t)(nation_record(selected_colony_byte(COLONY_NATION)) + EUROPEAN_NATION_AI_ARTILLERY_BUILT);
            set_data_byte(built, (uint8_t)(data_byte(built) + 1));
        }
    }
    set_data_word((uint16_t)(selected_colony() + COLONY_HAMMERS), 0);
    CALLF(production_name, U16((int8_t)selected_colony_byte(COLONY_PRODUCING)));
    CALLF(message_set_string, 1, AX, DX);
    if (data_byte(SELECTED_COLONY_IS_PLAYERS)) {
        int grand = kind == PRODUCING_BUILDING &&
                    (what == PRINTING_PRESS || what == NEWSPAPER || what == ARMORY || what == MAGAZINE);
        CALLF(music_event_mood, grand ? 3 : 2);
    }
    show_colony_news(BUILT_SECTION);
    if (kind == PRODUCING_BUILDING && what != WAREHOUSE_EXPANSION && what != CAPITOL_EXPANSION)
        set_data_word(COLONY_SCREEN_NEW_BUILDING, U16(what));
    if (data_word(COLONY_SCREEN_RUNNING))
        CALLF0(colony_screen_place_buildings);
    return_void();
}

LIFTED_FAR_CHECKED_WHEN(selected_colony_complete_production, !data_byte(SELECTED_COLONY_IS_PLAYERS)) /* (void) */
{
    frame_open(0xa, 1);
    selected_colony_complete_production_body();
    frame_close();
}

/* The selected colony's ore and silver mines (the special resources of its worked tiles, the
 * miners' jobs) are exhausted: the resources gone, the player told (DEPLETION). (The original
 * looks at 6 columns of 5 rows.) */
static void selected_colony_deplete_mines_body(void)
{
    for (int16_t row = 0; row < 5; row++)
        for (int16_t column = 0; column <= 5; column++) {
            int16_t worker = (int8_t)CALLF(selected_colony_tile_worker, U16(column), U16(row));
            if (worker < 0)
                continue;
            int16_t job = (int16_t)CALLF(selected_colony_colonist_job, U16(worker));
            if (job != EXPERT_ORE_MINER && job != EXPERT_SILVER_MINER)
                continue;
            int16_t y = (int16_t)(selected_colony_byte(COLONY_Y) + row - 2);
            int16_t x = (int16_t)(selected_colony_byte(COLONY_X) + column - 2);
            int16_t resource = (int16_t)CALLF(map_special_resource, U16(x), U16(y));
            if (resource != SILVER_DEPOSIT && resource != MINERALS)
                continue;
            CALLF(map_set_flags, U16(x), U16(y), TILE_RESOURCE_USED_UP, 1);
            uint8_t zoom = (uint8_t)CALLF(selected_colony_show_message, DEPLETION_SECTION, zoom_not_yet_requested(),
                                          0xffff, U16(x), U16(y), 3, 0);
            set_data_byte(COLONY_ZOOM_REQUESTED, (uint8_t)(data_byte(COLONY_ZOOM_REQUESTED) | zoom));
        }
    return_void();
}

LIFTED_FAR_CHECKED_WHEN(selected_colony_deplete_mines, !data_byte(SELECTED_COLONY_IS_PLAYERS)) /* (void) */
{
    frame_open(0xe, 0);
    selected_colony_deplete_mines_body();
    frame_close();
}

/* ---- a colony's fort fires on the enemy ships next to it ---- */

/* The first ship in the stack at x, y, or -1. */
static int16_t first_ship_at(int16_t x, int16_t y)
{
    int16_t unit = ai_stack_at(x, y);
    while (unit >= 0 && !is_ship_type(unit_type_of(unit)))
        unit = ai_next_on_tile(unit);
    return unit;
}

/* The ship next to the selected colony (direction d) its fort fires on: another nation's, not at
 * peace with the colony's (a privateer always), or -1. */
static int16_t enemy_ship_in_direction(int d)
{
    int16_t x = (int16_t)(selected_colony_byte(COLONY_X) + direction_dx(d));
    int16_t y = (int16_t)(selected_colony_byte(COLONY_Y) + direction_dy(d));
    if (!CALLF(map_is_water, U16(x), U16(y)))
        return -1;
    int16_t ship = first_ship_at(x, y);
    if (ship < 0)
        return -1;
    int16_t owner = unit_nation_of(ship);
    int16_t nation = selected_colony_byte(COLONY_NATION);
    if (owner == nation)
        return -1;
    if ((CALLF(nation_relation, U16(nation), U16(owner)) & RELATION_PEACE) && unit_type_of(ship) != PRIVATEER)
        return -1;
    return ship;
}

/* The colony's guns: the fort's (1) or fortress' (2) times its artillery + 1, times 4. */
static int16_t fort_strength(uint16_t *fort_name)
{
    int16_t level = 0, guns = 1;
    if (colony_has(FORT)) {
        level = 1;
        *fort_name = data_word((uint16_t)(BUILDINGS + FORT * BUILDING_SIZE + BUILDING_NAME));
    }
    if (colony_has(FORTRESS)) {
        level++;
        *fort_name = data_word((uint16_t)(BUILDINGS + FORTRESS * BUILDING_SIZE + BUILDING_NAME));
    }
    for (int16_t unit = ai_stack_at(selected_colony_byte(COLONY_X), selected_colony_byte(COLONY_Y)); unit >= 0;
         unit = ai_next_on_tile(unit))
        if (unit_type_of(unit) == ARTILLERY)
            guns++;
    return (int16_t)((int16_t)(guns * level) << 2);
}

/* (no ship to fire on: nothing shown, no battle) */
static int fort_holds_fire(void)
{
    if (!colony_has(FORT) && !colony_has(FORTRESS))
        return 1;
    for (int d = 0; d < 8; d++)
        if (enemy_ship_in_direction(d) >= 0)
            return 0;
    return 1;
}

/* The selected colony's fort (or fortress) fires on each enemy ship next to it: a gun unit of
 * the fort's strength attacks it (FORTFIRE shown where the viewing nation sees it). */
static void selected_colony_fire_on_ships_body(void)
{
    uint16_t fort_name = lw(0x16);
    int16_t strength = fort_strength(&fort_name);
    if (strength == 0) {
        return_void();
        return;
    }
    int16_t x = selected_colony_byte(COLONY_X), y = selected_colony_byte(COLONY_Y);
    int16_t nation = selected_colony_byte(COLONY_NATION);
    for (int d = 0; d < 8; d++) {
        int16_t ship = enemy_ship_in_direction(d);
        if (ship < 0)
            continue;
        int16_t tx = (int16_t)(x + direction_dx(d)), ty = (int16_t)(y + direction_dy(d));
        int16_t owner = unit_nation_of(ship);
        CALLF(message_set_table_string, 3, data_word((uint16_t)(UNIT_TYPES + unit_type_of(ship) * UNIT_TYPE_SIZE + UNIT_TYPE_NAME)));
        uint16_t viewer = data_word(VIEWING_NATION);
        int shown = CALLF(map_nation_adjacent, U16(x), U16(y), viewer) != 0 ||
                    (unit_byte(ship, UNIT_NATION) & (0x10 << data_byte(VIEWING_NATION)));
        int16_t gun = (int16_t)CALLF(colony_gun_unit_create, unit_type_byte(ARTILLERY, UNIT_TYPE_ICON), U16(x), U16(y),
                                     U16(nation), U16(strength));
        uint16_t gun_type = (uint16_t)(UNIT_TYPES + COLONY_GUN * UNIT_TYPE_SIZE);
        set_data_byte((uint16_t)(gun_type + UNIT_TYPE_GUNS), (uint8_t)strength);
        set_data_word((uint16_t)(gun_type + UNIT_TYPE_NAME), (uint8_t)fort_name);
        set_data_byte((uint16_t)(gun_type + UNIT_TYPE_MOVES), 8);
        set_unit_byte(gun, UNIT_MOVES_USED, 0);
        if (shown) {
            CALLF(map_view_redraw_area, U16(x), U16(y), U16(x), U16(y), 0);
            CALLF(message_set_table_string, 0, fort_name);
            CALLF(message_set_string, 1, U16(selected_colony() + COLONY_NAME), DS);
            CALLF(message_set_table_string, 2, CALLF(nation_adjective, U16(owner)));
            show_with_advisor(FORT_FIRE_SECTION, 0);
        }
        CALLF(unit_attack, U16(gun), U16(tx), U16(ty), U16(shown), 1);
        CALLF0(colony_gun_unit_delete);
    }
    return_void();
}

LIFTED_FAR_CHECKED_WHEN(selected_colony_fire_on_ships, fort_holds_fire()) /* (void) */
{
    frame_open(0x1a, 1);
    selected_colony_fire_on_ships_body();
    frame_close();
}

/* ---- colonies founded, joined, removed ---- */

/* The unit on the colony's tile joins it (as the colonist it becomes there), after the checks of
 * the colony screen (selected_colony_approve_job_change: messages, questions). */
static void colony_unit_join_body(void)
{
    CALLF(colony_select, frame_arg(0));
    CALLF0(selected_colony_compute_native_claims);
    CALLF0(selected_colony_update);
    int16_t colonist = (int16_t)CALLF(selected_colony_tile_colonist_number, frame_arg(1));
    return_word(CALLF(selected_colony_approve_job_change, U16(colonist), 0));
}

LIFTED_FAR_UNCHECKED(colony_unit_join) /* int (int colony, int unit) */
{
    frame_open(4, 0);
    colony_unit_join_body();
    frame_close();
}

/* The same without the checks. (The result is a local the original never sets.) */
static void colony_unit_join_unchecked_body(void)
{
    CALLF(colony_select, frame_arg(0));
    CALLF0(selected_colony_compute_native_claims);
    CALLF0(selected_colony_update);
    int16_t colonist = (int16_t)CALLF(selected_colony_tile_colonist_number, frame_arg(1));
    CALLF(selected_colony_set_colonist_job, U16(colonist), 0);
    return_word(lw(4));
}

LIFTED_FAR(colony_unit_join_unchecked) /* int (int colony, int unit) */
{
    frame_open(4, 0);
    colony_unit_join_unchecked_body();
    frame_close();
}

/* The nation sees the colony as it is now: its population and its stockade's level. */
LIFTED_FAR(colony_update_seen_by_nation) /* void (int colony, int nation) */
{
    int16_t colony = (int16_t)arg_far(0), nation = (int16_t)arg_far(1);
    uint16_t record = colony_record_of(colony);
    set_data_byte((uint16_t)(record + nation + COLONY_POPULATION_SEEN), data_byte((uint16_t)(record + COLONY_POPULATION)));
    frame_open(0, 1);
    uint16_t level = CALLF(colony_building_level, U16(colony), STOCKADE);
    frame_close();
    set_data_byte((uint16_t)(record + nation + COLONY_STOCKADE_SEEN), (uint8_t)level);
    return_word(level);
}

/* Whether the nation knows of the colony: its own, the whole map revealed, or seen. */
LIFTED_FAR(colony_known_to_nation) /* int (int colony, int nation) */
{
    int16_t colony = (int16_t)arg_far(0);
    uint16_t nation = arg_far(1);
    int known = colony_byte_of(colony, COLONY_NATION) == (uint8_t)nation || data_word(REVEAL_MAP) ||
                data_byte((uint16_t)(colony_record_of(colony) + nation + COLONY_POPULATION_SEEN)) != 0;
    return_word(known ? 1 : 0);
}

/* The goods a new colony's custom house is set to export: all but food, lumber, horses, trade
 * goods, tools and muskets. */
static const uint8_t new_colony_exports[] = {SUGAR, TOBACCO, COTTON, FURS, ORE, SILVER, RUM, CIGARS, CLOTH, COATS};

/* A new colony of the nation at x, y (its founder, a unit on the tile, joins it; -1: none): its
 * index, or -1 when there are already 48 (a human player told: TOOMANYCOLONIES). It starts with a
 * carpenter's shop and a town hall, building a warehouse (docks on the coast), its custom house
 * set to export the goods above; every nation has seen it; Coronado's nations see its
 * surroundings. */
static void colony_create_body(void)
{
    int16_t nation = (int16_t)frame_arg(0), x = (int16_t)frame_arg(1), y = (int16_t)frame_arg(2);
    int16_t founder = (int16_t)frame_arg(3);
    int16_t colony = -1;
    if ((int16_t)data_word(COLONY_COUNT) >= MAXIMUM_COLONY_COUNT) {
        if (human_nation(nation))
            show_game_text(COLONY_CREATE_TOO_MANY_SECTION);
        return_word(U16(colony));
        return;
    }
    uint16_t count = (uint16_t)(NATION_COLONY_COUNTS + nation);
    set_data_byte(count, (uint8_t)(data_byte(count) + 1));
    colony = (int16_t)data_word(COLONY_COUNT);
    set_data_word(COLONY_COUNT, U16(colony + 1));
    CALLF(colony_select, U16(colony));
    CALLF(map_flags_pointer, U16(x), U16(y));
    FarPointer flags = far_pointer_result();
    set_far_byte(flags, 0, (uint8_t)(far_byte(flags, 0) | TILE_HAS_SETTLEMENT));
    uint16_t record = selected_colony();
    set_data_byte((uint16_t)(record + COLONY_NATION), (uint8_t)nation);
    set_data_byte((uint16_t)(record + COLONY_X), (uint8_t)x);
    set_data_byte((uint16_t)(record + COLONY_Y), (uint8_t)y);
    static const uint8_t zeroed[] = {COLONY_AI_FLAGS, COLONY_FLAGS, COLONY_UNKNOWN_1D, COLONY_STORAGE_LEVEL,
                                     COLONY_UNKNOWN_96, COLONY_MINING};
    for (unsigned i = 0; i < sizeof zeroed; i++)
        set_data_byte((uint16_t)(record + zeroed[i]), 0);
    set_data_word((uint16_t)(record + COLONY_KEPT_GOODS), 0);
    set_data_byte((uint16_t)(record + COLONY_AI_WANTED_CARGO), 0xff);
    set_data_byte((uint16_t)(record + COLONY_POPULATION), 0);
    set_data_byte((uint16_t)(record + COLONY_UNKNOWN_8C), 0);
    set_data_byte((uint16_t)(record + COLONY_AI_DEFENDERS_WANTED), 0);
    set_data_byte((uint16_t)(record + COLONY_AI_GOODS_BONUS), 0);
    set_data_word((uint16_t)(record + COLONY_LIBERTY_DENOMINATOR), 100);
    set_data_word((uint16_t)(record + COLONY_LIBERTY_DENOMINATOR + 2), 0);
    set_data_word((uint16_t)(record + COLONY_LIBERTY_NUMERATOR + 2), 0);
    set_data_word((uint16_t)(record + COLONY_LIBERTY_NUMERATOR), 0);
    set_data_word((uint16_t)(record + COLONY_HAMMERS), 0);
    set_data_word((uint16_t)(record + COLONY_HAMMERS_BOUGHT), 0);
    CALLF(crt_memset, U16(record + COLONY_CUSTOM_HOUSE_EXPORTS), 0, 2);
    for (unsigned i = 0; i < sizeof new_colony_exports; i++)
        CALLF(selected_colony_set_export, new_colony_exports[i], 1);
    CALLF(crt_memset, U16(selected_colony() + COLONY_BUILDINGS), 0, 6);
    CALLF(selected_colony_set_building, CARPENTERS_SHOP, 1);
    CALLF(selected_colony_set_building, TOWN_HALL, 1);
    CALLF0(selected_colony_update);
    CALLF(crt_memset, U16(selected_colony() + COLONY_GOODS), 0, 2 * CARGO_COUNT);
    CALLF(crt_memset, U16(selected_colony() + COLONY_TILE_WORKERS), 0xffff, 20);
    if (founder >= 0) {
        int16_t colonist = (int16_t)CALLF(selected_colony_tile_colonist_number, U16(founder));
        if (colonist >= 0)
            CALLF(selected_colony_set_colonist_job, U16(colonist), 0);
        else {
            /* (a founder that cannot be a colonist: an unknown colonist instead) */
            set_data_byte((uint16_t)(colony_record_of(colony) + COLONY_POPULATION), 1);
            CALLF(selected_colony_set_colonist_job, 0, 0);
            CALLF(selected_colony_set_colonist_specialty, 0, NO_SPECIALTY);
        }
    }
    CALLF0(selected_colony_compute_native_claims);
    CALLF0(selected_colony_update);
    for (int16_t other = 0; other < EUROPEAN_NATION_COUNT; other++) {
        record = selected_colony();
        set_data_byte((uint16_t)(record + other + COLONY_POPULATION_SEEN), 1);
        set_data_byte((uint16_t)(record + other + COLONY_STOCKADE_SEEN), 0);
        if ((CALLF(map_visibility, U16(x), U16(y)) & 0xff) & (0x10 << other))
            set_data_byte((uint16_t)(selected_colony() + other + COLONY_POPULATION_SEEN), 1);
    }
    if (CALLF(tile_next_to_water, U16(x), U16(y)) &&
        (uint8_t)CALLF(map_region, data_word(WATER_NEIGHBOUR_X), data_word(WATER_NEIGHBOUR_Y)) == 1) {
        uint16_t field = (uint16_t)(colony_record_of(colony) + COLONY_FLAGS);
        set_data_byte(field, (uint8_t)(data_byte(field) | COLONY_FLAG_COASTAL));
    }
    record = selected_colony();
    set_data_byte((uint16_t)(record + COLONY_PRODUCING), WAREHOUSE);
    if (data_byte((uint16_t)(record + COLONY_FLAGS)) & COLONY_FLAG_COASTAL)
        set_data_byte((uint16_t)(record + COLONY_PRODUCING), DOCKS);
    for (int16_t other = 0; other < EUROPEAN_NATION_COUNT; other++)
        if (CALLF(nation_has_founding_father, U16(other), FRANCISCO_CORONADO))
            CALLF(colony_reveal_area, data_word(SELECTED_COLONY), U16(other));
    return_word(U16(colony));
}

LIFTED_FAR_CHECKED_WHEN(colony_create, (int16_t)data_word(COLONY_COUNT) < MAXIMUM_COLONY_COUNT ||
                                           !human_nation((int16_t)arg_far(0)))
/* int (int nation, int x, int y, int founder) */
{
    frame_open(0xa, 1);
    colony_create_body();
    frame_close();
}

/* Removes a colony: the settlement off the map, the records after it moved down, the trade
 * routes' stops at it removed (the later colonies' renumbered), the European units' home colony
 * forgotten (or renumbered). */
static void colony_delete_body(void)
{
    int16_t colony = (int16_t)frame_arg(0);
    uint16_t record = colony_record_of(colony);
    uint16_t count = (uint16_t)(NATION_COLONY_COUNTS + data_byte((uint16_t)(record + COLONY_NATION)));
    set_data_byte(count, (uint8_t)(data_byte(count) - 1));
    CALLF(map_set_flags, data_byte((uint16_t)(record + COLONY_X)), data_byte((uint16_t)(record + COLONY_Y)),
          TILE_HAS_SETTLEMENT, 0);
    for (int16_t i = colony; i < (int16_t)(data_word(COLONY_COUNT) - 1); i++)
        for (uint16_t w = 0; w < COLONY_SIZE; w += 2)
            set_data_word((uint16_t)(colony_record_of(i) + w), data_word((uint16_t)(colony_record_of((int16_t)(i + 1)) + w)));
    set_data_word(COLONY_COUNT, U16(data_word(COLONY_COUNT) - 1));
    for (int16_t route = 0; route < (int16_t)data_word(TRADE_ROUTE_COUNT); route++) {
        CALLF(trade_route_select, U16(route));
        int16_t stop = (int16_t)(far_byte(data_far_pointer(SELECTED_TRADE_ROUTE), TRADE_ROUTE_STOP_COUNT) - 1);
        for (; stop >= 0; stop--) {
            CALLF(trade_route_select_stop, U16(stop));
            FarPointer selected = data_far_pointer(SELECTED_TRADE_ROUTE_STOP);
            int16_t place = (int16_t)far_word(selected, 0);
            if (place == TRADE_STOP_EUROPE)
                continue;
            if (place == colony)
                CALLF(trade_route_delete_stop, U16(stop));
            else if (place > colony)
                set_far_word(selected, 0, U16(place - 1));
        }
    }
    for (int16_t unit = (int16_t)(data_word(UNIT_COUNT) - 1); unit >= 0; unit--) {
        if ((unit_byte(unit, UNIT_NATION) & 0x0f) >= EUROPEAN_NATION_COUNT)
            continue;
        int8_t home = (int8_t)unit_byte(unit, UNIT_HOME_VILLAGE);
        if (home == (int8_t)colony)
            set_unit_byte(unit, UNIT_HOME_VILLAGE, 0xff);
        else if (home > (int8_t)colony)
            set_unit_byte(unit, UNIT_HOME_VILLAGE, (uint8_t)(home - 1));
    }
    WW(SS, (uint16_t)(BP + 6), 0xffff);     /* (the original counts the units down in the argument) */
    return_void();
}

LIFTED_FAR(colony_delete) /* void (int colony) */
{
    frame_open(8, 2);
    colony_delete_body();
    frame_close();
}

/* A native convert alone on a tile outside any settlement grows restless; after 8 turns he leaves
 * (deleted; a human player told: DEADCONVERTS). Returns 0 when he left. */
static void unit_convert_check_abandoned_body(void)
{
    int16_t unit = (int16_t)frame_arg(0);
    int16_t stays = 1;
    int16_t x = unit_byte(unit, UNIT_X), y = unit_byte(unit, UNIT_Y);
    if (CALLF(map_is_inner_tile, U16(x), U16(y)) && unit_type_of(unit) == COLONIST &&
        unit_byte(unit, UNIT_SPECIALTY) == INDIAN_CONVERT && (int16_t)CALLF(map_settlement_nation, U16(x), U16(y)) < 0 &&
        (int16_t)CALLF(unit_stack_total, U16(unit), STACK_UNITS) < 2) {
        set_unit_byte(unit, UNIT_WORK_TURNS, (uint8_t)(unit_byte(unit, UNIT_WORK_TURNS) + 1));
        if (unit_byte(unit, UNIT_WORK_TURNS) > 8) {
            int16_t nation = unit_nation_of(unit);
            if (human_nation(nation))
                CALLF(map_view_redraw_tile, U16(x), U16(y));
            CALLF(unit_delete, U16(unit));
            stays = 0;
            if (human_nation(nation)) {
                CALLF(map_view_draw_area, U16(x), U16(y), 1, 1, 1);
                show_with_advisor(DEAD_CONVERTS_SECTION, 4);
            }
        }
    }
    return_word(U16(stays));
}

static int convert_leaves_quietly(int16_t unit)
{
    return !human_nation(unit_nation_of(unit)) || (uint8_t)(unit_byte(unit, UNIT_WORK_TURNS) + 1) <= 8;
}

LIFTED_FAR_CHECKED_WHEN(unit_convert_check_abandoned, convert_leaves_quietly((int16_t)arg_far(0))) /* int (int unit) */
{
    frame_open(8, 1);
    unit_convert_check_abandoned_body();
    frame_close();
}

/* ---- a nation's turn ---- */

/* The playing nation's turn: its units see around them (the converts may leave), its damaged
 * ships are repaired (a turn of work each, two on the map: REFIT tells a human player; one
 * repaired in Europe opens the Europe screen), its Europe, voyages and colonies have their turns,
 * its statistics and the rebels' sentiment are worked out; every eighth turn a nation with
 * trouble at sea and no frigate may get one from the King (KINGFRIGATE: a human player accepts it
 * with a tax rise, KINGTAX). */
static void nation_process_turn_body(void)
{
    int16_t nation = (int16_t)data_word(PLAYING_NATION);
    CALLF(turn_indicator_fill, data_byte((uint16_t)(NATION_COLORS + nation)));
    set_data_word(EUROPE_HUMAN_HAS_SHIP, 0);
    set_data_word(EUROPE_HUMAN_SHIP, 0xffff);
    for (int16_t unit = (int16_t)(data_word(UNIT_COUNT) - 1); unit >= 0; unit--) {
        if ((unit_byte(unit, UNIT_NATION) & 0x0f) != (uint8_t)nation)
            continue;
        AX = U16(unit);
        CALLF0(unit_reveal_surroundings);
        if (!CALLF(unit_convert_check_abandoned, U16(unit)) || !is_ship_type(unit_type_of(unit)))
            continue;
        if (!(unit_byte(unit, UNIT_STATUS) & UNIT_STATUS_DAMAGED) || unit_type_of(unit) == ARTILLERY)
            continue;
        set_unit_byte(unit, UNIT_WORK_TURNS, (uint8_t)(unit_byte(unit, UNIT_WORK_TURNS) + 1));
        int16_t x = unit_byte(unit, UNIT_X), y = unit_byte(unit, UNIT_Y);
        if (CALLF(map_is_inner_tile, U16(x), U16(y)))
            set_unit_byte(unit, UNIT_WORK_TURNS, (uint8_t)(unit_byte(unit, UNIT_WORK_TURNS) + 1));
        if ((int16_t)(unit_type_field(unit, UNIT_TYPE_COMBAT) - unit_byte(unit, UNIT_WORK_TURNS)) > 0)
            continue;
        set_unit_byte(unit, UNIT_STATUS, (uint8_t)(unit_byte(unit, UNIT_STATUS) & ~UNIT_STATUS_DAMAGED));
        if (!human_nation(nation))
            continue;
        set_message_string(0, data_word((uint16_t)(UNIT_TYPES + unit_type_of(unit) * UNIT_TYPE_SIZE + UNIT_TYPE_NAME)));
        x = unit_byte(unit, UNIT_X);
        y = unit_byte(unit, UNIT_Y);
        if (CALLF(map_is_inner_tile, U16(x), U16(y))) {
            int16_t colony = (int16_t)CALLF(colony_at, U16(x), U16(y));
            slw(0xa, U16(colony));
            if (colony >= 0)
                CALLF(message_set_string, 1, U16(colony_record_of(colony) + COLONY_NAME), DS);
        } else
            set_message_string(1, data_word((uint16_t)(HOME_PORT_NAMES + 2 * nation)));
        AX = REFIT_SOUND;
        CALLF0(sound_command);
        show_with_advisor(REFIT_SECTION, 0);
        if (!CALLF(map_is_inner_tile, unit_byte(unit, UNIT_X), unit_byte(unit, UNIT_Y)))
            set_data_word(EUROPE_HUMAN_HAS_SHIP, 1);
    }
    CALLF(nation_count_specialties, U16(nation));
    CALLF(nation_europe_turn, U16(nation));
    CALLF0(nation_advance_voyages);
    if (data_word(EUROPE_HUMAN_HAS_SHIP))
        CALLF(europe_screen_run, U16(nation), data_word(EUROPE_HUMAN_SHIP));
    set_data_word((uint16_t)(data_word(SELECTED_EUROPEAN_NATION_RECORD) + EUROPEAN_NATION_BELLS), 0);
    for (int16_t colony = (int16_t)(data_word(COLONY_COUNT) - 1); colony >= 0; colony--)
        if (colony_byte_of(colony, COLONY_NATION) == (uint8_t)nation)
            CALLF(colony_process_turn, U16(colony));
    CALLF(nation_gather_statistics_alias, U16(nation));
    CALLF(nation_update_rebel_sentiment, U16(nation));
    if ((data_byte(AI_COLONIES_NEAR_PRIVATEERS) || data_byte(AI_COLONIES_NEAR_SHIPS) > 3) &&
        data_byte((uint16_t)(NATION_UNIT_TYPE_COUNTS + nation * UNIT_TYPE_COUNT + FRIGATE)) == 0 &&
        !(data_byte(HEADER_FLAGS) & HEADER_FLAG_INDEPENDENCE) && !(data_byte(TURN) & 7)) {
        int16_t accepted = 1;
        if (human_nation(nation)) {
            set_message_string(0, data_word((uint16_t)(DIFFICULTY_NAMES + 2 * data_byte(DIFFICULTY))));
            CALLF(message_set_string, 1, U16(PLAYERS + nation * PLAYER_SIZE + PLAYER_LEADER_NAME), DS);
            set_message_string(2, CALLF(nation_adjective, U16(nation)));
            CALLF(music_play_track, KING_FRIGATE_MUSIC);
            BX = KING_FRIGATE_SECTION;
            accepted = (int16_t)CALLF0(message_show_game_text);
        }
        if (accepted == 1) {
            int16_t place = (int16_t)(nation + EUROPE_OUTBOUND_POSITION_2);
            int16_t frigate = (int16_t)CALLF(unit_create, FRIGATE, U16(nation), U16(place), U16(place));
            if (frigate >= 0) {
                set_unit_byte(frigate, UNIT_ORDERS, ORDERS_NONE);
                uint16_t record = data_word(SELECTED_EUROPEAN_NATION_RECORD);
                uint8_t gx = data_byte((uint16_t)(record + EUROPEAN_NATION_LANDING_X));
                uint8_t gy = data_byte((uint16_t)(record + EUROPEAN_NATION_LANDING_Y));
                set_unit_byte(frigate, UNIT_GOTO_X, gx);
                set_unit_byte(frigate, UNIT_GOTO_Y, gy);
                set_unit_byte(frigate, UNIT_VOYAGE_TURNS, (uint8_t)CALLF(voyage_leg_turns, U16(frigate), gx, gy));
                set_unit_byte(frigate, UNIT_STATUS, (uint8_t)(unit_byte(frigate, UNIT_STATUS) | UNIT_STATUS_KING_FRIGATE));
                if (human_nation(nation))
                    CALLF(nation_change_tax_rate, KING_FRIGATE_TAX_SECTION, 10);
            }
        }
    }
    return_void();
}

LIFTED_FAR_UNCHECKED(nation_process_turn) /* void (void) */
{
    frame_open(0xa, 2);
    nation_process_turn_body();
    frame_close();
}

/* ---- a colony's turn ---- */

/* A message about the selected colony (selected_colony_show_message, at the colony), the zoom
 * buttons offered unless `plain`; the player's wish to zoom kept in COLONY_ZOOM_REQUESTED. */
static void colony_news(uint16_t section, int plain, uint16_t info_mode, uint16_t advisor, uint16_t sound)
{
    uint8_t zoom = (uint8_t)CALLF(selected_colony_show_message, section, plain ? 0 : zoom_not_yet_requested(), info_mode,
                                  0, 0, advisor, sound);
    set_data_byte(COLONY_ZOOM_REQUESTED, (uint8_t)(data_byte(COLONY_ZOOM_REQUESTED) | zoom));
}
static inline int report_on(uint16_t option) { return !(data_word(COLONY_REPORT_OPTIONS) & option); }
static inline uint16_t goods_word(int cargo) { return (uint16_t)(selected_colony() + COLONY_GOODS + 2 * cargo); }
static inline int16_t goods(int cargo) { return (int16_t)data_word(goods_word(cargo)); }
static inline void set_goods(int cargo, int16_t amount) { set_data_word(goods_word(cargo), U16(amount)); }
static inline int16_t net_production(uint16_t cargo) { return (int16_t)CALLF(colony_net_production, cargo, 0); }
static inline void set_number(uint16_t slot, int32_t number)
{
    CALLF(message_set_number, slot, U16(number), U16((uint32_t)number >> 16));
}
static inline void add_long(uint16_t field, int32_t value) { ai_set_data_long(field, ai_data_long(field) + value); }
static inline uint16_t cargo_name(int cargo) { return data_word((uint16_t)(CARGO_NAMES + 2 * cargo)); }
static inline uint16_t specialty_name(int16_t job) { return data_word((uint16_t)(JOBS + job * JOB_SIZE + JOB_NAME)); }
static inline int player_colony(void) { return data_byte(SELECTED_COLONY_IS_PLAYERS) != 0; }
static inline int independence_declared(void) { return (data_byte(HEADER_FLAGS) & HEADER_FLAG_INDEPENDENCE) != 0; }
static inline void colony_flags_set(uint8_t flag, int on)
{
    uint8_t flags = selected_colony_byte(COLONY_FLAGS);
    set_selected_colony_byte(COLONY_FLAGS, (uint8_t)(on ? flags | flag : flags & ~flag));
}

/* The original's locals that its callees see (bp - offset). */
enum {
    TURN_TEXT = 0x5e,       /* a GAME.TXT section's name built, the country's name */
    TURN_TOOLS = 0xc,       /* production_cost's tools */
    TURN_PRODUCED = 0x6e,   /* production_decode's building or unit type */
};

/* The goods (each cargo): the net production added (a computer player's as its colony's
 * production less demand, its food with half the difficulty level more); the custom house sells
 * what it exports above 50 when 100 are there (a computer player's what it chooses; the player's
 * not while foreign ships threaten the colony), the King taking his tax; the player sees the sale
 * in the status line. `before` gets the goods stored before, `spoiling` what of this turn's
 * production lies above the storage capacity. */
static void colony_goods_turn(int16_t nation, int16_t before[16], int16_t spoiling[16], int16_t capacity)
{
    int human = human_nation(nation);
    for (int16_t cargo = 0; cargo < 16; cargo++) {
        before[cargo] = goods(cargo);
        int16_t net = net_production(U16(cargo));
        if (!human)
            net = (int16_t)(data_word((uint16_t)(PRODUCTION + 2 * cargo)) - data_word((uint16_t)(DEMAND + 2 * cargo)));
        if (!human && cargo == FOOD)
            net = (int16_t)(net + (data_byte(DIFFICULTY) >> 1));
        int16_t stored = (int16_t)(goods(cargo) + net);
        set_goods(cargo, stored < 0 ? 0 : stored);
        int exports = 0;
        if (colony_has(CUSTOM_HOUSE) && !((selected_colony_byte(COLONY_AI_FLAGS) & 3) && human))
            exports = human ? CALLF(selected_colony_exports, U16(cargo)) != 0
                            : CALLF(selected_colony_ai_exports, U16(cargo)) != 0;
        if (exports && goods(cargo) >= 100) {
            int16_t amount = (int16_t)(goods(cargo) - 50);
            set_goods(cargo, (int16_t)(goods(cargo) - amount));
            net = (int16_t)(net - amount);
            int16_t price = (int16_t)(CALLF(european_market_sell_price, U16(cargo)) * amount);
            int16_t tax = 0, income = price;
            int8_t rate = (int8_t)data_byte((uint16_t)(data_word(SELECTED_EUROPEAN_NATION_RECORD) + EUROPEAN_NATION_TAX_RATE));
            if (!independence_declared()) {
                int32_t taxed = (int32_t)rate * price;
                tax = (int16_t)call_far_function_popping(crt_long_divide, 4, U16(taxed), U16((uint32_t)taxed >> 16), 100, 0);
                income = (int16_t)(price - tax);
            }
            CALLF(nation_add_gold, data_word(SELECTED_EUROPEAN_NATION), U16(income), U16((int32_t)income >> 16));
            CALLF(european_market_record_sale, U16(cargo), U16(amount));
            uint16_t record = data_word(SELECTED_EUROPEAN_NATION_RECORD);
            add_long((uint16_t)(record + EUROPEAN_NATION_ROYAL_FUND), tax);
            add_long((uint16_t)(record + EUROPEAN_NATION_TRADE_INCOME), income);
            if (human) {
                CALLF(status_hide, 1);
                CALLF(status_append, U16(selected_colony() + COLONY_NAME), DS);
                CALLF(status_append_table_string, data_word(LABEL_SELLS));
                CALLF(status_append_number, U16(amount));
                CALLF(status_append_table_string, cargo_name(cargo));
                CALLF(status_append_table_string, data_word(LABEL_FOR));
                CALLF(status_append_number, U16(price));
                CALLF0(status_remove_last_character);
                CALLF(status_append, FULL_STOP_TEXT, DS);
                if (!independence_declared()) {
                    rate = (int8_t)data_byte((uint16_t)(data_word(SELECTED_EUROPEAN_NATION_RECORD) + EUROPEAN_NATION_TAX_RATE));
                    CALLF(status_append_number, U16(rate));
                    CALLF0(status_remove_last_character);
                    CALLF(status_append_message_label_2, CMESSAGE_TAX);
                    CALLF(status_append_number, U16(tax));
                    CALLF0(status_remove_last_character);
                    CALLF(status_append_message_label_2, CMESSAGE_NET);
                    CALLF(status_append_number, U16(income));
                }
                if (player_colony())
                    CALLF(colony_screen_status_show, 1, 0x78, 0);
            }
        }
        if (cargo != FOOD)
            spoiling[cargo] = (int16_t)CALLF(clamp, U16(goods(cargo) - capacity), 0, U16(net));
        else
            spoiling[cargo] = 0;
        if (data_word((uint16_t)(PRODUCTION + 2 * cargo)) && (net > 0 || (net == 0 && spoiling[cargo] != 0))) {
            uint16_t kept = (uint16_t)(selected_colony() + COLONY_KEPT_GOODS);
            set_data_word(kept, (uint16_t)(data_word(kept) | 1 << cargo));
        }
    }
}

/* The liberty bells (`bells`, made this turn) move the colony's rebel sentiment: a Tory colony
 * after the declaration loses half of them; a colony with more colonists than bells loses a
 * twentieth of its rebels' percentage. The denominator fades by 1/64 and grows with the
 * colonists, the numerator fades by 1/64 and grows with the bells. The player hears of rebel
 * majorities and unanimity won or lost and of the Sons of Liberty's tens; too many tories make the
 * colony inefficient (INEFFICIENT, EFFICIENT). */
static void colony_liberty_turn(int16_t nation, int16_t bells)
{
    int16_t before = (int16_t)CALLF0(selected_colony_liberty_percent);
    if (independence_declared() && selected_colony_byte(COLONY_NATION) == data_byte(TORY_NATION))
        bells = (int16_t)-(bells >> 1);
    else if ((int8_t)selected_colony_byte(COLONY_POPULATION) > bells)
        bells = (int16_t)(bells + before / -20);
    uint16_t record = selected_colony();
    int32_t denominator = ai_data_long((uint16_t)(record + COLONY_LIBERTY_DENOMINATOR));
    denominator -= denominator >> 6;
    if (denominator < 1)
        denominator = 1;
    denominator += (int16_t)((int8_t)selected_colony_byte(COLONY_POPULATION) * 2);
    ai_set_data_long((uint16_t)(record + COLONY_LIBERTY_DENOMINATOR), denominator);
    int32_t numerator = ai_data_long((uint16_t)(record + COLONY_LIBERTY_NUMERATOR));
    numerator += bells - (numerator >> 6);
    if (numerator < 0)
        numerator = 0;
    if (numerator > denominator)
        numerator = denominator;
    ai_set_data_long((uint16_t)(record + COLONY_LIBERTY_NUMERATOR), numerator);
    int16_t percent = (int16_t)CALLF0(selected_colony_liberty_percent);
    set_number(0, percent);
    int rebels_reported = report_on(COLONY_REPORT_NO_REBELS);
    uint16_t text = frame_local(TURN_TEXT);
    WB(SS, text, 0);
    CALLF(text_append_country_name, U16(nation), 0, text);
    CALLF(message_set_string, 1, text, SS);
    uint8_t flags = selected_colony_byte(COLONY_FLAGS);
    if (percent >= 50 && !(flags & COLONY_FLAG_REBEL_MAJORITY)) {
        if (rebels_reported)
            colony_news(REBEL_MAJORITY_SECTION, 0, 0xffff, 1, 0);
        colony_flags_set(COLONY_FLAG_REBEL_MAJORITY, 1);
    } else if (percent >= 100 && !(flags & COLONY_FLAG_REBELS_UNANIMOUS)) {
        if (rebels_reported)
            colony_news(REBEL_UNANIMOUS_SECTION, 0, 0xffff, 1, 0);
        colony_flags_set(COLONY_FLAG_REBELS_UNANIMOUS, 1);
    } else if (percent < 95 && (flags & COLONY_FLAG_REBELS_UNANIMOUS)) {
        if (rebels_reported)
            colony_news(TORY_MINORITY_SECTION, 0, 0xffff, 1, 0);
        colony_flags_set(COLONY_FLAG_REBELS_UNANIMOUS, 0);
    } else if (percent < 50 && (flags & COLONY_FLAG_REBEL_MAJORITY)) {
        if (rebels_reported)
            colony_news(TORY_MAJORITY_SECTION, 0, 0xffff, 1, 0);
        colony_flags_set(COLONY_FLAG_REBEL_MAJORITY, 0);
    } else if (before / 10 < percent / 10) {
        if (report_on(COLONY_REPORT_NO_SONS))
            colony_news(SONS_UP_SECTION, 0, 0xffff, 1, 0);
    } else if ((percent + 4) / 10 < before / 10) {
        if (report_on(COLONY_REPORT_NO_SONS))
            colony_news(SONS_DOWN_SECTION, 0, 0xffff, 1, 0);
    }
    int16_t most = (int16_t)(10 - data_byte(DIFFICULTY));
    int16_t tories = (int16_t)((int16_t)((100 - percent) * (int8_t)selected_colony_byte(COLONY_POPULATION)) / 100);
    if (tories >= most) {
        if (!(selected_colony_byte(COLONY_FLAGS) & COLONY_FLAG_INEFFICIENT) && report_on(COLONY_REPORT_NO_INEFFICIENCY)) {
            set_number(0, most);
            colony_news(INEFFICIENT_SECTION, 0, 0xffff, 5, 0);
        }
        colony_flags_set(COLONY_FLAG_INEFFICIENT, 1);
    } else {
        if ((selected_colony_byte(COLONY_FLAGS) & COLONY_FLAG_INEFFICIENT) && report_on(COLONY_REPORT_NO_INEFFICIENCY))
            colony_news(EFFICIENT_SECTION, 0, 0xffff, 5, 0);
        colony_flags_set(COLONY_FLAG_INEFFICIENT, 0);
    }
}

/* Training: the colonists gain experience; a teacher (at most three teach) whose pupil's time is
 * up (4, 6 or 8 turns by the skill he teaches) trains a colonist without skill picked at random
 * (a criminal becomes a servant, a servant a free colonist, a free colonist the teacher's
 * expert); TRAINFAIL when nobody is left to train. Colonists working beside the natives' know-how
 * (sugar, tobacco, cotton, furs) may learn it when the nation has no such expert yet. */
static void colony_training_turn(void)
{
    int16_t pupils[64], graduates[3];
    int16_t pupil_count = 0, graduate_count = 0;
    for (int16_t colonist = 0; colonist < (int8_t)selected_colony_byte(COLONY_POPULATION); colonist++) {
        int16_t experience = (int16_t)CALLF(selected_colony_colonist_experience, U16(colonist));
        int16_t job = (int16_t)CALLF(selected_colony_colonist_job, U16(colonist));
        experience++;
        int16_t specialty = (int16_t)CALLF(selected_colony_colonist_specialty, U16(colonist));
        if (specialty == PETTY_CRIMINAL || specialty == INDENTURED_SERVANT || specialty == NO_SPECIALTY ||
            specialty == FREE_COLONIST)
            pupils[pupil_count++ & 63] = colonist;
        if (job == EXPERT_TEACHER && graduate_count < 3) {
            if (specialty == NO_SPECIALTY)
                specialty = INDENTURED_SERVANT;
            int16_t skill = (int16_t)data_word((uint16_t)(JOBS + specialty * JOB_SIZE + JOB_SKILL));
            if (skill < 4) {
                int16_t turns = skill == 1 ? 4 : skill == 2 ? 6 : 8;
                if (experience >= turns) {
                    graduates[graduate_count++] = specialty;
                    experience = 0;
                }
            }
        }
        CALLF(selected_colony_set_colonist_experience, U16(colonist), U16(experience));
    }
    for (int16_t i = 0; i < graduate_count; i++) {
        if (pupil_count == 0) {
            colony_news(TRAIN_FAIL_SECTION, 0, 0xffff, 2, TRAINING_SOUND);
            break;
        }
        if (player_colony())
            CALLF(music_set_next_mood, 2);
        int16_t pick = random_number(0, (int16_t)(pupil_count - 1));
        int16_t pupil = pupils[pick];
        CALLF(message_set_string, 0, U16(selected_colony() + COLONY_NAME), DS);
        int16_t specialty = (int16_t)CALLF(selected_colony_colonist_specialty, U16(pupil));
        uint16_t section;
        if (specialty == PETTY_CRIMINAL) {
            CALLF(selected_colony_set_colonist_specialty, U16(pupil), INDENTURED_SERVANT);
            section = TRAIN_CRIMINAL_SECTION;
        } else if (specialty == INDENTURED_SERVANT) {
            CALLF(selected_colony_set_colonist_specialty, U16(pupil), NO_SPECIALTY);
            section = TRAIN_INDENTURED_SECTION;
        } else {
            CALLF(selected_colony_set_colonist_specialty, U16(pupil), U16(graduates[i]));
            set_message_string(1, specialty_name(graduates[i]));
            section = TRAIN_PROFESSION_SECTION;
        }
        if (report_on(COLONY_REPORT_NO_TRAINING))
            colony_news(section, 0, 0xffff, 2, TRAINING_SOUND);
        for (int16_t k = pick; k < pupil_count - 1; k++)
            pupils[k] = pupils[k + 1];
        pupil_count--;
    }
    for (int16_t colonist = 0; colonist < (int8_t)selected_colony_byte(COLONY_POPULATION); colonist++) {
        int16_t job = (int16_t)CALLF(selected_colony_colonist_job, U16(colonist));
        int16_t specialty = (int16_t)CALLF(selected_colony_colonist_specialty, U16(colonist));
        if (specialty == INDIAN_CONVERT || CALLF(specialty_is_expert, U16(specialty)) || job < 1 || job > 4 ||
            data_byte((uint16_t)(SPECIALTY_COUNTS + job)))
            continue;
        int16_t odds = 99;
        if (specialty == INDENTURED_SERVANT)
            odds = 199;
        if (specialty == PETTY_CRIMINAL)
            odds = (int16_t)(odds + 200);
        if (random_number(0, odds) != 0)
            continue;
        set_data_byte((uint16_t)(SPECIALTY_COUNTS + job), (uint8_t)(data_byte((uint16_t)(SPECIALTY_COUNTS + job)) + 1));
        CALLF(selected_colony_set_colonist_specialty, U16(colonist), U16(job));
        set_message_string(1, specialty_name(job));
        if (report_on(COLONY_REPORT_NO_TRAINING))
            colony_news(TRAIN_NATIVE_SECTION, 0, 0xffff, 2, TRAINING_SOUND);
    }
}

/* Food: enough stored makes a new colonist (NEWCOLONIST); a shortage (a computer player's only
 * from 3 on) starves a colonist when no food was stored (not at the two easiest levels before
 * 1520, rarely after), otherwise the player is warned (FOOD1 in the first season, FOOD2); a colony
 * starved empty vanishes. Low food is reported (FOODLOW). Returns 0 when the colony is gone. */
static int colony_food_turn(int16_t nation, int16_t food_before)
{
    int16_t needed = (int16_t)CALLF(colony_food_for_new_colonist, 0, 0);
    if (goods(FOOD) >= needed) {
        set_goods(FOOD, (int16_t)(goods(FOOD) - needed));
        CALLF(unit_create, COLONIST, U16(nation), selected_colony_byte(COLONY_X), selected_colony_byte(COLONY_Y));
        colony_news(NEW_COLONIST_SECTION, 0, 0xffff, 4, 0);
    }
    if (!human_nation(nation) && (int16_t)data_word(DEMAND_BEYOND_STOCK) < 3)
        set_data_word(DEMAND_BEYOND_STOCK, 0);
    if (data_word(DEMAND_BEYOND_STOCK)) {
        CALLF(random_reseed, data_word(GAME_RANDOM_SEED));
        int first_season = data_word(SEASON) == 0;
        int16_t deaths = food_before ? 0 : 1;
        if (data_byte(DIFFICULTY) <= 1 &&
            ((int16_t)data_word(YEAR) < 1520 || random_number(0, (int16_t)(2 - data_byte(DIFFICULTY))) != 0))
            deaths = 0;
        if (deaths == 0) {
            if (player_colony())
                CALLF(music_event_mood, 1);
            colony_news(first_season ? FOOD_1_SECTION : FOOD_2_SECTION, 0, 0, 5, 0);
        } else if ((int8_t)selected_colony_byte(COLONY_POPULATION) == deaths) {
            if (player_colony())
                CALLF(music_change_mood, 1);
            colony_news(VANISH_SECTION, 1, 0xffff, 5, 0);
        } else {
            if (player_colony())
                CALLF(music_change_mood, 1);
            colony_news(first_season ? STARVE_1_SECTION : STARVE_2_SECTION, 0, 0, 5, 0);
        }
        for (int16_t i = 0; i < deaths; i++)
            CALLF(selected_colony_remove_colonist,
                  U16(random_number(0, (int16_t)((int8_t)selected_colony_byte(COLONY_POPULATION) - 1))));
        if (selected_colony_byte(COLONY_POPULATION) == 0) {
            CALLF(colony_delete, data_word(SELECTED_COLONY));
            return 0;
        }
    } else if (data_word(DEMAND_BEYOND_PRODUCTION) && (int16_t)(data_word(DEMAND_BEYOND_PRODUCTION) << 2) > goods(FOOD) &&
               report_on(COLONY_REPORT_NO_FOOD_LOW)) {
        if (player_colony())
            CALLF(music_set_next_mood, 1);
        set_number(0, goods(FOOD));
        colony_news(FOOD_LOW_SECTION, 0, 0xffff, 5, 0);
    }
    return 1;
}

/* The raw materials the colony's industries ran short of, making nothing. */
static void colony_shortages_turn(void)
{
    static const struct {
        uint8_t raw, product;
        uint16_t section;
    } shortages[] = {
        {LUMBER, PRODUCTION_HAMMERS, LUMBER_SECTION}, {COTTON, CLOTH, COTTON_SECTION},
        {TOBACCO, CIGARS, TOBACCO_SECTION},           {SUGAR, RUM, CANE_SUGAR_SECTION},
        {FURS, COATS, FURS_SECTION},
    };
    if (!report_on(COLONY_REPORT_NO_RAW_MATERIALS))
        return;
    for (unsigned i = 0; i < sizeof shortages / sizeof *shortages; i++)
        if (data_word((uint16_t)(DEMAND_BEYOND_STOCK + 2 * shortages[i].raw)) && net_production(shortages[i].product) == 0)
            colony_news(shortages[i].section, 0, 0, 5, 0);
    if (data_word((uint16_t)(DEMAND_BEYOND_STOCK + 2 * ORE))) {
        /* (the original compares the muskets' net production with the tools') */
        int16_t muskets = net_production(MUSKETS);
        if (net_production(TOOLS) == muskets)
            colony_news(ORE_SECTION, 0, 0, 5, 0);
    }
    if (data_word((uint16_t)(DEMAND_BEYOND_STOCK + 2 * TOOLS)) && net_production(MUSKETS) == 0)
        colony_news(TOOLS_SECTION, 0, 0, 5, 0);
}

/* The hammers: what the colony builds is done when they and the tools are there (ALREADYHAVE a
 * building the colony has; NEEDTOOLS tells the player of the tools missing, a computer player
 * gets them). Returns 0 when the original goes on without looking at the storage capacity
 * again. */
static int colony_production_turn(int16_t nation)
{
    uint16_t hammers = (uint16_t)(selected_colony() + COLONY_HAMMERS);
    int16_t total = (int16_t)(data_word(hammers) + net_production(PRODUCTION_HAMMERS));
    hammers = (uint16_t)(selected_colony() + COLONY_HAMMERS);
    set_data_word(hammers, U16(total < 0 ? 0 : total));
    int16_t cost = (int16_t)CALLF(production_cost, U16((int8_t)selected_colony_byte(COLONY_PRODUCING)), frame_local(TURN_TOOLS));
    int16_t tools = (int16_t)RW(SS, frame_local(TURN_TOOLS));
    if (cost > (int16_t)data_word((uint16_t)(selected_colony() + COLONY_HAMMERS)) ||
        (int8_t)selected_colony_byte(COLONY_PRODUCING) < 0)
        return 1;
    int16_t kind = (int16_t)CALLF(production_decode, U16((int8_t)selected_colony_byte(COLONY_PRODUCING)),
                                  frame_local(TURN_PRODUCED));
    int16_t what = (int16_t)RW(SS, frame_local(TURN_PRODUCED));
    if (kind == PRODUCING_BUILDING && colony_has(U16(what))) {
        colony_flags_set(COLONY_FLAG_CHOOSE_PRODUCTION, 1);
        if (human_nation(nation)) {
            CALLF(production_name, U16((int8_t)selected_colony_byte(COLONY_PRODUCING)));
            CALLF(message_set_string, 1, AX, DX);
            colony_news(ALREADY_HAVE_SECTION, 0, 2, 5, 0);
        }
        return 0;
    }
    if (goods(TOOLS) < tools) {
        if (!human_nation(nation))
            set_goods(TOOLS, tools);
        else if (report_on(COLONY_REPORT_NO_TOOLS_NEEDED)) {
            CALLF(production_name, U16((int8_t)selected_colony_byte(COLONY_PRODUCING)));
            CALLF(message_set_string, 1, AX, DX);
            set_number(0, tools);
            set_number(1, goods(TOOLS));
            uint16_t text = frame_local(TURN_TEXT);
            CALLF(crt_strcpy, text, NEED_TOOLS_SECTION);
            if (goods(TOOLS) == 0)
                CALLF(crt_strcat, text, NEED_TOOLS_NONE_SUFFIX);
            colony_news(text, 0, 2, 5, 0);
        }
    }
    if (goods(TOOLS) >= tools) {
        set_goods(TOOLS, (int16_t)(goods(TOOLS) - tools));
        CALLF0(selected_colony_complete_production);
    }
    return 1;
}

/* The goods above the storage capacity spoil (but for what the colony made spoiling this turn:
 * SPOIL1 names a single cargo, SPOIL2 more; SPOIL3 and SPOIL4 with a warehouse expansion); a
 * computer player sells them in Europe first (its surplus muskets and horses kept for its army). */
static void colony_storage_turn(int16_t spoiling[16], int16_t capacity)
{
    /* (worked out, not used: the lumber the lumberjacks keep) */
    int16_t lumber_kept = (int16_t)(data_byte(COLONY_TILE_OTHER_CARGO) == LUMBER ? 1 : 0);
    lumber_kept = (int16_t)(lumber_kept + 2 * (int16_t)CALLF(selected_colony_count_job, EXPERT_LUMBERJACK));
    (void)lumber_kept;
    int16_t spoiled_kinds = 0, last_cargo = 0, last_amount = 0;
    for (int16_t cargo = 1; cargo < 16; cargo++) {
        int16_t over = (int16_t)(goods(cargo) - capacity);
        if (over <= 0)
            continue;
        if (!human_nation(selected_colony_byte(COLONY_NATION))) {
            int16_t sold = over;
            uint16_t record = nation_record(selected_colony_byte(COLONY_NATION));
            if (cargo == MUSKETS)
                for (; sold >= 50; sold = (int16_t)(sold - 50))
                    set_data_byte((uint16_t)(record + EUROPEAN_NATION_AI_SURPLUS_MUSKETS),
                                  (uint8_t)(data_byte((uint16_t)(record + EUROPEAN_NATION_AI_SURPLUS_MUSKETS)) + 1));
            if (cargo == HORSES) {
                uint16_t horses = (uint16_t)(record + EUROPEAN_NATION_AI_SURPLUS_HORSES);
                set_data_word(horses, U16(data_word(horses) + sold));
                sold = 0;
            }
            CALLF(european_market_record_sale, U16(cargo), U16(sold));
            uint16_t trade = (uint16_t)(data_word(SELECTED_EUROPEAN_NATION_RECORD) + 4 * cargo);
            add_long((uint16_t)(trade + EUROPEAN_NATION_TRADE_VOLUME), cargo);  /* (sic: the cargo's number) */
            int16_t value = (int16_t)(data_byte((uint16_t)(EUROPEAN_SELL_PRICES + selected_colony_byte(COLONY_NATION) * 16 +
                                                           cargo)) * sold);
            add_long((uint16_t)(trade + EUROPEAN_NATION_TRADE_GOLD), value);
            add_long((uint16_t)(data_word(SELECTED_EUROPEAN_NATION_RECORD) + EUROPEAN_NATION_GOLD), value);
        }
        if (spoiling[cargo] >= over) {
            set_goods(cargo, capacity);
            continue;
        }
        over = (int16_t)(over - spoiling[cargo]);
        set_goods(cargo, (int16_t)(goods(cargo) - spoiling[cargo]));
        last_amount = goods(cargo) > over ? over : goods(cargo);
        if (last_amount < 2)
            last_amount = 0;
        if (last_amount) {
            spoiled_kinds++;
            last_cargo = cargo;
        }
        set_goods(cargo, (int16_t)(goods(cargo) - last_amount));
    }
    if (spoiled_kinds) {
        uint16_t text = frame_local(TURN_TEXT);
        if (spoiled_kinds == 1) {
            ai_set_data_long(MESSAGE_NUMBERS, last_amount);
            FarPointer name = table_string(cargo_name(last_cargo));
            CALLF(crt_far_strcpy, MESSAGE_STRINGS + MESSAGE_STRING_SIZE, DS, name.offset, name.segment);
            CALLF(crt_strcpy, text, SPOIL_1_SECTION);
        } else
            CALLF(crt_strcpy, text, SPOIL_2_SECTION);
        if (selected_colony_byte(COLONY_STORAGE_LEVEL) >= 2)
            WB(SS, (uint16_t)(text + 5), (uint8_t)(RB(SS, (uint16_t)(text + 5)) + 2));
        colony_news(text, 0, 0, 5, 0);
    }
}

/* The player hears of each kind of goods reaching another hundred (CARGOREADY0; 1 at the
 * capacity, 2 at a warehouse expansion's); the tutorial suggests shipping it to Europe. */
static void colony_cargo_ready_turn(const int16_t before[16], int16_t capacity)
{
    if (!player_colony() || !report_on(COLONY_REPORT_NO_CARGO_READY))
        return;
    for (int16_t cargo = 0; cargo < 16; cargo++) {
        if (goods(cargo) / 100 <= before[cargo] / 100 || cargo == FOOD)
            continue;
        CALLF(music_set_next_mood, 2);
        set_message_string(1, cargo_name(cargo));
        ai_set_data_long(MESSAGE_NUMBERS, capacity);
        uint16_t text = frame_local(TURN_TEXT);
        CALLF(crt_strcpy, text, CARGO_READY_SECTION);
        if (goods(cargo) == capacity)
            WB(SS, (uint16_t)(text + 10), selected_colony_byte(COLONY_STORAGE_LEVEL) >= 2 ? '2' : '1');
        colony_news(text, 0, 0xffff, 5, 0);
        if (human_nation(selected_colony_byte(COLONY_NATION)) && (data_byte(HEADER_FLAGS) & HEADER_FLAG_TUTORIAL) &&
            !(data_byte(HEADER_TUTORIAL_SHOWN_2) & TUTORIAL_CARGO_READY) &&
            (colony_byte_of((int16_t)data_word(SELECTED_COLONY), COLONY_FLAGS) & COLONY_FLAG_COASTAL)) {
            set_number(0, goods(cargo));
            set_message_string(0, cargo_name(cargo));
            CALLF(message_set_string, 1, U16(selected_colony() + COLONY_NAME), DS);
            set_message_string(2, data_word((uint16_t)(HOME_PORT_NAMES + 2 * selected_colony_byte(COLONY_NATION))));
            show_with_advisor(CARGO_READY_TUTORIAL_SECTION, 0);
            set_data_byte(HEADER_TUTORIAL_SHOWN_2, (uint8_t)(data_byte(HEADER_TUTORIAL_SHOWN_2) | TUTORIAL_CARGO_READY));
        }
    }
}

/* A colony's turn: its fort fires, its bells go to the nation's liberty, its goods are made,
 * sold and stored, its rebels counted, its colonists trained, fed (or starved), what it builds
 * advanced, the surplus spoiled, its crosses added to the nation's; its mines may be depleted;
 * the player may zoom to it (the colony screen). */
static void colony_process_turn_body(void)
{
    int16_t colony = (int16_t)frame_arg(0);
    int16_t before[16], spoiling[16];
    set_data_byte(COLONY_ZOOM_REQUESTED, 0);
    CALLF(colony_select, U16(colony));
    int16_t nation = selected_colony_byte(COLONY_NATION);
    CALLF(european_nation_select, U16(nation));
    CALLF0(selected_colony_fire_on_ships);
    CALLF0(selected_colony_compute_native_claims);
    CALLF0(selected_colony_update);
    int16_t bells = net_production(PRODUCTION_BELLS);
    CALLF(nation_add_liberty_bells, U16(nation), U16(bells));
    int16_t capacity = (int16_t)CALLF0(selected_colony_storage_capacity);
    int16_t food_before = goods(FOOD);
    set_data_word((uint16_t)(selected_colony() + COLONY_KEPT_GOODS), 0);
    colony_goods_turn(nation, before, spoiling, capacity);
    colony_liberty_turn(nation, bells);
    for (int16_t cargo = 1; cargo < 16; cargo++) {
        int16_t over = (int16_t)(goods(cargo) - capacity);
        if (over > spoiling[cargo])
            over = spoiling[cargo];
        spoiling[cargo] = over < 0 ? 0 : over;
    }
    colony_training_turn();
    if (!colony_food_turn(nation, food_before)) {
        set_data_word(COLONY_SCREEN_NEW_BUILDING, 0xffff);
        return_void();
        return;
    }
    colony_shortages_turn();
    if (colony_production_turn(nation))
        capacity = (int16_t)CALLF0(selected_colony_storage_capacity);
    uint16_t crosses = (uint16_t)(nation_record(nation) + EUROPEAN_NATION_CROSSES);
    set_data_word(crosses, U16(data_word(crosses) + data_word((uint16_t)(PRODUCTION + 2 * PRODUCTION_CROSSES))));
    colony_storage_turn(spoiling, capacity);
    colony_cargo_ready_turn(before, capacity);
    for (; data_byte(RESOURCE_MINING); set_data_byte(RESOURCE_MINING, (uint8_t)(data_byte(RESOURCE_MINING) - 1))) {
        if (random_number(0, (int16_t)(data_byte(DIFFICULTY) + 1)) == 0)
            continue;
        uint8_t mined = (uint8_t)(selected_colony_byte(COLONY_MINING) + 1);
        set_selected_colony_byte(COLONY_MINING, mined);
        if (mined >= 50) {
            set_selected_colony_byte(COLONY_MINING, (uint8_t)(mined - 50));
            CALLF0(selected_colony_deplete_mines);
        }
    }
    if (data_byte(COLONY_ZOOM_REQUESTED))
        CALLF(colony_screen_run, data_word(SELECTED_COLONY));
    set_data_word(COLONY_SCREEN_NEW_BUILDING, 0xffff);
    return_void();
}

/* (checked for a computer player's colony before the declaration whose fort has no ship to fire
 * on: nothing shown, nobody asked) */
static int colony_turn_quiet(int16_t colony)
{
    if (colony < 0 || colony >= (int16_t)data_word(COLONY_COUNT))
        return 0;
    if (human_nation(colony_byte_of(colony, COLONY_NATION)) || independence_declared())
        return 0;
    uint16_t selected = data_word(SELECTED_COLONY), record = data_word(SELECTED_COLONY_RECORD);
    set_data_word(SELECTED_COLONY, U16(colony));
    set_data_word(SELECTED_COLONY_RECORD, colony_record_of(colony));
    int quiet = fort_holds_fire();
    set_data_word(SELECTED_COLONY, selected);
    set_data_word(SELECTED_COLONY_RECORD, record);
    return quiet;
}

LIFTED_FAR_CHECKED_WHEN(colony_process_turn, colony_turn_quiet((int16_t)arg_far(0))) /* void (int colony) */
{
    frame_open(0x12c, 2);
    colony_process_turn_body();
    frame_close();
}

/* ---- the end of the game ---- */

static inline uint16_t player_field(int16_t nation, uint16_t field) { return (uint16_t)(PLAYERS + nation * PLAYER_SIZE + field); }
static inline uint16_t difficulty_name(void) { return data_word((uint16_t)(DIFFICULTY_NAMES + 2 * data_byte(DIFFICULTY))); }
enum { END_TEXT = 0x56 };   /* (bp - offset: a GAME.TXT section's name built) */

/* The game over: the score shown (unless already final), the game stops. */
static void game_over(void)
{
    if (!(data_byte(HEADER_FLAGS) & HEADER_FLAG_SCORING_COMPLETE))
        CALLF0(game_end_show_score);
    set_data_word(DEMONSTRATION_RUNNING, 0);
}

/* After the declaration: the war of independence won (the King's regulars, cavalry and artillery
 * in the New World down to a handful, his force nearly spent: WINNING, KINGLOSE) or lost (no
 * colony on the coast or none at all, or the tories nine in ten: LOSING1-3, KINGWIN), or the player
 * warned (WARN1-3). Returns 0 when the game is lost, 2 when the war is won, else 1. */
static int independence_war_check(void)
{
    int16_t player = (int16_t)data_word(PLAYER_NATION), tory = (int16_t)data_word(TORY_NATION);
    uint16_t flags = data_word(HEADER_FLAGS);
    int contest = data_byte((uint16_t)(NATION_COLONY_COUNTS + tory)) == 0 || (flags & HEADER_FLAG_KING_SURRENDERS);
    if (contest) {
        int16_t regulars = 0;
        for (int16_t unit = 0; unit < (int16_t)data_word(UNIT_COUNT); unit++)
            if ((unit_byte(unit, UNIT_NATION) & 0x0f) == (uint8_t)tory) {
                uint8_t type = unit_type_of(unit);
                if (type == REGULAR || type == CAVALRY || type == ARTILLERY)
                    regulars++;
            }
        int16_t few = (flags & HEADER_FLAG_TORY_CAPTURE) ? 8 : 1;
        contest = few > regulars || (flags & HEADER_FLAG_KING_SURRENDERS);
        if (contest) {
            int16_t force = (int16_t)((data_word((uint16_t)(REF_UNIT_COUNTS + 6)) != 0) +
                                      (data_word((uint16_t)(REF_UNIT_COUNTS + 2)) != 0) + data_word(REF_UNIT_COUNTS));
            contest = force < 4 || (flags & HEADER_FLAG_KING_SURRENDERS);
        }
    }
    if (contest) {
        CALLF(message_set_string, 0, player_field(player, PLAYER_LEADER_NAME), DS);
        CALLF(message_set_string, 1, player_field(player, PLAYER_COUNTRY_NAME), DS);
        CALLF(music_change_mood, 3);
        BX = WINNING_SECTION;
        CALLF0(message_show_game_text);
        CALLF(king_audience_show, 1, 2, KING_LOSE_SECTION);
        set_data_byte(HEADER_FLAGS, (uint8_t)(data_byte(HEADER_FLAGS) | HEADER_FLAG_INDEPENDENCE_WON));
        set_data_word(INDEPENDENCE_WON_PENDING, 1);
        return 2;
    }
    int16_t coastal = 0;
    for (int16_t colony = 0; colony < (int16_t)data_word(COLONY_COUNT); colony++) {
        CALLF(colony_select, U16(colony));
        if (selected_colony_byte(COLONY_NATION) == (uint8_t)player && (selected_colony_byte(COLONY_FLAGS) & COLONY_FLAG_COASTAL))
            coastal++;
    }
    int16_t lost = 0, warned = 0;
    if (coastal < 3)
        warned = 1;
    if (coastal == 0)
        lost = 1;
    int16_t tories = (int16_t)(data_byte((uint16_t)(NATION_POPULATION + tory)) + 1);
    int16_t rebels = (int16_t)(data_byte((uint16_t)(NATION_POPULATION + player)) + 1);
    int16_t percent = (int16_t)((int16_t)(tories * 100) / (int16_t)(rebels + tories));
    if (percent >= 80)
        warned = 3;
    if (percent >= 90)
        lost = 3;
    if (data_byte((uint16_t)(NATION_COLONY_COUNTS + player)) < 3)
        warned = 2;
    if (data_byte((uint16_t)(NATION_COLONY_COUNTS + player)) == 0)
        lost = 2;
    uint16_t text = frame_local(END_TEXT);
    if (lost) {
        CALLF(message_set_string, 0, player_field(player, PLAYER_COUNTRY_NAME), DS);
        CALLF(message_set_string, 1, player_field(player, PLAYER_LEADER_NAME), DS);
        CALLF(message_set_country_name, 2, 0, data_word(INTERVENTION_NATION));
        CALLF(crt_strcpy, text, LOSING_SECTION);
        WB(SS, (uint16_t)(text + 6), (uint8_t)(RB(SS, (uint16_t)(text + 6)) + lost));
        BX = text;
        CALLF0(message_show_game_text);
        set_message_string(0, data_word((uint16_t)(COUNTRY_NAMES + 2 * data_word(PLAYER_NATION))));
        CALLF(king_audience_show, 2, 1, KING_WIN_SECTION);
        CALLF0(sprite_arena_reload);
        game_over();
        return 0;
    }
    if (warned) {
        CALLF(crt_strcpy, text, WARN_SECTION);
        WB(SS, (uint16_t)(text + 4), (uint8_t)(RB(SS, (uint16_t)(text + 4)) + warned));
        CALLF(message_set_string, 0, player_field(player, PLAYER_COUNTRY_NAME), DS);
        CALLF(message_set_number, 0, U16(coastal), U16((int32_t)coastal >> 16));
        CALLF(message_set_number, 1, data_byte((uint16_t)(NATION_COLONY_COUNTS + data_word(PLAYER_NATION))), 0);
        CALLF(message_set_number, 2, U16(percent), U16((int32_t)percent >> 16));
        show_with_advisor(text, 1);
    }
    return 1;
}

/* Before the declaration: a computer player whose rebels (its rebel percentage of its people, at most
 * 100) reach 80 less 10 a level gets its independence granted (OTHERGRANTED: its country named
 * from NAMES.TXT's INDEPENDENT, at peace with all); within 20 of it the player hears of a rise
 * (OTHERMIGHT) or a fall of 5 (OTHERLESS) of the percentage last told. */
static void other_independence_check(void)
{
    for (int16_t nation = 0; nation < EUROPEAN_NATION_COUNT; nation++) {
        if (human_nation(nation))
            continue;
        CALLF(european_nation_select, U16(nation));
        uint16_t record = data_word(SELECTED_EUROPEAN_NATION_RECORD);
        if (data_byte((uint16_t)(record + EUROPEAN_NATION_FLAGS)) & EUROPEAN_NATION_FLAG_NO_WAR)
            continue;
        int16_t percent = (int16_t)((uint16_t)(data_byte((uint16_t)(record + EUROPEAN_NATION_REBEL_PERCENT)) *
                                               data_byte((uint16_t)(NATION_PEOPLE + nation))) / 100);
        if (percent > 100)
            percent = 100;
        int16_t needed = (int16_t)((8 - data_byte(DIFFICULTY)) * 10);
        if (percent >= needed) {
            CALLF(message_set_country_name, 0, 0, U16(nation));
            CALLF(message_set_string, 1, player_field(nation, PLAYER_COUNTRY_NAME), DS);
            CALLF(message_set_string, 2, player_field(nation, PLAYER_LEADER_NAME), DS);
            CALLF(text_file_read_section_line, OTHER_COUNTRY_NAMES_FILE, OTHER_COUNTRY_NAMES_SECTION, U16(nation));
            CALLF(crt_strcpy, player_field(nation, PLAYER_COUNTRY_NAME), TEXT_FILE_LINE);
            CALLF(message_set_string, 3, TEXT_FILE_LINE, DS);
            BX = OTHER_GRANTED_SECTION;
            CALLF0(message_show_game_text);
            record = data_word(SELECTED_EUROPEAN_NATION_RECORD);
            set_data_byte((uint16_t)(record + EUROPEAN_NATION_FLAGS),
                          (uint8_t)(data_byte((uint16_t)(record + EUROPEAN_NATION_FLAGS)) | EUROPEAN_NATION_FLAG_NO_WAR));
            for (int16_t other = 0; other < EUROPEAN_NATION_COUNT; other++)
                if (other != nation) {
                    CALLF(nations_add_relation_flags, U16(nation), U16(other), RELATION_PEACE);
                    CALLF(nations_remove_relation_flags, U16(nation), U16(other), 0xbb);
                }
            continue;
        }
        uint16_t told = (uint16_t)(data_word(SELECTED_EUROPEAN_NATION_RECORD) + EUROPEAN_NATION_REBELS_TOLD);
        if (needed - 20 <= percent && data_byte(told) < percent) {
            CALLF(message_set_country_name, 0, 0, U16(nation));
            CALLF(message_set_number, 0, U16(percent), U16((int32_t)percent >> 16));
            CALLF(message_set_number, 1, data_byte((uint16_t)(NATION_PEOPLE + nation)), 0);
            CALLF(message_set_number, 2, U16(needed), U16((int32_t)needed >> 16));
            set_message_string(1, CALLF(nation_adjective, U16(nation)));
            show_with_advisor(OTHER_MIGHT_SECTION, 2);
            set_data_byte((uint16_t)(data_word(SELECTED_EUROPEAN_NATION_RECORD) + EUROPEAN_NATION_REBELS_TOLD), (uint8_t)percent);
        }
        told = (uint16_t)(data_word(SELECTED_EUROPEAN_NATION_RECORD) + EUROPEAN_NATION_REBELS_TOLD);
        if (data_byte(told) - 5 > percent) {
            CALLF(message_set_country_name, 0, 0, U16(nation));
            CALLF(message_set_number, 0, U16(percent), U16((int32_t)percent >> 16));
            CALLF(message_set_number, 1, data_byte((uint16_t)(NATION_PEOPLE + nation)), 0);
            CALLF(message_set_number, 2, U16(needed), U16((int32_t)needed >> 16));
            set_message_string(1, CALLF(nation_adjective, U16(nation)));
            show_with_advisor(OTHER_LESS_SECTION, 2);
            set_data_byte((uint16_t)(data_word(SELECTED_EUROPEAN_NATION_RECORD) + EUROPEAN_NATION_REBELS_TOLD), (uint8_t)percent);
        }
    }
}

/* At the end of a turn: the game is lost with no colony from 1600 (LOSENOCOLONIES); the war of
 * independence decided, or other nations' independence; the retirement announced (SOONRETIRING0
 * in the spring of 1790, SOONRETIRING1 of 1840 after the declaration) and done in 1800 (1850 after
 * the declaration: RETIRING, RETIRING2, the player's biggest colony named). Once the game has
 * stopped, the score is final (SCORED: the player may go on). */
static void game_check_end_conditions_body(void)
{
    int go_on = 1;
    if (independence_declared())
        CALLF(nation_gather_statistics_alias, data_word(TORY_NATION));
    CALLF(nation_gather_statistics_alias, data_word(PLAYER_NATION));
    uint16_t count = (uint16_t)(NATION_COLONY_COUNTS + data_word(PLAYER_NATION));
    set_data_byte(count, 0);
    for (int16_t colony = 0; colony < (int16_t)data_word(COLONY_COUNT); colony++)
        if (colony_byte_of(colony, COLONY_NATION) == data_byte(PLAYER_NATION))
            set_data_byte(count, (uint8_t)(data_byte(count) + 1));
    if ((int16_t)data_word(YEAR) >= 1600 && data_byte(count) == 0 && !independence_declared()) {
        set_message_string(0, difficulty_name());
        CALLF(message_set_string, 1, player_field((int16_t)data_word(PLAYER_NATION), PLAYER_LEADER_NAME), DS);
        CALLF(message_show_with_king, LOSE_NO_COLONIES_SECTION);
        game_over();
        go_on = 0;
        goto scored;
    }
    if (independence_declared() && !(data_byte(HEADER_FLAGS) & HEADER_FLAG_INDEPENDENCE_WON)) {
        int outcome = independence_war_check();
        if (outcome != 1) {
            go_on = outcome;
            goto scored;
        }
    }
    if (!independence_declared())
        other_independence_check();
    if (data_byte(HEADER_FLAGS) & HEADER_FLAG_SCORING_COMPLETE)
        goto scored;
    int16_t year = (int16_t)data_word(YEAR);
    if (data_word(SEASON) == 0 && ((year == 1790 && !independence_declared()) || year == 1840)) {
        set_message_string(0, difficulty_name());
        CALLF(message_set_string, 1, player_field((int16_t)data_word(PLAYER_NATION), PLAYER_LEADER_NAME), DS);
        uint16_t text = frame_local(END_TEXT);
        CALLF(crt_strcpy, text, SOON_RETIRING_SECTION);
        CALLF(text_append_number, text, SS, year == 1790 ? 0 : 1);
        show_with_advisor(text, 1);
    }
    year = (int16_t)data_word(YEAR);
    if ((year == 1800 && !independence_declared()) || year == 1850) {
        int16_t biggest = 0, best = 0;
        for (int16_t colony = 0; colony < (int16_t)data_word(COLONY_COUNT); colony++) {
            CALLF(colony_select, U16(colony));
            if (selected_colony_byte(COLONY_NATION) == data_byte(PLAYER_NATION) &&
                (int8_t)selected_colony_byte(COLONY_POPULATION) >= (int8_t)best) {
                best = (int8_t)selected_colony_byte(COLONY_POPULATION);
                biggest = colony;
            }
        }
        set_message_string(0, difficulty_name());
        CALLF(message_set_string, 1, player_field((int16_t)data_word(PLAYER_NATION), PLAYER_LEADER_NAME), DS);
        CALLF(message_set_string, 2, U16(colony_record_of(biggest) + COLONY_NAME), DS);
        BX = independence_declared() ? RETIRING_2_SECTION : RETIRING_SECTION;
        CALLF0(message_show_game_text);
        CALLF0(game_end_show_score);
        set_data_word(DEMONSTRATION_RUNNING, 0);
    }
scored:
    if (data_word(DEMONSTRATION_RUNNING) == 0) {
        if (go_on) {
            if (data_byte(HEADER_FLAGS) & HEADER_FLAG_INDEPENDENCE_WON)
                set_data_word(REVEAL_MAP, 1);
            CALLF0(screen_redraw_all);
            BX = SCORED_SECTION;
            if (CALLF0(message_show_game_text) == 2)
                set_data_word(DEMONSTRATION_RUNNING, 1);
        }
        set_data_byte(HEADER_FLAGS, (uint8_t)(data_byte(HEADER_FLAGS) | HEADER_FLAG_SCORING_COMPLETE));
    }
    return_void();
}

/* (nothing to tell: before the declaration, no retirement year, nobody near independence, the
 * game running, colonies or before 1600) */
static int end_conditions_quiet(void)
{
    if (independence_declared() || !data_word(DEMONSTRATION_RUNNING))
        return 0;
    int16_t year = (int16_t)data_word(YEAR);
    if (year == 1790 || year == 1800 || year == 1840 || year == 1850)
        return 0;
    if (year >= 1600) {
        int colonies = 0;
        for (int16_t colony = 0; colony < (int16_t)data_word(COLONY_COUNT); colony++)
            if (colony_byte_of(colony, COLONY_NATION) == data_byte(PLAYER_NATION))
                colonies = 1;
        if (!colonies)
            return 0;
    }
    for (int16_t nation = 0; nation < EUROPEAN_NATION_COUNT; nation++) {
        if (human_nation(nation))
            continue;
        uint16_t record = nation_record(nation);
        if (data_byte((uint16_t)(record + EUROPEAN_NATION_FLAGS)) & EUROPEAN_NATION_FLAG_NO_WAR)
            continue;
        int16_t most = (int16_t)(data_byte((uint16_t)(record + EUROPEAN_NATION_REBEL_PERCENT)) * 255 / 100);
        if (most >= (8 - data_byte(DIFFICULTY)) * 10 - 20 || data_byte((uint16_t)(record + EUROPEAN_NATION_REBELS_TOLD)) > 5)
            return 0;
    }
    return 1;
}

LIFTED_FAR_CHECKED_WHEN(game_check_end_conditions, end_conditions_quiet()) /* void (void) */
{
    frame_open(0x78, 2);
    game_check_end_conditions_body();
    frame_close();
}
