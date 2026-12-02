/* A unit moving onto a tile (overlay 07): into a native village or a foreign colony (their own
 * dialogues), an attack (after the questions about treaties and the natives' alarm), or a move
 * (its cost in movement points, a chance to make it with fewer left, the stack lifted and moved,
 * what the nations see, the view drawn), then what the tile holds: a colony (a ship or a wagon
 * train unloads there), a rumour, new contacts, treasure carried into a colony.
 *
 * The original's locals stay in its frame (BP - offset), some read only on some paths. */
#include "frame.h"
#include "combat.h"
#include "game/fixes.h"

enum {
    UNIT_ORDER_SENTRY = 1,                  /* UNIT_ORDERS: waiting aboard (the units of a stack) */
    TILE_ROAD_OR_SETTLEMENT = TILE_HAS_SETTLEMENT | TILE_ROAD,  /* map_flags: between two, a third of a move */
    RELATION_AGGRESSION_ACCEPTED = 0x04,    /* nation_relation: WHACKINDIANS answered (less certain) */
    RELATION_PRIVATEER_SEEN = 0x80,         /* EUROPEAN_NATION_RELATIONS: a privateer of the nation
                                               attacked (less certain) */
    RELATION_PRIVATEER_KNOWN = 0x08,        /* ... and was recognised (less certain) */
    RELATION_ATTACKED = 0x02,               /* the nation attacked without a treaty to break (less certain) */
    RELATION_SURPRISED = 0x01,              /* cleared by an attack (less certain) */
    ALARM_ANGRY = 0x4b,                     /* tribe_alarm: from here the tribe is not asked about */
    FATHER_HERNAN_CORTES = 0xa,             /* treasure transported without a galleon */
    COLONY_FLAG_PORT = 0x40,                /* COLONY_FLAGS: the colony is on the coast (less certain) */
    HEADER_FLAG_MULTIPLAYER_SHIPS = 0x80,   /* HEADER_FLAGS: ships open the colony screen (less certain) */
    HEADER_TUTORIAL_NO_COLONY_SCREEN = 0x80,/* HEADER_TUTORIAL_SHOWN_2 (less certain) */
    SOUND_WAGON_ARRIVES = 0x52,             /* sound_command */
    CANNOT_ATTACK_SECTION = 0x13a0,         /* "CANNOTATTACK" */
    WHACK_INDIANS_SECTION = 0x13ad,         /* "WHACKINDIANS" */
    HAVE_TREATY_SECTION = 0x13ba,           /* "HAVETREATY" */
    SNEAK_SECTION = 0x13c5,                 /* "SNEAK" */
    CANCEL_PEACE_SECTION = 0x13cb,          /* "CANCELPEACE" */
    DECLARE_WAR_SECTION = 0x13d7,           /* "DECLAREWAR" */
    LABEL_WAGON_TRAIN_IN = 0x2eba,          /* words: LABELS.TXT, before the colony's name (less certain) */
    LABEL_SHIP_IN = 0x2dca,
    UNIT_TRIES = 0x16,                      /* UNIT_NATIVE_TRIES: a computer player's moves tried */
};

static int human(int16_t nation)
{
    return nation < 4 && data_byte((uint16_t)(PLAYERS + nation * PLAYER_SIZE + PLAYER_CONTROL)) == 0;
}
static uint16_t relations(int16_t of, int16_t towards)
{
    return (uint16_t)(EUROPEAN_NATIONS + of * EUROPEAN_NATION_SIZE + EUROPEAN_NATION_RELATIONS + towards);
}
static int unit_nation_byte(int16_t unit) { return data_byte(unit_field(unit, UNIT_NATION)) & 0xf; }

/* The unit tries to move onto the tile next to it. Not checked: it asks the player and shows
 * the move. Returns UNIT_COUNT as it was (unless a computer player's unit gave up after 20 tries:
 * unit_use_up_moves's result). */
LIFTED_FAR_UNCHECKED(unit_try_move_to) /* int (int unit, int x, int y) */
{
    enum {
        DEFENDER_NATION = 2, ARRIVED_COLONY = 4, DEFENDER = 6, SHOW_MOVE = 8, OPEN_COLONY = 0xa,
        UNIT_COUNT_BEFORE = 0x10, NEW_FIRST = 0x12, NEXT = 0x14, HOSTILE = 0x18, SEEN = 0x1a, FIRST = 0x1c,
        SEEN_BY = 0x1e, FROM_X = 0x20, DONE = 0x22, MOVES_LEFT = 0x24, OCCUPANT = 0x26, FROM_Y = 0x28,
        RUMOUR = 0x2a, TERRAIN = 0x2c, ANIMATION = 0x32, ALARM_RAISE = 0x34, FRESH = 0x36, NATION = 0x38,
        COST = 0x3e,
    };
    frame_enter(0x40);
    PUSH(DI);
    PUSH(SI);
#define L(offset) local_int(offset)
#define SET(offset, value) set_local_word(offset, value)
#define UNIT frame_int(0)
#define TX frame_int(1)
#define TY frame_int(2)
#define XY U16(TX), U16(TY)
    SET(OPEN_COLONY, -1);
    SET(DONE, 0);
    SET(UNIT_COUNT_BEFORE, data_word(UNIT_COUNT));
    SET(FROM_X, data_byte(unit_field(UNIT, UNIT_X)));
    SET(FROM_Y, data_byte(unit_field(UNIT, UNIT_Y)));
    SET(TERRAIN, CALLF(map_terrain_type, XY));
    SET(COST, data_byte((uint16_t)(TERRAIN_TYPES + L(TERRAIN) * TERRAIN_TYPE_SIZE + TERRAIN_TYPE_MOVE_COST)) * 3);
    if ((CALLF(map_flags, local_word(FROM_X), local_word(FROM_Y)) & TILE_ROAD_OR_SETTLEMENT) &&
        (CALLF(map_flags, XY) & TILE_ROAD_OR_SETTLEMENT))
        SET(COST, 1);
    if ((CALLF(map_terrain, local_word(FROM_X), local_word(FROM_Y)) & TERRAIN_RIVER) && (CALLF(map_terrain, XY) & TERRAIN_RIVER) &&
        (L(FROM_X) == TX || L(FROM_Y) == TY))
        SET(COST, 1);
    SET(NATION, data_byte(unit_field(UNIT, UNIT_NATION)) & 0xf);
    SET(DEFENDER_NATION, CALLF(map_settlement_nation, XY));
    if (L(DEFENDER_NATION) >= 0 && L(COST) > 3)
        SET(COST, 3);
    AX = U16(TX);
    DX = U16(TY);
    SET(DEFENDER, CALLF0(unit_stack_at));
    if (L(DEFENDER) >= 0)
        SET(DEFENDER_NATION, data_byte(unit_field(L(DEFENDER), UNIT_NATION)) & 0xf);
    SET(HOSTILE, L(DEFENDER_NATION) >= 0 && L(DEFENDER_NATION) != L(NATION));
    if (L(NATION) < 4 && (int16_t)CALLF(map_village_nation, XY) >= 0 && CALLF(unit_enter_village, U16(UNIT), XY))
        goto finish;
    if (L(HOSTILE) && L(NATION) < 4 && L(DEFENDER_NATION) < 4) {
        int16_t colony = (int16_t)CALLF(colony_at, XY);
        if (colony >= 0) {
            if (CALLF(unit_enter_foreign_colony, U16(UNIT), U16(colony)))
                goto finish;
            if (data_word(UNIT_COUNT) != local_word(UNIT_COUNT_BEFORE))
                goto finish;
        }
    }
    SET(MOVES_LEFT, (uint8_t)CALLF(unit_movement_points, U16(UNIT)) - data_byte(unit_field(UNIT, UNIT_MOVES_USED)));
    if (!L(HOSTILE))
        goto move;

    /* ---- an attack ---- */
    if (L(MOVES_LEFT) < 3 && !human(L(NATION)))
        goto give_up;
    {
        uint8_t type = data_byte(unit_field(UNIT, UNIT_TYPE));
        if (data_byte((uint16_t)(UNIT_TYPES + type * UNIT_TYPE_SIZE + UNIT_TYPE_ATTACK)) == 0) {
            if (!is_ship_type(type) && human(L(NATION))) {
                BX = CANNOT_ATTACK_SECTION;
                CALLF0(message_show_game_text);
            }
            goto finish;
        }
        if (is_ship_type(type) ? L(TERRAIN) != TERRAIN_OCEAN && L(TERRAIN) != TERRAIN_SEA_LANE
                          : L(TERRAIN) == TERRAIN_OCEAN || L(TERRAIN) == TERRAIN_SEA_LANE)
            goto give_up;
    }
    if ((data_byte(HEADER_FLAGS) & 1) && (int16_t)data_word(TORY_NATION) == L(NATION) && L(DEFENDER_NATION) < 4 &&
        !human(L(DEFENDER_NATION)))
        goto finish;
    if (L(DEFENDER_NATION) >= 4) {
        /* the natives: the player is asked first (unless they are angry already); the tribe's alarm rises */
        CALLF(tribe_select, U16(L(DEFENDER_NATION) - 4));
        if ((int16_t)CALLF(tribe_alarm, data_word(SELECTED_TRIBE), U16(unit_nation_byte(UNIT))) < ALARM_ANGRY &&
            human(L(NATION)) && !(CALLF(nation_relation, local_word(NATION), local_word(DEFENDER_NATION)) & RELATION_AGGRESSION_ACCEPTED)) {
            CALLF(message_set_table_string, 0, CALLF(nation_people_name, local_word(DEFENDER_NATION)));
            if (CALLF(message_show_with_advisor, WHACK_INDIANS_SECTION, 1) != 1)
                goto finish;
            CALLF(nations_add_relation_flags, local_word(NATION), local_word(DEFENDER_NATION), RELATION_AGGRESSION_ACCEPTED);
        }
        SET(ALARM_RAISE, data_byte(DIFFICULTY) + 5);
        int16_t village = (int16_t)CALLF(village_at, XY);
        if (village >= 0) {
            CALLF(village_select, U16(village));
            SET(ALARM_RAISE, L(ALARM_RAISE) << 1);
            uint16_t record = data_word(SELECTED_VILLAGE_RECORD);
            uint16_t alarm = (uint16_t)(record + COMBAT_VILLAGE_ALARM + 1 + 2 * unit_nation_byte(UNIT));
            set_data_byte(alarm, (uint8_t)(data_byte(alarm) + 1));
            if (data_byte((uint16_t)(record + VILLAGE_FLAGS)) & VILLAGE_FLAGS_CAPITAL)
                SET(ALARM_RAISE, (int16_t)(uint16_t)(3 * L(ALARM_RAISE)));
        }
        CALLF(tribe_change_alarm, data_word(SELECTED_TRIBE), U16(unit_nation_byte(UNIT)), local_word(ALARM_RAISE), 0);
        goto move;
    }
    /* Europeans: privateers fight without declaring anything (the original tests only the first
     * unit of the defending stack, so a privateer docked in a colony lets anyone attack the colony
     * in peace; fixed, not in a colony: FIX_PRIVATEER) */
    if (L(NATION) < 4 && data_byte(unit_field(L(DEFENDER), UNIT_TYPE)) == PRIVATEER &&
        !(fix_enabled(FIX_PRIVATEER) && (L(DEFENDER) < 0 || (int16_t)CALLF(map_colony_nation, XY) >= 0)))
        goto move;
    if (L(NATION) < 4 && data_byte(unit_field(UNIT, UNIT_TYPE)) == PRIVATEER) {
        or_byte(relations(L(DEFENDER_NATION), L(NATION)), RELATION_PRIVATEER_SEEN);
        if ((int16_t)CALLF(random_between, 0, 0x64) < data_byte(DIFFICULTY) + 1) {
            if (data_word((uint16_t)(NATION_ATTACK + 2 * L(DEFENDER_NATION))) >=
                data_word((uint16_t)(NATION_ATTACK + 2 * L(NATION))))
                or_byte(relations(L(DEFENDER_NATION), L(NATION)), RELATION_PRIVATEER_KNOWN);
            else
                or_byte(relations(L(DEFENDER_NATION), L(NATION)), RELATION_ATTACKED);
        }
        goto move;
    }
    if (L(NATION) >= 4)
        goto move;
    if (human(L(NATION)) && (CALLF(nation_relation, local_word(NATION), local_word(DEFENDER_NATION)) & RELATION_PEACE)) {
        CALLF(message_set_table_string, 0, CALLF(nation_people_name, local_word(DEFENDER_NATION)));
        if (CALLF(message_show_with_advisor, HAVE_TREATY_SECTION, 1) != 2)
            goto finish;
    }
    if (L(NATION) < 4 && (CALLF(nation_relation, local_word(NATION), local_word(DEFENDER_NATION)) & RELATION_PEACE) &&
        data_byte((uint16_t)(EUROPEAN_NATIONS + L(NATION) * EUROPEAN_NATION_SIZE + EUROPEAN_NATION_PEACE_TERM +
                             L(DEFENDER_NATION))))
        goto finish;
    if (human(L(DEFENDER_NATION)) && (CALLF(nation_relation, local_word(DEFENDER_NATION), local_word(NATION)) & RELATION_PEACE)) {
        CALLF(message_set_table_string, 0, CALLF(nation_people_name, local_word(NATION)));
        CALLF(music_change_mood, 4);
        AX = SNEAK_SECTION;
        BX = GAME_TEXT_FILE;
        DX = 0;
        CALLF0(message_show);
    }
    if ((CALLF(nation_relation, local_word(NATION), local_word(DEFENDER_NATION)) & RELATION_PEACE) ||
        (CALLF(nation_relation, local_word(DEFENDER_NATION), local_word(NATION)) & RELATION_PEACE)) {
        if (human(L(NATION))) {
            CALLF(message_set_table_string, 0, CALLF(nation_people_name, local_word(DEFENDER_NATION)));
            CALLF(message_set_table_string, 1, CALLF(nation_people_name, local_word(NATION)));
            CALLF(music_change_mood, 4);
            CALLF(message_show_with_advisor, CANCEL_PEACE_SECTION, 1);
        } else {
            CALLF(message_set_table_string, 0, CALLF(nation_adjective, local_word(NATION)));
            CALLF(message_set_table_string, 1, CALLF(nation_adjective, local_word(DEFENDER_NATION)));
            CALLF(message_show_with_advisor, DECLARE_WAR_SECTION, 2);
        }
        if (human(L(NATION)) && (CALLF(nation_relation, local_word(DEFENDER_NATION), local_word(NATION)) & RELATION_PEACE))
            or_byte(relations(L(DEFENDER_NATION), L(NATION)), RELATION_ATTACKED);
        CALLF(nations_remove_relation_flags, local_word(NATION), local_word(DEFENDER_NATION), RELATION_PEACE);
    }
    set_data_byte(relations(L(NATION), L(DEFENDER_NATION)),
                  (uint8_t)(data_byte(relations(L(NATION), L(DEFENDER_NATION))) & ~RELATION_SURPRISED));

move:
    SET(FRESH, data_byte(unit_field(UNIT, UNIT_MOVES_USED)) == 0);
    if (!L(HOSTILE)) {
        uint16_t used = unit_field(UNIT, UNIT_MOVES_USED);
        set_data_byte(used, (uint8_t)(data_byte(used) + (uint8_t)L(COST)));
        uint16_t water_to = CALLF(map_is_water, XY);
        if (CALLF(map_is_water, local_word(FROM_X), local_word(FROM_Y)) != water_to &&
            (int16_t)CALLF(map_colony_nation, local_word(FROM_X), local_word(FROM_Y)) < 0 && (int16_t)CALLF(map_colony_nation, XY) < 0)
            set_data_byte(used, (uint8_t)CALLF(unit_movement_points, U16(UNIT)));    /* landing ends the turn */
    }
    if (L(MOVES_LEFT) < L(COST) && !L(FRESH)) {
        /* (too few movement points left: a chance in proportion) */
        CALLF(random_reseed, data_word(GAME_RANDOM_SEED));
        if (!L(HOSTILE) && (int16_t)CALLF(random_between, 1, local_word(COST)) > L(MOVES_LEFT))
            goto done;
    }
    if (L(NATION) < 4) {
        SET(DEFENDER_NATION, (int8_t)CALLF(map_occupant_nation, XY));
        int16_t tribe = (int16_t)(L(DEFENDER_NATION) - 4);
        int16_t alarm = (int16_t)CALLF(tribe_alarm, U16(tribe), local_word(NATION));
        if (L(DEFENDER_NATION) >= 4 && alarm < ALARM_ANGRY)
            CALLF(tribe_select, U16(tribe));
    }
    SET(SEEN, data_word(REVEAL_MAP));
    if (unit_nation_byte(UNIT) != data_byte(VIEWING_NATION)) {
        SET(SEEN_BY, CALLF(map_seen_by_mask, XY, U16(unit_nation_byte(UNIT))));
        CALLF(unit_stack_add_seen_by, U16(UNIT), local_word(SEEN_BY));
        if ((data_byte(unit_field(UNIT, UNIT_NATION)) & (0x10 << (data_byte(VIEWING_NATION) & 0x1f))) ||
            CALLF(map_nation_adjacent, XY, data_word(VIEWING_NATION)))
            SET(SEEN, 1);
    }
    SET(SHOW_MOVE, L(SEEN));
    if (!L(HOSTILE) &&
        !(data_byte(HEADER_FLAGS_HIGH) & (unit_nation_byte(UNIT) >= 4 ? 0x80 : 0x40)))
        SET(SHOW_MOVE, 0);
    if (unit_nation_byte(UNIT) == data_byte(VIEWING_NATION)) {
        SET(SEEN, 1);
        SET(SHOW_MOVE, 1);
    }
    if (L(HOSTILE)) {
        if (human(L(NATION)) || human(L(DEFENDER_NATION)))
            SET(SEEN, 1);
        CALLF(unit_attack, U16(UNIT), XY, local_word(SEEN), 1);
        goto finish;
    }
    if (L(SEEN))
        CALLF(unit_stack_set_seen_by, U16(UNIT), data_word(VIEWING_NATION));
    CALLF(unit_lift_from_map, U16(UNIT));
    if (L(SHOW_MOVE)) {
        SET(ANIMATION, unit_nation_byte(UNIT) == data_byte(VIEWING_NATION) ? 0xc0 : 0xe0);
        CALLF(unit_animate_move, U16(UNIT), local_word(ANIMATION), 0xffff, local_word(FROM_X), local_word(FROM_Y), XY);
    }
    /* the units following the first of the stack wait (sentry) */
    AX = U16(UNIT);
    SET(FIRST, CALLF0(unit_stack_sort_first));
    AX = local_word(FIRST);
    for (;;) {
        SET(NEXT, CALLF0(unit_next_on_tile));
        if (L(NEXT) < 0)
            break;
        set_data_byte(unit_field(L(NEXT), UNIT_ORDERS), UNIT_ORDER_SENTRY);
        AX = local_word(NEXT);
    }
    AX = U16(TX);
    DX = U16(TY);
    AX = CALLF0(unit_stack_at);
    SET(NEW_FIRST, CALLF0(unit_stack_sort_first));
    if (L(NEW_FIRST) >= 0 && CALLF(map_is_water, XY) && !CALLF(unit_stack_has_ship, local_word(FIRST))) {
        /* (landing on a ship's tile at sea: boarding) */
        if (data_byte(unit_field(L(NEW_FIRST), UNIT_ORDERS)) == UNIT_ORDER_SENTRY)
            set_data_byte(unit_field(L(NEW_FIRST), UNIT_ORDERS), 0);
        CALLF(unit_stack_set_orders, local_word(FIRST), UNIT_ORDER_SENTRY);
        AX = local_word(NEW_FIRST);
        if (CALLF0(unit_can_move))
            CALLF(unit_select, local_word(NEW_FIRST));
    }
    if (CALLF(unit_stack_has_ship, U16(UNIT)) || data_byte(unit_field(UNIT, UNIT_TYPE)) == WAGON_TRAIN) {
        SET(ARRIVED_COLONY, CALLF(colony_at, XY));
        if (L(ARRIVED_COLONY) >= 0) {
            /* a ship or a wagon train in a colony: its turn ends, the stack unloads */
            if (data_byte(unit_field(UNIT, UNIT_TYPE)) == WAGON_TRAIN && human(unit_nation_byte(UNIT))) {
                AX = SOUND_WAGON_ARRIVES;
                CALLF0(sound_command);
            }
            CALLF(unit_use_up_moves, U16(UNIT));
            set_data_byte(unit_field(UNIT, UNIT_TRIES), 0);
            SET(NEW_FIRST, UNIT);
            AX = U16(UNIT);
            WW(SS, (uint16_t)(BP + 6), CALLF0(unit_first_on_tile));
            while (UNIT >= 0) {
                if (data_byte(unit_field(UNIT, UNIT_ORDERS)) == UNIT_ORDER_SENTRY)
                    set_data_byte(unit_field(UNIT, UNIT_ORDERS), 0);
                AX = U16(UNIT);
                WW(SS, (uint16_t)(BP + 6), CALLF0(unit_next_on_tile));
            }
            WW(SS, (uint16_t)(BP + 6), local_word(NEW_FIRST));
            if (unit_nation_byte(UNIT) == data_byte(VIEWING_NATION)) {
                CALLF(status_hide, 1);
                uint8_t type = data_byte(unit_field(UNIT, UNIT_TYPE));
                CALLF(status_append_table_string, data_word((uint16_t)(UNIT_TYPES + type * UNIT_TYPE_SIZE + UNIT_TYPE_NAME)));
                CALLF(status_append_table_string, data_word(type == WAGON_TRAIN ? LABEL_WAGON_TRAIN_IN : LABEL_SHIP_IN));
                CALLF(status_append, (uint16_t)(COLONIES + L(ARRIVED_COLONY) * COLONY_SIZE + COLONY_NAME), DS);
                CALLF(status_show_now, 1, 0x78, 0);
            }
            uint8_t type = data_byte(unit_field(UNIT, UNIT_TYPE));
            if (is_ship_type(type) && (data_byte(HEADER_FLAGS) & HEADER_FLAG_MULTIPLAYER_SHIPS) &&
                unit_nation_byte(UNIT) == (int16_t)data_word(PLAYER_NATION) &&
                !(data_byte(HEADER_TUTORIAL_SHOWN_2) & HEADER_TUTORIAL_NO_COLONY_SCREEN))
                SET(OPEN_COLONY, L(ARRIVED_COLONY));
        }
    }
    SET(RUMOUR, CALLF(map_has_rumour, XY));
    SET(SEEN_BY, CALLF(map_seen_by_mask, XY, U16(unit_nation_byte(UNIT))));
    SET(OCCUPANT, (int8_t)CALLF(map_occupant_nation, XY));
    CALLF(unit_stack_clear_seen_by, U16(UNIT));
    CALLF(unit_stack_move_to, U16(UNIT), XY);
    if (L(OCCUPANT) >= 0)
        CALLF(unit_stack_set_seen_by, U16(UNIT), local_word(OCCUPANT));
    CALLF(unit_stack_mark_seen_by_neighbours, U16(UNIT));
    CALLF(unit_stack_add_seen_by, U16(UNIT), local_word(SEEN_BY));
    if (CALLF(map_is_water, local_word(FROM_X), local_word(FROM_Y)) && !CALLF(map_is_water, XY) &&
        (int16_t)CALLF(map_colony_nation, XY) < 0) {
        /* (landed: the ship left behind is seen as the unit was) */
        SET(SEEN_BY, data_byte(unit_field(UNIT, UNIT_NATION)) & 0xf0);
        AX = local_word(FROM_X);
        DX = local_word(FROM_Y);
        int16_t ship = (int16_t)CALLF0(unit_stack_at);
        if (ship >= 0)
            CALLF(unit_stack_add_seen_by, U16(ship), local_word(SEEN_BY));
    }
    AX = U16(UNIT);
    CALLF0(unit_reveal_surroundings);
    if (L(SEEN))
        CALLF(map_view_draw_area, U16(TX - 3), U16(TY - 3), 7, 7, 1);
    if (L(RUMOUR) && L(NATION) < 4)
        CALLF(unit_explore_rumour, U16(UNIT), XY);
    if (data_word(UNIT_COUNT) != local_word(UNIT_COUNT_BEFORE))
        goto finish;
    if (CALLF(map_find_adjacent_foreign_nation, XY, local_word(NATION)))
        CALLF(unit_check_contacts, U16(UNIT), XY);
    if (data_byte(unit_field(UNIT, UNIT_TYPE)) == TREASURE && human(L(NATION)) && (int16_t)CALLF(map_colony_nation, XY) >= 0) {
        /* treasure in a colony: the king offers to carry it (no galleon, or after the declaration, or Cortes) */
        if (data_byte((uint16_t)(NATION_UNIT_TYPE_COUNTS + L(NATION) * 0x13 + GALLEON)) == 0 ||
            (data_byte(HEADER_FLAGS) & 1) || CALLF(nation_has_founding_father, local_word(NATION), FATHER_HERNAN_CORTES)) {
            int16_t colony = (int16_t)CALLF(colony_at, XY);
            if (data_byte((uint16_t)(COLONIES + colony * COLONY_SIZE + COLONY_FLAGS)) & COLONY_FLAG_PORT)
                CALLF(unit_cash_treasure, U16(UNIT), local_word(NATION));
        }
    }
    if (L(OPEN_COLONY) > 0)
        CALLF(colony_screen_run, local_word(OPEN_COLONY));
done:
    SET(DONE, 1);
    goto finish;
give_up:
    CALLF(unit_use_up_moves, U16(UNIT));
finish:
    AX = local_word(UNIT_COUNT_BEFORE);
    if (data_word(UNIT_COUNT) == local_word(UNIT_COUNT_BEFORE) && !L(DONE)) {
        /* (the unit stays: a computer player's gives up after 20 tries) */
        set_data_byte(unit_field(UNIT, UNIT_ORDERS), 0);
        if (!human(L(NATION))) {
            uint16_t tries = unit_field(UNIT, UNIT_TRIES);
            set_data_byte(tries, (uint8_t)(data_byte(tries) + 1));
            if (data_byte(tries) >= 0x14) {
                set_data_byte(tries, 0);
                AX = CALLF(unit_use_up_moves, U16(UNIT));
            }
        }
    }
    uint16_t result = AX;
    SI = POP();
    DI = POP();
    frame_leave();
    result_word(result);
#undef L
#undef SET
#undef UNIT
#undef TX
#undef TY
#undef XY
}
