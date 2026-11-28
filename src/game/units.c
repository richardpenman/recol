/* Units (segment 0427): records of UNIT_SIZE bytes at UNITS in the data segment. The units on
 * the same tile form a list (UNIT_PREVIOUS_ON_TILE, UNIT_NEXT_ON_TILE). These functions take
 * their arguments in registers (AX, DX). */
#include "game.h"
#include "lift.h"

static uint16_t unit_field(int16_t unit, uint16_t field)
{
    return data_word((uint16_t)(UNITS + unit * UNIT_SIZE + field));
}

static int16_t first_on_tile(int16_t unit)
{
    if (unit >= 0)
        for (int16_t previous; (previous = (int16_t)unit_field(unit, UNIT_PREVIOUS_ON_TILE)) >= 0;)
            unit = previous;
    return unit;
}

LIFTED_FAR(unit_first_on_tile) /* int (int unit in AX) */
{
    AX = (uint16_t)first_on_tile((int16_t)AX);
}

LIFTED_FAR(unit_last_on_tile) /* int (int unit in AX) */
{
    int16_t unit = (int16_t)AX;
    if (unit >= 0)
        for (int16_t next; (next = (int16_t)unit_field(unit, UNIT_NEXT_ON_TILE)) >= 0;)
            unit = next;
    AX = (uint16_t)unit;
}

LIFTED_FAR(unit_next_on_tile) /* int (int unit in AX): the next unit, or -1 */
{
    int16_t unit = (int16_t)AX;
    AX = unit >= 0 ? unit_field(unit, UNIT_NEXT_ON_TILE) : (uint16_t)unit;
}

LIFTED_FAR(unit_stack_at) /* int (int x in AX, int y in DX): the first unit on the tile, or -1 */
{
    int16_t x = (int16_t)AX, y = (int16_t)DX;
    int inner = is_inner_tile(x, y);
    if (inner && unit_nation_at(x, y) < 0) {
        AX = 0xffff;
        return;
    }
    int16_t found = -1;
    for (int16_t unit = 0; unit < (int16_t)data_word(UNIT_COUNT) && found < 0; unit++)
        if (data_byte((uint16_t)(UNITS + unit * UNIT_SIZE + UNIT_X)) == (uint8_t)x &&
            data_byte((uint16_t)(UNITS + unit * UNIT_SIZE + UNIT_Y)) == (uint8_t)y)
            found = unit;
    found = first_on_tile(found);
    if (found < 0 && inner) {
        /* the map says there are units, but none is there: "UNITFLAG" in GAME.TXT */
        call_far_function(message_set_number, 3, 0, (uint16_t)x, x < 0 ? 0xffff : 0);
        call_far_function(message_set_number, 3, 1, (uint16_t)y, y < 0 ? 0xffff : 0);
        uint16_t name = call_far_function(nation_adjective, 1, (uint16_t)unit_nation_at(x, y));
        call_far_function(message_set_table_string, 2, 0, name);
        AX = 0x1ea;     /* "UNITFLAG" */
        DX = 0;
        BX = 0x87c;     /* "GAME" */
        call_far_function(message_show, 0);
    }
    AX = (uint16_t)found;
}

/* The unit's movement points: its type's, and 3 more for ships with Ferdinand Magellan. */
LIFTED_FAR(unit_movement_points) /* char (int unit) */
{
    uint16_t record = (uint16_t)(UNITS + (int16_t)arg_far(0) * UNIT_SIZE);
    uint8_t type = data_byte((uint16_t)(record + UNIT_TYPE));
    uint8_t moves = data_byte((uint16_t)(UNIT_TYPES + type * UNIT_TYPE_SIZE + UNIT_TYPE_MOVES));
    uint16_t nation = data_byte((uint16_t)(record + UNIT_NATION)) & 0x0f;
    if (call_far_function(nation_has_founding_father, 2, nation, FERDINAND_MAGELLAN) && type >= CARAVEL &&
        type <= MAN_O_WAR)
        moves = (uint8_t)(moves + 3);
    return_byte(moves);
}

/* Spends all of the unit's movement points for this turn. */
LIFTED_FAR(unit_use_up_moves) /* void (int unit) */
{
    int16_t unit = (int16_t)arg_far(0);
    uint8_t moves = (uint8_t)call_far_function(unit_movement_points, 1, (uint16_t)unit);
    set_data_byte((uint16_t)(UNITS + unit * UNIT_SIZE + UNIT_MOVES_USED), moves);
    return_byte(moves);
}

static uint16_t unit_record(int16_t unit) { return (uint16_t)(UNITS + unit * UNIT_SIZE); }

/* Takes the unit off its tile: out of the tile's list (the map's flag cleared if it was the
 * only one), its position set to (-1, -1). */
LIFTED_FAR(unit_take_off_tile) /* void (int unit in AX) */
{
    uint16_t record = unit_record((int16_t)AX);
    int16_t previous = (int16_t)data_word((uint16_t)(record + UNIT_PREVIOUS_ON_TILE));
    int16_t next = (int16_t)data_word((uint16_t)(record + UNIT_NEXT_ON_TILE));
    int linked = 0;
    if (previous >= 0) {
        set_data_word((uint16_t)(unit_record(previous) + UNIT_NEXT_ON_TILE), (uint16_t)next);
        linked = 1;
    }
    /* (the previous unit's link may have been this one's: read it again) */
    next = (int16_t)data_word((uint16_t)(record + UNIT_NEXT_ON_TILE));
    if (next >= 0) {
        set_data_word((uint16_t)(unit_record(next) + UNIT_PREVIOUS_ON_TILE),
                      data_word((uint16_t)(record + UNIT_PREVIOUS_ON_TILE)));
        linked = 1;
    }
    uint8_t x = data_byte((uint16_t)(record + UNIT_X)), y = data_byte((uint16_t)(record + UNIT_Y));
    if (!linked && is_inner_tile(x, y))
        call_far_function(map_set_flags, 4, x, y, 1, 0);    /* no more units there */
    set_data_byte((uint16_t)(record + UNIT_X), 0xff);
    set_data_byte((uint16_t)(record + UNIT_Y), 0xff);
    return_nothing();
}

/* Deletes the unit: the later units move down a place, and the unit indices kept in the units
 * and the header follow. */
LIFTED_FAR(unit_delete) /* void (int unit) */
{
    int16_t unit = (int16_t)arg_far(0);
    return_nothing();
    if (unit < 0)
        return;
    uint16_t record = unit_record(unit);
    int nation = data_byte((uint16_t)(record + UNIT_NATION)) & 0x0f;
    if (nation < EUROPEAN_NATION_COUNT && data_byte((uint16_t)(EUROPEAN_UNIT_COUNTERS + nation)))
        set_data_byte((uint16_t)(EUROPEAN_UNIT_COUNTERS + nation),
                      (uint8_t)(data_byte((uint16_t)(EUROPEAN_UNIT_COUNTERS + nation)) - 1));
    int8_t village = (int8_t)data_byte((uint16_t)(record + UNIT_HOME_VILLAGE));
    if (nation >= EUROPEAN_NATION_COUNT && village >= 0) {
        uint16_t flags = (uint16_t)(VILLAGES + village * VILLAGE_SIZE + VILLAGE_FLAGS);
        set_data_byte(flags, data_byte(flags) | 1);
    }
    AX = (uint16_t)unit;
    call_far_function(unit_take_off_tile, 0);
    int16_t count = (int16_t)data_word(UNIT_COUNT);
    for (int16_t moved = unit; moved < count - 1; moved++)
        for (uint16_t i = 0; i < UNIT_SIZE; i++)
            set_data_byte((uint16_t)(unit_record(moved) + i), data_byte((uint16_t)(unit_record(moved + 1) + i)));
    count--;
    set_data_word(UNIT_COUNT, (uint16_t)count);
    for (int16_t other = 0; other < count; other++) {
        uint16_t links = (uint16_t)(unit_record(other) + UNIT_PREVIOUS_ON_TILE);
        if ((int16_t)data_word(links) > unit)
            set_data_word(links, (uint16_t)(data_word(links) - 1));
        if ((int16_t)data_word((uint16_t)(links + 2)) > unit)
            set_data_word((uint16_t)(links + 2), (uint16_t)(data_word((uint16_t)(links + 2)) - 1));
    }
    int16_t kept = (int16_t)data_word(HEADER_UNIT_INDEX);
    if (kept != 0 && unit <= kept)
        set_data_word(HEADER_UNIT_INDEX, (uint16_t)(kept - 1));
}

/* Puts the unit on a tile, first in the tile's list; on an empty tile the map gets the units'
 * flag and nation (not for natives on a Lost City Rumour). */
LIFTED_FAR(unit_put_on_tile) /* void (int unit in AX, int x in DX, int y in BX) */
{
    int16_t unit = (int16_t)AX, x = (int16_t)DX, y = (int16_t)BX;
    AX = (uint16_t)x;
    DX = (uint16_t)y;
    int16_t first = (int16_t)call_far_function(unit_stack_at, 0);
    uint16_t record = unit_record(unit);
    set_data_byte((uint16_t)(record + UNIT_X), (uint8_t)x);
    set_data_byte((uint16_t)(record + UNIT_Y), (uint8_t)y);
    set_data_word((uint16_t)(record + UNIT_PREVIOUS_ON_TILE), 0xffff);
    set_data_word((uint16_t)(record + UNIT_NEXT_ON_TILE), (uint16_t)first);
    return_nothing();
    if (first >= 0) {
        set_data_word((uint16_t)(unit_record(first) + UNIT_PREVIOUS_ON_TILE), (uint16_t)unit);
        return;
    }
    if (!is_inner_tile(x, y))
        return;
    call_far_function(map_set_flags, 4, (uint16_t)x, (uint16_t)y, 1, 1);
    int nation = data_byte((uint16_t)(record + UNIT_NATION)) & 0x0f;
    if (nation < EUROPEAN_NATION_COUNT || !has_rumour(x, y))
        call_far_function(map_set_occupant_nation, 3, (uint16_t)x, (uint16_t)y, (uint16_t)nation);
}

static int16_t next_on_tile(int16_t unit)
{
    return unit >= 0 ? (int16_t)unit_field(unit, UNIT_NEXT_ON_TILE) : unit;
}

LIFTED_FAR(unit_nth_on_tile) /* int (int unit in AX, int n in DX): of the unit's tile, or -1 */
{
    int16_t n = (int16_t)DX, found = -1, index = -1;
    for (int16_t unit = first_on_tile((int16_t)AX); unit >= 0 && found < 0; unit = next_on_tile(unit))
        if (++index == n)
            found = unit;
    AX = (uint16_t)found;
}

LIFTED_FAR(unit_place_on_tile) /* int (int unit in AX): its place in the tile's list, from 0 */
{
    int16_t place = -1;
    for (int16_t unit = (int16_t)AX; unit >= 0; unit = (int16_t)unit_field(unit, UNIT_PREVIOUS_ON_TILE))
        place++;
    AX = (uint16_t)place;
}

LIFTED_FAR(unit_count_on_tile) /* int (int unit): the units on its tile */
{
    int16_t count = 0;
    for (int16_t unit = first_on_tile((int16_t)arg_far(0)); unit >= 0; unit = next_on_tile(unit))
        count++;
    AX = (uint16_t)count;
}

/* How far a unit sees: 1 tile, 2 for galleons, privateers and frigates and (with Hernando De
 * Soto) for land units, one more for scouts. Reveals the map around the unit. */
LIFTED_FAR(unit_reveal_surroundings) /* void (int unit in AX) */
{
    int16_t unit = (int16_t)AX;
    uint16_t record = unit_record(unit);
    int type = data_byte((uint16_t)(record + UNIT_TYPE));
    int radius = 1;
    if (type == GALLEON || type == PRIVATEER || type == FRIGATE)
        radius = 2;
    int nation = data_byte((uint16_t)(record + UNIT_NATION)) & 0x0f;
    if (call_far_function(nation_has_founding_father, 2, nation, HERNANDO_DE_SOTO) &&
        (type < CARAVEL || type > MAN_O_WAR))
        radius = 2;
    if (type == SCOUT)
        radius++;
    AX = (uint16_t)unit;
    DX = (uint16_t)radius;
    call_far_function(unit_reveal_map_around, 0);
    return_nothing();
}

static int is_human_player(int nation)
{
    return nation < EUROPEAN_NATION_COUNT &&
           data_byte((uint16_t)(PLAYERS + nation * PLAYER_SIZE + PLAYER_CONTROL)) == 0;
}

/* Creates a unit at the end of the table and puts it on the tile; returns its index, or -1 when
 * the table is full (a message for the human player). */
LIFTED_FAR(unit_create) /* int (int type, int nation, int x, int y) */
{
    int type = (uint8_t)arg_far(0), nation = (int16_t)arg_far(1);
    int16_t x = (int16_t)arg_far(2), y = (int16_t)arg_far(3);
    int16_t unit_count = (int16_t)data_word(UNIT_COUNT);
    if (!is_human_player(nation) && unit_count >= MAXIMUM_UNIT_COUNT - 8) {
        AX = 0xffff;
        return;
    }
    if (unit_count >= MAXIMUM_UNIT_COUNT ||
        (nation < EUROPEAN_NATION_COUNT && data_byte((uint16_t)(EUROPEAN_UNIT_COUNTERS + nation)) > 200)) {
        if (is_human_player(nation)) {
            BX = 0x1f3;     /* "TOOMANYUNITS" in GAME.TXT */
            call_far_function(message_show_game_text, 0);
        }
        AX = 0xffff;
        return;
    }
    int16_t unit = unit_count;
    set_data_word(UNIT_COUNT, (uint16_t)(unit_count + 1));
    uint16_t record = unit_record(unit);
    set_data_byte((uint16_t)(record + UNIT_TYPE), (uint8_t)type);
    set_data_byte((uint16_t)(record + UNIT_NATION), (uint8_t)nation);
    set_data_byte((uint16_t)(record + UNIT_MOVES_USED), 0);
    set_data_byte((uint16_t)(record + UNIT_UNKNOWN_07), 0x58);
    static const uint8_t cleared[] = {UNIT_STATUS, UNIT_ORDERS, UNIT_CARGO_COUNT, UNIT_UNKNOWN_16,
                                      UNIT_CARGO_AMOUNTS, UNIT_CARGO_AMOUNTS + 1};
    for (unsigned i = 0; i < sizeof cleared; i++)
        set_data_byte((uint16_t)(record + cleared[i]), 0);
    set_data_byte((uint16_t)(record + UNIT_UNKNOWN_12), 0xff);
    if (nation >= EUROPEAN_NATION_COUNT)
        set_data_word((uint16_t)(record + UNIT_UNKNOWN_12), data_word(HEADER_UNKNOWN_538E));
    set_data_byte((uint16_t)(record + UNIT_HOME_VILLAGE), 0xff);
    int16_t colony = (int16_t)call_far_function(colony_at, 2, (uint16_t)x, (uint16_t)y);
    if (colony >= 0)
        set_data_byte((uint16_t)(record + UNIT_HOME_VILLAGE), (uint8_t)colony);
    if (data_byte((uint16_t)(UNIT_TYPES + type * UNIT_TYPE_SIZE + UNIT_TYPE_CARGO))) {
        set_data_byte((uint16_t)(record + UNIT_SPECIALTY), 0);
        if (type == WAGON_TRAIN)
            set_data_byte((uint16_t)(record + UNIT_CARGO_AMOUNTS + 4), 0);
    } else {
        set_data_byte((uint16_t)(record + UNIT_SPECIALTY),
                      type == CONTINENTAL_CAVALRY || type == CONTINENTAL_ARMY ? VETERAN_SOLDIER : NO_SPECIALTY);
    }
    if (type == PIONEER)
        set_data_byte((uint16_t)(record + UNIT_TOOLS), 100);
    set_data_word((uint16_t)(record + UNIT_PREVIOUS_ON_TILE), 0xffff);
    set_data_word((uint16_t)(record + UNIT_NEXT_ON_TILE), 0xffff);
    set_data_byte((uint16_t)(record + UNIT_X), 0xff);
    set_data_byte((uint16_t)(record + UNIT_Y), 0xff);
    AX = (uint16_t)unit;
    DX = (uint16_t)x;
    BX = (uint16_t)y;
    call_far_function(unit_put_on_tile, 0);
    AX = (uint16_t)unit;
    call_far_function(unit_reveal_surroundings, 0);
    AX = (uint16_t)unit;
}

static uint8_t unit_type_field(int type, uint16_t field)
{
    return data_byte((uint16_t)(UNIT_TYPES + type * UNIT_TYPE_SIZE + field));
}

static int is_ship(int type) { return type >= CARAVEL && type <= MAN_O_WAR; }

static int is_soldier(int type)
{
    return type == SOLDIER || type == DRAGOON || (type >= REGULAR && type <= CONTINENTAL_ARMY);
}

/* Adds up something (enum StackTotal) over the units on the unit's tile. */
LIFTED_FAR(unit_stack_total) /* int (int unit, int what) */
{
    uint16_t what = arg_far(1);
    int16_t total = 0;
    for (int16_t unit = first_on_tile((int16_t)arg_far(0)); unit >= 0; unit = next_on_tile(unit)) {
        uint16_t record = unit_record(unit);
        int type = data_byte((uint16_t)(record + UNIT_TYPE));
        switch (what) {
        case STACK_VALUE:
            total = (int16_t)(total + unit_type_field(type, UNIT_TYPE_COST));
            break;
        case STACK_UNITS:
            total++;
            break;
        case STACK_PIONEERS:
            total = (int16_t)(total + (type == PIONEER));
            break;
        case STACK_SOLDIERS:
            total = (int16_t)(total + is_soldier(type));
            break;
        case STACK_SCOUTS:
            total = (int16_t)(total + (type == SCOUT));
            break;
        case STACK_SOLDIERS_AND_VETERANS:   /* the continental units, veterans, count twice */
            total = (int16_t)(total + (type == SOLDIER || type == DRAGOON ||
                                       data_byte((uint16_t)(record + UNIT_SPECIALTY)) == VETERAN_SOLDIER) +
                              (type >= REGULAR && type <= CONTINENTAL_ARMY));
            break;
        case STACK_ARMED_LAND_UNITS:
            total = (int16_t)(total + (!is_ship(type) && unit_type_field(type, UNIT_TYPE_ATTACK) > 1));
            break;
        case STACK_ATTACK_STRENGTH:
            if (is_water(data_byte((uint16_t)(record + UNIT_X)), data_byte((uint16_t)(record + UNIT_Y))) == is_ship(type))
                total = (int16_t)(total + call_far_function(unit_combat_strength, 2, (uint16_t)unit, 1));
            break;
        case STACK_ARTILLERY:
            total = (int16_t)(total + (type == ARTILLERY));
            break;
        case STACK_CARGO_HOLDS:
            if (is_ship(type))
                total = (int16_t)(total + unit_type_field(type, UNIT_TYPE_CARGO));
            break;
        case STACK_LARGEST_HOLDS:
            if (is_ship(type) && !(data_byte((uint16_t)(record + UNIT_STATUS)) & UNIT_STATUS_DAMAGED) &&
                unit_type_field(type, UNIT_TYPE_CARGO) > total)
                total = unit_type_field(type, UNIT_TYPE_CARGO);
            break;
        }
    }
    AX = (uint16_t)total;
}

/* The goods in a hold of the unit (enum Cargo), or -1 for a hold not in use. */
LIFTED_FAR(unit_cargo_type) /* int (int unit, int hold) */
{
    uint16_t record = unit_record((int16_t)arg_far(0));
    int16_t hold = (int16_t)arg_far(1);
    if (data_byte((uint16_t)(record + UNIT_CARGO_COUNT)) <= hold) {
        AX = 0xffff;
        return;
    }
    uint8_t types = data_byte((uint16_t)(record + UNIT_CARGO_TYPES + (hold >> 1)));
    AX = hold & 1 ? types >> 4 : types & 0x0f;
}

LIFTED_FAR(unit_set_cargo_type) /* int (int unit, int hold, int cargo) */
{
    uint16_t record = unit_record((int16_t)arg_far(0));
    int16_t hold = (int16_t)arg_far(1);
    uint16_t types = (uint16_t)(record + UNIT_CARGO_TYPES + (hold >> 1)), kept = 0xf0;
    if (hold & 1) {
        kept = 0x0f;
        set_arg_far(2, (uint16_t)(arg_far(2) << 4));    /* in place, as the original */
    }
    AX = (uint16_t)((data_byte(types) & kept) | arg_far(2));
    set_data_byte(types, (uint8_t)AX);
}

LIFTED_FAR(unit_cargo_amount) /* int (int unit, int hold) */
{
    AX = data_byte((uint16_t)(unit_record((int16_t)arg_far(0)) + UNIT_CARGO_AMOUNTS + arg_far(1)));
}

LIFTED_FAR(unit_set_cargo_amount) /* void (int unit, int hold, int amount) */
{
    set_data_byte((uint16_t)(unit_record((int16_t)arg_far(0)) + UNIT_CARGO_AMOUNTS + arg_far(1)), (uint8_t)arg_far(2));
    return_nothing();
}

static int cargo_type_of(uint16_t record, int hold)
{
    uint8_t types = data_byte((uint16_t)(record + UNIT_CARGO_TYPES + (hold >> 1)));
    return hold & 1 ? types >> 4 : types & 0x0f;
}

static void set_cargo_type_of(uint16_t record, int hold, int cargo)
{
    uint16_t types = (uint16_t)(record + UNIT_CARGO_TYPES + (hold >> 1));
    set_data_byte(types, (uint8_t)(hold & 1 ? (data_byte(types) & 0x0f) | (cargo << 4) : (data_byte(types) & 0xf0) | cargo));
}

/* Loads goods into the unit: first filling the holds that have the same goods (up to 100), then
 * one more hold if the unit type has one free. The amount argument is left at what did not go in
 * a hold already in use. Returns the holds in use before a new one (nothing when all went in). */
LIFTED_FAR(unit_load_cargo) /* int (int unit, int cargo, int amount) */
{
    uint16_t record = unit_record((int16_t)arg_far(0));
    int cargo = (int16_t)arg_far(1);
    int16_t remaining = (int16_t)arg_far(2);
    int holds = data_byte((uint16_t)(record + UNIT_CARGO_COUNT));
    for (int hold = 0; hold < holds; hold++) {
        if (cargo_type_of(record, hold) != cargo)
            continue;
        uint16_t amount = (uint16_t)(record + UNIT_CARGO_AMOUNTS + hold);
        int16_t room = (int16_t)(100 - data_byte(amount));
        if (room == 0)
            continue;
        int16_t taken = room > remaining ? remaining : room;
        set_data_byte(amount, (uint8_t)(data_byte(amount) + taken));
        remaining = (int16_t)(remaining - taken);
    }
    set_arg_far(2, (uint16_t)remaining);
    if (remaining == 0) {
        return_nothing();       /* the original returns an uninitialized variable */
        return;
    }
    int type = data_byte((uint16_t)(record + UNIT_TYPE));
    if (unit_type_field(type, UNIT_TYPE_CARGO) > holds) {
        set_cargo_type_of(record, holds, cargo);
        set_data_byte((uint16_t)(record + UNIT_CARGO_AMOUNTS + holds), (uint8_t)remaining);
        set_data_byte((uint16_t)(record + UNIT_CARGO_COUNT), (uint8_t)(holds + 1));
    }
    AX = (uint16_t)holds;
}

/* Empties a hold, moving the later holds down; the amount goes to HOLD_AMOUNT. Returns the
 * goods, or -1 for a hold not in use. */
LIFTED_FAR(unit_unload_hold) /* int (int unit, int hold) */
{
    uint16_t record = unit_record((int16_t)arg_far(0));
    int16_t hold = (int16_t)arg_far(1);
    int holds = data_byte((uint16_t)(record + UNIT_CARGO_COUNT));
    if (holds <= hold) {
        AX = 0xffff;
        return;
    }
    int cargo = cargo_type_of(record, hold);
    set_data_word(HOLD_AMOUNT, data_byte((uint16_t)(record + UNIT_CARGO_AMOUNTS + hold)));
    for (int16_t i = hold; i < holds - 1; i++) {
        set_cargo_type_of(record, i, cargo_type_of(record, i + 1));
        set_data_byte((uint16_t)(record + UNIT_CARGO_AMOUNTS + i), data_byte((uint16_t)(record + UNIT_CARGO_AMOUNTS + i + 1)));
    }
    set_data_byte((uint16_t)(record + UNIT_CARGO_COUNT), (uint8_t)(holds - 1));
    AX = (uint16_t)cargo;
}

/* How much of the goods the unit can still take: 100 per free hold; when none is free, what
 * its holds of those goods lack. Returns the holds with room (*room_amount gets the amount). */
LIFTED_FAR(unit_cargo_room) /* int (int unit, int cargo, int *room_amount) */
{
    uint16_t record = unit_record((int16_t)arg_far(0));
    int cargo = (int16_t)arg_far(1);
    uint16_t room_amount = arg_far(2);
    int holds = data_byte((uint16_t)(record + UNIT_CARGO_COUNT));
    int16_t free_holds = (int16_t)(unit_type_field(data_byte((uint16_t)(record + UNIT_TYPE)), UNIT_TYPE_CARGO) - holds);
    set_data_word(room_amount, (uint16_t)(free_holds * 100));
    if (free_holds == 0)
        for (int hold = 0; hold < holds; hold++) {
            int amount = data_byte((uint16_t)(record + UNIT_CARGO_AMOUNTS + hold));
            if (cargo_type_of(record, hold) == cargo && amount < 100) {
                free_holds++;
                set_data_word(room_amount, (uint16_t)(data_word(room_amount) + 100 - amount));
            }
        }
    AX = (uint16_t)free_holds;
}

/* The first hold with the goods, or -1; its amount goes to HOLD_AMOUNT. */
LIFTED_FAR(unit_find_cargo) /* int (int unit, int cargo) */
{
    uint16_t record = unit_record((int16_t)arg_far(0));
    int cargo = (int16_t)arg_far(1);
    int holds = data_byte((uint16_t)(record + UNIT_CARGO_COUNT));
    int16_t found = -1;
    for (int hold = 0; hold < holds && found < 0; hold++)
        if (cargo_type_of(record, hold) == cargo)
            found = (int16_t)hold;
    if (found >= 0)
        set_data_word(HOLD_AMOUNT, data_byte((uint16_t)(record + UNIT_CARGO_AMOUNTS + found)));
    AX = (uint16_t)found;
}

static void move_unit(int16_t unit, uint16_t x, uint16_t y)
{
    AX = (uint16_t)unit;
    call_far_function(unit_take_off_tile, 0);
    AX = (uint16_t)unit;
    DX = x;
    BX = y;
    call_far_function(unit_put_on_tile, 0);
}

/* Moves the unit to the tile (first in its list). */
LIFTED_FAR(unit_move_to) /* void (int unit, int x, int y) */
{
    move_unit((int16_t)arg_far(0), arg_far(1), arg_far(2));
    return_nothing();
}

/* Makes the unit the first of its tile's list. */
LIFTED_FAR(unit_bring_to_front) /* void (int unit) */
{
    int16_t unit = (int16_t)arg_far(0);
    uint16_t record = unit_record(unit);
    move_unit(unit, data_byte((uint16_t)(record + UNIT_X)), data_byte((uint16_t)(record + UNIT_Y)));
    return_nothing();
}

/* Moves all the units on the unit's tile to another tile. */
LIFTED_FAR(unit_stack_move_to) /* void (int unit, int x, int y) */
{
    for (int16_t unit = first_on_tile((int16_t)arg_far(0)); unit >= 0;) {
        int16_t next = next_on_tile(unit);
        move_unit(unit, arg_far(1), arg_far(2));
        unit = next;
    }
    return_nothing();
}

/* The high 4 bits of UNIT_NATION: a bit per European nation that has seen the unit. */
static void add_seen_by(int16_t unit, uint8_t bits)
{
    uint16_t field = (uint16_t)(unit_record(unit) + UNIT_NATION);
    set_data_byte(field, (uint8_t)(data_byte(field) | bits));
}

static uint8_t seen_by_bit(uint16_t nation) { return (uint8_t)(0x10u << (nation & 31)); }

LIFTED_FAR(unit_set_seen_by) /* void (int unit, int nation) */
{
    int16_t unit = (int16_t)arg_far(0);
    if (unit >= 0)
        add_seen_by(unit, seen_by_bit(arg_far(1)));
    return_nothing();
}

LIFTED_FAR(unit_clear_seen_by) /* void (int unit) */
{
    int16_t unit = (int16_t)arg_far(0);
    if (unit >= 0) {
        uint16_t field = (uint16_t)(unit_record(unit) + UNIT_NATION);
        set_data_byte(field, data_byte(field) & 0x0f);
    }
    return_nothing();
}

LIFTED_FAR(unit_stack_set_seen_by) /* void (int unit, int nation) */
{
    for (int16_t unit = first_on_tile((int16_t)arg_far(0)); unit >= 0; unit = next_on_tile(unit))
        add_seen_by(unit, seen_by_bit(arg_far(1)));
    return_nothing();
}

LIFTED_FAR(unit_stack_clear_seen_by) /* void (int unit) */
{
    for (int16_t unit = first_on_tile((int16_t)arg_far(0)); unit >= 0; unit = next_on_tile(unit)) {
        uint16_t field = (uint16_t)(unit_record(unit) + UNIT_NATION);
        set_data_byte(field, data_byte(field) & 0x0f);
    }
    return_nothing();
}

/* Adds "seen by" bits to the unit and the units after it on its tile. */
LIFTED_FAR(unit_stack_add_seen_by) /* void (int unit, int bits) */
{
    for (int16_t unit = (int16_t)arg_far(0); unit >= 0; unit = next_on_tile(unit))
        add_seen_by(unit, (uint8_t)arg_far(1));
    return_nothing();
}

LIFTED_FAR(unit_stack_has_ship) /* int (int unit) */
{
    int found = 0;
    for (int16_t unit = first_on_tile((int16_t)arg_far(0)); unit >= 0 && !found; unit = next_on_tile(unit))
        found = is_ship(data_byte((uint16_t)(unit_record(unit) + UNIT_TYPE)));
    AX = (uint16_t)found;
}

/* Marks the unit's stack as seen by each European nation with units or a colony next to it. */
LIFTED_FAR(unit_stack_mark_seen_by_neighbours) /* void (int unit) */
{
    int16_t unit = (int16_t)arg_far(0);
    uint16_t record = unit_record(unit);
    for (uint16_t nation = 0; nation < EUROPEAN_NATION_COUNT; nation++)
        if (call_far_function(map_nation_adjacent, 3, data_byte((uint16_t)(record + UNIT_X)),
                              data_byte((uint16_t)(record + UNIT_Y)), nation))
            call_far_function(unit_stack_set_seen_by, 2, (uint16_t)unit, nation);
    return_nothing();
}

/* Whether the unit can still move this turn: on the map, the playing nation's, not sentried or
 * fortified, not damaged (artillery excepted), with movement points left. */
LIFTED_FAR(unit_can_move) /* int (int unit in AX) */
{
    int16_t unit = (int16_t)AX;
    int can = 0;
    if (unit >= 0 && unit < (int16_t)data_word(UNIT_COUNT)) {
        uint16_t record = unit_record(unit);
        int16_t x = data_byte((uint16_t)(record + UNIT_X)), y = data_byte((uint16_t)(record + UNIT_Y));
        uint8_t orders = data_byte((uint16_t)(record + UNIT_ORDERS));
        if (is_inner_tile(x, y) && (data_byte((uint16_t)(record + UNIT_NATION)) & 0x0f) == data_byte(PLAYING_NATION) &&
            orders != ORDERS_SENTRY && orders != ORDERS_FORTIFIED &&
            (!(data_byte((uint16_t)(record + UNIT_STATUS)) & UNIT_STATUS_DAMAGED) ||
             data_byte((uint16_t)(record + UNIT_TYPE)) == ARTILLERY)) {
            uint8_t points = (uint8_t)call_far_function(unit_movement_points, 1, (uint16_t)unit);
            can = data_byte((uint16_t)(record + UNIT_MOVES_USED)) < points;
        }
    }
    AX = (uint16_t)can;
}
