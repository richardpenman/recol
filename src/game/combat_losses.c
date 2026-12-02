/* Combat (overlay 16): what losing a battle does. Wagon trains, treasure and colonists are
 * captured; soldiers and dragoons are demoted, artillery damaged then destroyed; a ship's cargo
 * is taken by the ship that beat it, and the ship is damaged (sent to a drydock or to Europe) or
 * sunk; other units die. The natives' raids on colonies: goods stolen, a building burned, a ship
 * sunk or gold taken. */
#include "combat.h"
#include "game/fixes.h"

/* ---- the cargo a winning ship takes ---- */

/* Which hold of the losing ship the winner takes (-1: none, the cargo is lost): a human player
 * picks from a menu (when the winner's stack has less room than the loser's cargo), a computer
 * player the most valuable goods. COMBAT_CARGO_REPORTED says whether the capture is told. */
static int16_t choose_cargo(int16_t loser, int16_t winner, uint16_t entry)
{
    int16_t choice = -1;
    int16_t nation = (int16_t)unit_nation_of(winner);
    int16_t count = unit_byte(loser, UNIT_CARGO_COUNT);
    set_data_word(COMBAT_CARGO_REPORTED, 0);
    if (count == 0)
        return choice;
    choice = 0;
    set_data_word(COMBAT_CARGO_REPORTED, 1);
    if ((int16_t)CALLF(unit_stack_find_ship_room, U16(winner), 1, 1) >= count)
        return choice;
    if (is_human_european(nation)) {
        uint16_t text = frame_local(entry, 0x50);
        AX = COMBAT_PICKACARGO_SECTION;
        BX = GAME_TEXT_FILE;
        DX = 0;
        CALLF0(message_load);
        FarPointer message = far_pointer_result();
        if (!far_pointer_is_null(message)) {
            CALLF(string_table_entry_far, data_word(LABEL_NOTHING));
            FarPointer nothing = far_pointer_result();
            CALLF(message_add_element, message.offset, message.segment, nothing.offset, nothing.segment, 99);
            for (int16_t i = 0; i < count; i++) {
                int16_t cargo = (int16_t)CALLF(unit_cargo_type, U16(loser), U16(i));
                WB(SS, text, 0);
                int16_t amount = (int16_t)CALLF(unit_cargo_amount, U16(loser), U16(i));
                CALLF(text_append_number, text, SS, U16(amount));
                CALLF(text_append_space, text);
                CALLF(text_append_table_string, text, data_word((uint16_t)(CARGO_NAMES + cargo * 2)));
                CALLF(message_add_element, message.offset, message.segment, text, SS, U16(i + 1));
            }
            choice = (int16_t)CALLF(message_run, message.offset, message.segment);
            call_far_function_popping(memory_free, 2, message.offset, message.segment);
            if (choice == 99)
                choice = -1;
            else if (choice > 0) {
                set_data_word(COMBAT_CARGO_REPORTED, 0);
                choice--;
            } else
                choice = 0;
        }
    } else {
        uint16_t holds = frame_local(entry, 0x72), values = frame_local(entry, 0x5c);
        for (int16_t i = 0; i < count; i++) {
            int16_t cargo = (int16_t)CALLF(unit_cargo_type, U16(loser), U16(i));
            int16_t amount = (int16_t)CALLF(unit_cargo_amount, U16(loser), U16(i));
            WB(SS, (uint16_t)(holds + i), (uint8_t)i);
            WW(SS, (uint16_t)(values + 2 * i),
               (uint16_t)(data_byte((uint16_t)(AI_CARGO_VALUES + nation * 16 + cargo)) * amount));
        }
        AX = U16(count);
        call_far_function_popping(sort_keys_with_bytes, 4, values, SS, holds, SS);
        choice = (int8_t)RB(SS, (uint16_t)(holds + count - 1));
    }
    return choice;
}

LIFTED_FAR_CHECKED_WHEN(unit_choose_cargo_to_capture, !is_human_european((int16_t)unit_nation_of((int16_t)arg_far(1))))
/* int (int loser, int winner) */
{
    int16_t loser = (int16_t)arg_far(0), winner = (int16_t)arg_far(1);
    uint16_t entry = frame_open(0x78);
    int16_t choice = choose_cargo(loser, winner, entry);
    SP = entry;
    result_word(U16(choice));
}

/* ---- losing a battle ---- */

/* The losing unit's fate; `show`: the messages are shown; x, y: where the loser stands. Returns 1
 * when the unit was deleted. A native unit that loses gives its tribe back its muskets and horses
 * (always for a raider, half the time otherwise). Wagon trains, treasure and colonists taken on land
 * by a European unit change hands (a veteran colonist loses his specialty). Soldiers, dragoons,
 * Continentals and cavalry are demoted (a Jesuit soldier becomes a missionary), artillery damaged
 * then destroyed, on land. A ship beaten by a ship loses its cargo (as much as the winner's stack
 * can carry), then is damaged rather than sunk depending on the guns and hull, on how much its
 * nation needs ships (a computer player's), and always when no ship beat it: it goes to the nearest
 * colony of its nation with a drydock, or to Europe (the rebels have none: sunk). A unit whose
 * loss lowers the tax lowers it. */
static int16_t lose_battle(int16_t loser, int16_t winner, int16_t show, int16_t x, int16_t y, uint16_t stale_nation)
{
    int16_t deleted = 0, ship_lost = 0, water = 0, can_capture = 1;
    int16_t capturable = 0, winner_x = 0, winner_y = 0;
    int16_t winner_nation = (int16_t)stale_nation, winner_type;
    if (loser >= MAXIMUM_UNIT_COUNT)
        return 0;
    int16_t loser_nation = (int16_t)unit_nation_of(loser);
    int16_t damaged = 0;
    if (winner < 0) {
        winner_type = PRIVATEER;
        goto ships;
    }
    winner_nation = (int16_t)unit_nation_of(winner);
    winner_type = unit_type_of(winner);
    uint8_t loser_type = unit_type_of(loser);
    capturable = loser_type == TREASURE || loser_type == COLONIST || loser_type == WAGON_TRAIN;
    winner_x = unit_byte(winner, UNIT_X);
    winner_y = unit_byte(winner, UNIT_Y);
    if (CALLF(map_is_inner_tile, U16(winner_x), U16(winner_y)))
        water |= (int16_t)CALLF(map_is_water, U16(winner_x), U16(winner_y));
    /* (a losing attacker has been lifted off the map, to 254,254: the original reads the terrain
     * there, about 15 KB past the map, and an attacker whose byte looks like ocean is destroyed
     * rather than demoted. Fixed, it is the tile it attacked from, x, y: FIX_DEMOTION) */
    if (CALLF(map_is_inner_tile, U16(x), U16(y))) {
        if (fix_enabled(FIX_DEMOTION) && !CALLF(map_is_inner_tile, unit_byte(loser, UNIT_X), unit_byte(loser, UNIT_Y)))
            water |= (int16_t)CALLF(map_is_water, U16(x), U16(y));
        else
            water |= (int16_t)CALLF(map_is_water, unit_byte(loser, UNIT_X), unit_byte(loser, UNIT_Y));
    }
    if (loser_nation >= EUROPEAN_NATION_COUNT &&
        ((unit_byte(loser, UNIT_STATUS) & COMBAT_UNIT_RAIDED) || random_number(0, 1))) {
        uint16_t tribe = (uint16_t)(TRIBES + (loser_nation - EUROPEAN_NATION_COUNT) * TRIBE_SIZE);
        if (unit_type_of(loser) == ARMED_BRAVE || unit_type_of(loser) == MOUNTED_WARRIOR)
            set_data_byte((uint16_t)(tribe + COMBAT_TRIBE_MUSKETS), (uint8_t)(data_byte((uint16_t)(tribe + COMBAT_TRIBE_MUSKETS)) + 1));
        if (unit_type_of(loser) == MOUNTED_BRAVE || unit_type_of(loser) == MOUNTED_WARRIOR)
            set_data_word((uint16_t)(tribe + COMBAT_TRIBE_HORSE_COUNT), (uint16_t)(data_word((uint16_t)(tribe + COMBAT_TRIBE_HORSE_COUNT)) + 25));
    }
    if (unit_type_byte((uint8_t)winner_type, UNIT_TYPE_ATTACK) == 0)
        capturable = 0;
    if (unit_is_ship(winner) || water)
        capturable = 0;
    if (capturable && CALLF(map_is_inner_tile, U16(winner_x), U16(winner_y)) && water) {
        /* (never: a capture is on land) */
        if (winner_type != GALLEON ||
            (int16_t)(unit_type_byte((uint8_t)winner_type, UNIT_TYPE_CARGO) - unit_byte(winner, UNIT_CARGO_COUNT)) <
                (int16_t)unit_type_byte(unit_type_of(loser), UNIT_TYPE_TRANSPORT_SIZE))
            can_capture = 0;
    }
    if (capturable && winner_nation < EUROPEAN_NATION_COUNT && can_capture) {
        unit_take_off(loser);
        CALLF(unit_set_nation, U16(loser), U16(winner_nation));
        unit_put_on(loser, winner_x, winner_y);
        set_unit_byte(loser, UNIT_ORDERS, ORDERS_NONE);
        if (show) {
            set_table_string(0, adjective(loser_nation));
            set_table_string(1, adjective(winner_nation));
            set_message_number(0, (int16_t)(100 * (int8_t)unit_byte(loser, UNIT_SPECIALTY)));
            switch (unit_type_of(loser)) {
            case WAGON_TRAIN:
                show_advisor(COMBAT_WAGONCAPTURE_SECTION, ADVISOR_MILITARY);
                break;
            case COLONIST:
                if (unit_byte(loser, UNIT_SPECIALTY) == VETERAN_SOLDIER) {
                    set_unit_byte(loser, UNIT_SPECIALTY, NO_SPECIALTY);
                    show_advisor(COMBAT_COLONISTCAPTURE2_SECTION, ADVISOR_MILITARY);
                } else
                    show_advisor(COMBAT_COLONISTCAPTURE_SECTION, ADVISOR_MILITARY);
                break;
            case TREASURE:
                show_advisor(COMBAT_LOOTCAPTURE_SECTION, ADVISOR_MILITARY);
                break;
            }
        }
        if (water)
            set_unit_byte(loser, UNIT_ORDERS, ORDERS_SENTRY);
        return 0;
    }
    if (!unit_is_ship(winner) && !water) {
        int16_t demoted = -1;
        if (unit_type_of(loser) == DRAGOON)
            demoted = SOLDIER;
        if (unit_type_of(loser) == SOLDIER)
            demoted = COLONIST;
        if (unit_type_of(loser) == CONTINENTAL_ARMY)
            demoted = COLONIST;
        if (unit_type_of(loser) == CONTINENTAL_CAVALRY)
            demoted = CONTINENTAL_ARMY;
        if (unit_type_of(loser) == CAVALRY)
            demoted = REGULAR;
        if (demoted >= 0) {
            if (demoted == COLONIST && unit_byte(loser, UNIT_SPECIALTY) == JESUIT_MISSIONARY)
                demoted = MISSIONARY;
            if (show) {
                set_table_string(0, adjective(loser_nation));
                set_table_string(1, unit_type_name(unit_type_of(loser)));
                set_table_string(2, unit_type_name((uint8_t)demoted));
                show_advisor(COMBAT_DEMOTE_SECTION, ADVISOR_MILITARY);
            }
            set_unit_byte(loser, UNIT_TYPE, (uint8_t)demoted);
            return 0;
        }
        if (unit_type_of(loser) == ARTILLERY) {
            if (!(unit_byte(loser, UNIT_STATUS) & UNIT_STATUS_DAMAGED)) {
                if (show) {
                    set_table_string(0, adjective(loser_nation));
                    set_table_string(1, unit_type_name(unit_type_of(loser)));
                    show_advisor(COMBAT_ARTILLERY_SECTION, ADVISOR_MILITARY);
                }
                set_unit_byte(loser, UNIT_STATUS, (uint8_t)(unit_byte(loser, UNIT_STATUS) | UNIT_STATUS_DAMAGED));
                return 0;
            }
            if (show) {
                set_table_string(0, adjective(loser_nation));
                set_table_string(1, unit_type_name(unit_type_of(loser)));
                show_advisor(COMBAT_ARTILLERY2_SECTION, ADVISOR_MILITARY);
            }
        }
    }
    if (unit_is_ship(loser) && unit_is_ship(winner)) {
        if (show)
            sound_effect(0x4d);
        for (;;) {
            if (!CALLF(unit_stack_find_ship_room, U16(winner), 1, 1))
                break;
            int16_t hold = (int16_t)CALLF(unit_choose_cargo_to_capture, U16(loser), U16(winner));
            if (hold < 0)
                break;
            int16_t cargo = (int16_t)CALLF(unit_unload_hold, U16(loser), U16(hold));
            CALLF(unit_load_cargo, U16(winner), U16(cargo), data_word(HOLD_AMOUNT));
            if (show && data_word(COMBAT_CARGO_REPORTED)) {
                set_message_number(0, (int16_t)data_word(HOLD_AMOUNT));
                set_table_string(0, adjective(loser_nation));
                set_table_string(1, data_word((uint16_t)(CARGO_NAMES + cargo * 2)));
                set_table_string(2, adjective(winner_nation));
                set_table_string(3, unit_type_name((uint8_t)winner_type));
                show_advisor(COMBAT_CARGOCAPTURE_SECTION, ADVISOR_NONE);
            }
        }
        set_unit_byte(loser, UNIT_CARGO_COUNT, 0);
    }
ships:
    damaged = 0;
    if (unit_is_ship(loser)) {
        uint8_t type = unit_type_of(loser);
        set_table_string(0, adjective(loser_nation));
        set_table_string(1, unit_type_name(type));
        damaged = 1;
        ship_lost = 1;
        if (unit_type_byte((uint8_t)winner_type, UNIT_TYPE_GUNS)) {
            int16_t hull = unit_type_byte(unit_type_of(loser), UNIT_TYPE_HULL);
            if (random_number(1, (int16_t)(unit_type_byte((uint8_t)winner_type, UNIT_TYPE_GUNS) + hull)) > hull)
                damaged = 0;
            type = unit_type_of(loser);
            if (unit_type_byte(type, UNIT_TYPE_ATTACK) == 0) {
                /* a merchant ship: kept while the nation's holds (less its frigates' and privateers')
                 * are few, unless it has many ships without guns; no caravels after turn 80 */
                int16_t holds = (int16_t)(data_byte((uint16_t)(NATION_SHIP_HOLDS + loser_nation)) -
                                          unit_type_byte(type, UNIT_TYPE_CARGO) -
                                          (uint16_t)(nation_unit_type_count(loser_nation, FRIGATE) *
                                                     unit_type_byte(FRIGATE, UNIT_TYPE_CARGO)) -
                                          nation_unit_type_count(loser_nation, PRIVATEER));
                if ((int16_t)(data_byte((uint16_t)(NATION_SHIP_COUNT + loser_nation)) -
                              data_byte((uint16_t)(NATION_WARSHIPS + loser_nation))) > 8)
                    damaged = 0;
                if (unit_type_of(loser) == CARAVEL && (int16_t)data_word(TURN) >= 80)
                    damaged = 0;
                int16_t wanted = (int16_t)CALLF(clamp, data_byte((uint16_t)(NATION_TAX_FACTOR + loser_nation)) >> 2, 3, 6);
                if (wanted > holds)
                    damaged = 1;
            } else if (!(data_byte(HEADER_FLAGS) & HEADER_FLAG_INDEPENDENCE)) {
                /* a warship: kept while the nation has fewer than its colonies (and at most 8 warships) */
                int16_t count = nation_unit_type_count(loser_nation, type);
                uint8_t colonies = data_byte((uint16_t)(NATION_COLONY_COUNTS + loser_nation));
                if (count > colonies || data_byte((uint16_t)(NATION_WARSHIPS + loser_nation)) > 8)
                    damaged = 0;
                if (unit_type_of(loser) == FRIGATE && winner_type == FRIGATE &&
                    nation_unit_type_count(winner_nation, FRIGATE) < (uint8_t)count)
                    damaged = 0;
                if (count < 2 && data_byte((uint16_t)(NATION_COLONY_COUNTS + loser_nation)) != 0)
                    damaged = 1;
            }
        }
        if ((data_byte(HEADER_FLAGS) & HEADER_FLAG_INDEPENDENCE) && loser_nation == (int16_t)data_word(TORY_NATION) &&
            unit_type_of(loser) == MAN_O_WAR && nation_unit_type_count(loser_nation, MAN_O_WAR) < 2)
            damaged = 1;
        if (winner < 0)
            damaged = 1;
        if (!damaged) {
            type = unit_type_of(loser);
            uint16_t holds = (uint16_t)(NATION_SHIP_HOLDS + loser_nation);
            set_data_byte(holds, (uint8_t)(data_byte(holds) - unit_type_byte(type, UNIT_TYPE_CARGO)));
            uint16_t count = (uint16_t)(NATION_UNIT_TYPE_COUNTS + loser_nation * 19 + type);
            set_data_byte(count, (uint8_t)(data_byte(count) - 1));
            if (unit_type_byte(type, UNIT_TYPE_ATTACK)) {
                uint16_t warships = (uint16_t)(NATION_WARSHIPS + loser_nation);
                set_data_byte(warships, (uint8_t)(data_byte(warships) - 1));
            }
        }
    }
    if (damaged) {
        int16_t best = 999, best_distance = 9999, repair_x = 0, repair_y = 0;
        for (int16_t colony = 0; colony < (int16_t)data_word(COLONY_COUNT); colony++) {
            uint16_t record = colony_record(colony);
            if (data_byte((uint16_t)(record + COLONY_NATION)) != (uint8_t)loser_nation)
                continue;
            if (!CALLF(colony_has_building, U16(colony), DRYDOCK))
                continue;
            int16_t distance = (int16_t)CALLF(map_distance_between, U16(x), U16(y), data_byte((uint16_t)(record + COLONY_X)),
                                              data_byte((uint16_t)(record + COLONY_Y)));
            if (distance > best_distance || distance == 0)
                continue;
            best_distance = distance;
            best = colony;
            repair_x = data_byte((uint16_t)(record + COLONY_X));
            repair_y = data_byte((uint16_t)(record + COLONY_Y));
        }
        if (best == 999) {
            repair_x = repair_y = (int16_t)(loser_nation + EUROPE_POSITION);
            if ((data_byte(HEADER_FLAGS) & HEADER_FLAG_INDEPENDENCE) && loser_nation == (int16_t)data_word(PLAYER_NATION)) {
                damaged = 0;
                goto lost;
            }
            uint16_t port = data_word((uint16_t)(HOME_PORT_NAMES + loser_nation * 2));
            if (loser_nation == (int16_t)data_word(TORY_NATION))
                port = data_word((uint16_t)(HOME_PORT_NAMES + data_word(PLAYER_NATION) * 2));
            set_table_string(2, port);
        } else
            set_message_string(2, (uint16_t)(colony_record(best) + COLONY_NAME));
        set_unit_byte(loser, UNIT_STATUS, (uint8_t)(unit_byte(loser, UNIT_STATUS) | UNIT_STATUS_DAMAGED));
        set_unit_byte(loser, UNIT_WORK_TURNS, 0);
        set_unit_byte(loser, UNIT_CARGO_COUNT, 0);
        set_unit_byte(loser, UNIT_ORDERS, ORDERS_NONE);
        set_unit_byte(loser, UNIT_GOTO_X, data_byte(nation_field(loser_nation, COMBAT_NATION_REPAIR_PLACE)));
        set_unit_byte(loser, UNIT_GOTO_Y, data_byte(nation_field(loser_nation, COMBAT_NATION_REPAIR_PLACE + 1)));
        /* the repair time: what the ship's strength exceeds the winner's (twice, on land) */
        int16_t strength = unit_type_byte((uint8_t)winner_type, UNIT_TYPE_COMBAT);
        if (!unit_is_ship(winner))
            strength = (int16_t)(strength << 1);
        uint8_t own = unit_type_byte(unit_type_of(loser), UNIT_TYPE_COMBAT);
        if (own > strength)
            set_unit_byte(loser, UNIT_WORK_TURNS, (uint8_t)(own - (uint8_t)strength));
        if (unit_type_of(loser) == FRIGATE && unit_byte(loser, UNIT_WORK_TURNS) < 4)
            set_unit_byte(loser, UNIT_WORK_TURNS, 4);
        if (unit_type_of(loser) == MAN_O_WAR && unit_byte(loser, UNIT_WORK_TURNS) < 8)
            set_unit_byte(loser, UNIT_WORK_TURNS, 8);
        unit_take_off(loser);
        unit_put_on(loser, repair_x, repair_y);
        if (show)
            show_advisor(COMBAT_SHIPDAMAGE_SECTION, ADVISOR_NONE);
    }
lost:
    if (damaged)
        return deleted;
    if (ship_lost) {
        set_table_string(2, adjective(winner_nation));
        set_table_string(3, unit_type_name((uint8_t)winner_type));
        if (show) {
            sound_effect(0x57);
            if (is_human_european(loser_nation))
                CALLF(music_event_mood, 1);
            if (is_human_european(winner_nation))
                CALLF(music_event_mood, 4);
            show_advisor(COMBAT_SHIPSUNK_SECTION, ADVISOR_NONE);
        }
    }
    if (unit_byte(loser, UNIT_STATUS) & COMBAT_UNIT_TAXED) {
        /* (the tax of the purchase after the unit's: as the original reads it) */
        int16_t found = -1, k;
        for (k = 0; found < 0 && k < 6; k++)
            if (data_byte((uint16_t)(AI_PURCHASES + k * AI_PURCHASE_SIZE + AI_PURCHASE_TYPE)) == unit_type_of(loser))
                found = k;
        if (found > 0) {
            uint16_t tax_field = nation_field(loser_nation, EUROPEAN_NATION_TAX_RATE);
            int8_t tax = (int8_t)data_byte(tax_field);
            int8_t relief = (int8_t)data_byte((uint16_t)(AI_PURCHASES + k * AI_PURCHASE_SIZE + COMBAT_PURCHASE_TAX));
            if (tax > relief)
                tax = relief;
            int16_t lowered = tax;
            if (lowered > 0) {
                set_data_byte(tax_field, (uint8_t)(data_byte(tax_field) - (uint8_t)lowered));
                if (is_human_european(loser_nation)) {
                    set_table_string(0, data_word((uint16_t)(DIFFICULTY_NAMES + data_byte(DIFFICULTY) * 2)));
                    set_message_string(1, (uint16_t)(PLAYERS + loser_nation * PLAYER_SIZE));
                    set_table_string(2, unit_type_name(unit_type_of(loser)));
                    set_message_number(0, lowered);
                    set_message_number(1, (int8_t)data_byte(tax_field));
                }
            }
        }
    }
    CALLF(unit_delete, U16(loser));
    return 1;
}

/* The checks see the calls that wait for nothing: no message (`show` clear) and no menu of goods
 * for a human winner. */
static int loss_waits_for_nothing(void)
{
    int16_t winner = (int16_t)arg_far(1);
    return arg_far(2) == 0 && (winner < 0 || !is_human_european((int16_t)unit_nation_of(winner)));
}

LIFTED_FAR_CHECKED_WHEN(unit_lose_battle, loss_waits_for_nothing())
/* int (int loser, int winner, int show, int x, int y) */
{
    /* the original's variable for the winner's nation, read before it is set when no unit won */
    uint16_t stale_nation = RW(SS, (uint16_t)(SP - 2 - 0x30));
    int16_t loser = (int16_t)arg_far(0), winner = (int16_t)arg_far(1), show = (int16_t)arg_far(2);
    int16_t x = (int16_t)arg_far(3), y = (int16_t)arg_far(4);
    uint16_t entry = frame_open(0x40);
    int16_t deleted = lose_battle(loser, winner, show, x, y, stale_nation);
    SP = entry;
    result_word(U16(deleted));
}

/* Every unit of the loser's stack loses (the winner's index, in place, follows the deletions). */
LIFTED_FAR_CHECKED_WHEN(unit_stack_lose_battle, loss_waits_for_nothing())
/* void (int unit, int winner, int show, int x, int y) */
{
    uint16_t args = (uint16_t)(SP + 4);
#define ARG(n) RW(SS, (uint16_t)(args + 2 * (n)))
    uint16_t entry = frame_open(4);
    AX = ARG(0);
    int16_t unit = (int16_t)CALLF0(unit_first_on_tile);
    for (;;) {
        WW(SS, args, U16(unit));
        if (unit < 0)
            break;
        int16_t next = next_unit_on_tile(unit);
        if (CALLF(unit_lose_battle, U16(unit), ARG(1), ARG(2), ARG(3), ARG(4))) {
            if (next > unit)
                next--;
            if ((int16_t)ARG(1) > unit)
                WW(SS, (uint16_t)(args + 2), (uint16_t)(ARG(1) - 1));
        }
        unit = next;
    }
#undef ARG
    SP = entry;
    result_word(U16(unit));
}

/* ---- the natives' raids ---- */

static int tribe_resents(int16_t owner)
{
    return !(CALLF(nation_relation, data_word(SELECTED_TRIBE_NATION), U16(owner)) & 2);
}

static void change_alarm(int16_t tribe, int16_t owner, int16_t change)
{
    if (tribe_resents(owner))
        CALLF(tribe_change_alarm, U16(tribe), U16(owner), U16(change), 0);
}

/* A tribe's braves beat a colony's defender (or its colonists): the colony may lose goods (horses
 * and muskets go to the tribe), a building (the highest level of it), a ship in port, or gold
 * (its nation's); stockades and forts and the difficulty make it less likely ('forced': always
 * raided). The village's alarm toward the nation is spent. */
LIFTED_FAR_UNCHECKED(tribe_raid_colony) /* void (int nation, int colony, int village, int forced, int attacker_type) */
{
    int16_t nation = (int16_t)arg_far(0), colony = (int16_t)arg_far(1), village = (int16_t)arg_far(2);
    uint16_t forced = arg_far(3);
    uint16_t entry = frame_open(0x28);
    int16_t tribe = (int16_t)(nation - EUROPEAN_NATION_COUNT);
    int16_t goods = 0, building = 0, ship = 0, outcome;
    int32_t gold = 0;
    return_nothing();
    CALLF(tribe_select, U16(tribe));
    CALLF(colony_select, U16(colony));
    int16_t owner = data_byte((uint16_t)(selected_colony() + COLONY_NATION));
    set_table_string(0, people_name(nation));
    set_message_string(1, (uint16_t)(selected_colony() + COLONY_NAME));
    int16_t defence = (int16_t)(CALLF(selected_colony_building_level, STOCKADE) * 3 + 1);
    CALLF(random_reseed, data_word(GAME_RANDOM_SEED));
    int16_t roll = (int16_t)(random_number(0, 12) - 1);
    if (is_human_european(owner))
        roll = (int16_t)(roll + data_byte(DIFFICULTY) - 2);
    if (roll < defence && !forced)
        goto nothing;
    outcome = random_number(1, 4);
    if ((int16_t)(-(data_byte(DIFFICULTY) - 2) * 40) > (int16_t)data_word(TURN) && data_byte(DIFFICULTY) <= 1 &&
        (outcome == 2 || outcome == 3))
        outcome = 0;
    if (outcome == 2) {
        int16_t limit = is_human_european(owner) ? data_byte(DIFFICULTY) : 1;
        if (random_number(0, 8) > limit + 2)
            outcome = 1;
        if (CALLF(current_colony_has_building, FORT))
            outcome = 1;
    }
    if (outcome == 4 && CALLF(current_colony_has_building, STOCKADE))
        outcome = 1;
    if (outcome == 3 && CALLF(current_colony_has_building, FORTRESS))
        outcome = 0;
    if (outcome == 1 && CALLF(current_colony_has_building, STOCKADE) && random_number(0, 8) > data_byte(DIFFICULTY))
        outcome = 0;
    switch (outcome) {
    case 1: {
        /* goods: any kind stored (10 or more), horses first when the tribe has none */
        int16_t tries = 0;
        do {
            tries++;
            goods = random_number(0, 15);
            if (data_byte((uint16_t)(selected_tribe_record() + COMBAT_TRIBE_HORSES)) == 0 && tries == 1 &&
                (int16_t)data_word((uint16_t)(selected_colony() + COLONY_GOODS + goods * 2)) > 0x34 &&
                random_number(0, 1) == 0)
                goods = HORSES;
            if (goods == MUSKETS)
                random_number(0, 200);  /* (drawn, not used) */
        } while (tries < 100 && (int16_t)data_word((uint16_t)(selected_colony() + COLONY_GOODS + goods * 2)) < 10);
        if (tries >= 100)
            goto nothing;
        break;
    }
    case 2: {
        /* a building the colony has, not its town hall, carpenter's, the stockades, the basic
         * houses or what it is building */
        int16_t tries = 0, ok;
        int16_t producing_kind = (int16_t)CALLF(production_decode,
                                                U16((int8_t)data_byte((uint16_t)(selected_colony() + COLONY_PRODUCING))), 0);
        do {
            ok = 1;
            tries++;
            building = random_number(0, 0x29);
            if (building == CARPENTERS_SHOP)
                ok = 0;
            if (CALLF(building_base_level, U16(building)) == TOWN_HALL)
                ok = 0;
            if (producing_kind == PRODUCING_BUILDING) {
                uint16_t level = CALLF(building_base_level, U16((int8_t)data_byte((uint16_t)(selected_colony() + COLONY_PRODUCING))));
                if (CALLF(building_base_level, U16(building)) == level)
                    ok = 0;
            }
            if (building == BLACKSMITHS_HOUSE || building == WEAVERS_HOUSE || building == TOBACCONISTS_HOUSE ||
                building == RUM_DISTILLERS_HOUSE || building == STOCKADE || building == FORT || building == FORTRESS ||
                building == FUR_TRADERS_HOUSE)
                ok = 0;
            if (tries >= 100)
                break;
        } while (!CALLF(current_colony_has_building, U16(building)) || !ok);
        if (tries >= 100 || !ok)
            goto nothing;
        do {
            ok = 1;
            int16_t next = (int8_t)data_byte((uint16_t)(BUILDINGS + building * BUILDING_SIZE + BUILDING_NEXT_LEVEL));
            if (next >= 0 && CALLF(current_colony_has_building, U16(next))) {
                building = next;
                ok = 0;
            }
        } while (!ok);
        break;
    }
    case 3:
        /* a ship in the colony's port */
        AX = data_byte((uint16_t)(selected_colony() + COLONY_X));
        DX = data_byte((uint16_t)(selected_colony() + COLONY_Y));
        ship = (int16_t)CALLF0(unit_stack_at);
        if (!CALLF(unit_stack_has_ship, U16(ship)))
            goto nothing;
        while (!unit_is_ship(ship))
            ship = next_unit_on_tile(ship);
        break;
    case 4: {
        /* gold: up to the nation's gold times the colony's size over its tax factor, 50 at least */
        uint16_t treasury = nation_field(owner, EUROPEAN_NATION_GOLD);
        int32_t most = data_long(treasury) * (int8_t)data_byte((uint16_t)(selected_colony() + COLONY_POPULATION)) /
                       (int32_t)(data_byte((uint16_t)(NATION_TAX_FACTOR + owner)) + 1) + 10;
        int16_t high = most > 0x7fff ? 0x7fff : (int16_t)most;
        gold = random_number(50, high);
        if (data_long(treasury) < gold || gold < 50)
            goto nothing;
        break;
    }
    default:
        break;
    }
    goto told;
nothing:
    outcome = 0;
told:
    set_table_string(3, adjective(owner));
    if (!is_human_european(owner) && outcome)
        show_advisor(COMBAT_RAIDWREAK_SECTION, ADVISOR_INDIAN);
    if (is_human_european(owner)) {
        if (outcome)
            CALLF(music_play_track, 0x32);
        else
            CALLF(music_set_next_mood, 2);
    }
    switch (outcome) {
    case 1: {
        uint16_t stored = (uint16_t)(selected_colony() + COLONY_GOODS + goods * 2);
        if (data_word(stored) == 0)
            break;
        set_table_string(2, data_word((uint16_t)(CARGO_NAMES + goods * 2)));
        int16_t half = (int16_t)((int16_t)data_word(stored) >> 1);
        int16_t taken = random_number(half > 10 ? 10 : half, half);
        if ((int16_t)data_word(stored) <= taken)
            taken = (int16_t)data_word(stored);
        if (taken < 1)
            taken = 1;
        set_data_word(stored, (uint16_t)(data_word(stored) - taken));
        if (is_human_european(owner)) {
            sound_effect(0x4f);
            show_advisor(COMBAT_RAIDSTORES_SECTION, ADVISOR_COLONY);
        }
        if (goods == HORSES) {
            uint16_t horses = (uint16_t)(selected_tribe_record() + COMBAT_TRIBE_HORSES);
            set_data_byte(horses, (uint8_t)(data_byte(horses) + 1));
            uint16_t count = (uint16_t)(selected_tribe_record() + COMBAT_TRIBE_HORSE_COUNT);
            set_data_word(count, (uint16_t)(data_word(count) + 25));
        }
        if (goods == MUSKETS) {
            uint16_t muskets = (uint16_t)(selected_tribe_record() + COMBAT_TRIBE_MUSKETS);
            set_data_byte(muskets, (uint8_t)(data_byte(muskets) + 1));
            if (taken >= 50)
                set_data_byte(muskets, (uint8_t)(data_byte(muskets) + 1));
        }
        change_alarm(tribe, owner, -4);
        break;
    }
    case 2: {
        uint16_t record = (uint16_t)(BUILDINGS + building * BUILDING_SIZE);
        set_table_string(2, data_word((uint16_t)(record + BUILDING_NAME)));
        if (building == WAREHOUSE) {
            uint16_t level = (uint16_t)(selected_colony() + COLONY_STORAGE_LEVEL);
            set_data_byte(level, (uint8_t)(data_byte(level) - 1));
            if (data_byte(level) == 0)
                CALLF(selected_colony_set_building, WAREHOUSE, 0);
            else
                set_table_string(2, data_word((uint16_t)(BUILDINGS + WAREHOUSE_EXPANSION * BUILDING_SIZE + BUILDING_NAME)));
        } else if (building == CAPITOL) {
            uint16_t level = (uint16_t)(selected_colony() + COMBAT_COLONY_CAPITOL_LEVEL);
            set_data_byte(level, (uint8_t)(data_byte(level) - 1));
            if (data_byte(level) == 0)
                CALLF(selected_colony_set_building, CAPITOL, 0);
            set_table_string(2, data_word((uint16_t)(BUILDINGS + CAPITOL_EXPANSION * BUILDING_SIZE + BUILDING_NAME)));
        } else {
            if ((int8_t)data_byte((uint16_t)(record + BUILDING_PREVIOUS_LEVEL)) < 0) {
                /* the workers of a building gone are put to the fields (job 13) */
                int16_t job = (int16_t)CALLF(building_job, U16(building));
                if (job >= 0)
                    for (int16_t i = 0; i < (int8_t)data_byte((uint16_t)(selected_colony() + COLONY_POPULATION)); i++)
                        if ((int16_t)CALLF(selected_colony_colonist_job, U16(i)) == job)
                            CALLF(selected_colony_set_colonist_job, U16(i), 0xd);
            }
            CALLF(selected_colony_set_building, U16(building), 0);
        }
        if (is_human_european(owner)) {
            sound_effect(0x53);
            show_advisor(COMBAT_RAIDBURN_SECTION, ADVISOR_COLONY);
        }
        change_alarm(tribe, owner, -12);
        break;
    }
    case 3:
        set_table_string(2, unit_type_name(unit_type_of(ship)));
        if (is_human_european(owner)) {
            sound_effect(0x4b);
            sound_effect(0x4d);
            show_advisor(COMBAT_RAIDSHIP_SECTION, ADVISOR_COLONY);
        }
        CALLF(unit_lose_battle, U16(ship), 0xffff, 1, unit_byte(ship, UNIT_X), unit_byte(ship, UNIT_Y));
        change_alarm(tribe, owner, -16);
        break;
    case 4: {
        set_data_long(MESSAGE_NUMBERS, gold);
        uint16_t treasury = nation_field(owner, EUROPEAN_NATION_GOLD);
        set_data_long(treasury, data_long(treasury) - gold);
        if (is_human_european(owner)) {
            sound_effect(0x4e);
            show_advisor(COMBAT_RAIDGOLD_SECTION, ADVISOR_COLONY);
        }
        change_alarm(tribe, owner, -8);
        break;
    }
    default:
        if (is_human_european(owner)) {
            sound_effect(0x5b);
            show_advisor(COMBAT_RAIDNOTHING_SECTION, ADVISOR_COLONY);
        }
        break;
    }
    set_data_word(village_alarm_field(village, owner), 0);
    SP = entry;
}
