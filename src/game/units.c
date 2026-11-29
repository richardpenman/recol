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
    static const uint8_t cleared[] = {UNIT_STATUS, UNIT_ORDERS, UNIT_CARGO_COUNT, UNIT_WORK_TURNS,
                                      UNIT_CARGO_AMOUNTS, UNIT_CARGO_AMOUNTS + 1};
    for (unsigned i = 0; i < sizeof cleared; i++)
        set_data_byte((uint16_t)(record + cleared[i]), 0);
    set_data_byte((uint16_t)(record + UNIT_UNKNOWN_12), 0xff);
    if (nation >= EUROPEAN_NATION_COUNT)
        set_data_word((uint16_t)(record + UNIT_UNKNOWN_12), data_word(TURN));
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

/* ---- more on the tile's lists ---- */

static uint8_t unit_byte(int16_t unit, uint16_t field) { return data_byte((uint16_t)(unit_record(unit) + field)); }
static int unit_type_of(int16_t unit) { return unit_byte(unit, UNIT_TYPE); }
static int unit_nation_of(int16_t unit) { return unit_byte(unit, UNIT_NATION) & 0x0f; }
static int carries_cargo(int16_t unit) { return unit_type_field(unit_type_of(unit), UNIT_TYPE_CARGO) != 0; }

/* A European unit in Europe: at x = EUROPE_POSITION + nation (compared as bytes). */
static int in_europe(int16_t unit)
{
    return (uint8_t)(unit_nation_of(unit) - unit_byte(unit, UNIT_X)) == (uint8_t)-EUROPE_POSITION;
}

static void move_unit_to(int16_t unit, int16_t x, int16_t y)
{
    call_far_function(unit_move_to, 3, (uint16_t)unit, (uint16_t)x, (uint16_t)y);
}

static int16_t stack_at(int16_t x, int16_t y)
{
    AX = (uint16_t)x;
    DX = (uint16_t)y;
    return (int16_t)call_far_function(unit_stack_at, 0);
}

/* The n-th unit (from 0) of the unit's tile that carries no cargo, or -1. */
LIFTED_FAR(unit_nth_non_carrier_on_tile) /* int (int unit in AX, int n in DX) */
{
    int16_t n = (int16_t)DX, index = -1, found = -1;
    for (int16_t unit = first_on_tile((int16_t)AX); unit >= 0 && found < 0; unit = next_on_tile(unit))
        if (!carries_cargo(unit) && ++index == n)
            found = unit;
    AX = (uint16_t)found;
}

/* The units of a type on the unit's tile. */
LIFTED_FAR(unit_stack_count_type) /* int (int unit, int type) */
{
    int16_t count = 0;
    for (int16_t unit = first_on_tile((int16_t)arg_far(0)); unit >= 0; unit = next_on_tile(unit))
        if (unit_type_of(unit) == (uint8_t)arg_far(1))
            count++;
    AX = (uint16_t)count;
}

/* Moves the unit to the end of its tile's list. */
LIFTED_FAR(unit_move_to_bottom_of_stack) /* void (int unit) */
{
    int16_t unit = (int16_t)arg_far(0);
    uint16_t record = unit_record(unit);
    return_nothing();
    if ((int16_t)data_word((uint16_t)(record + UNIT_NEXT_ON_TILE)) < 0)
        return;     /* the last already */
    uint8_t x = data_byte((uint16_t)(record + UNIT_X)), y = data_byte((uint16_t)(record + UNIT_Y));
    int16_t other = first_on_tile(unit);
    if (other == unit)
        other = next_on_tile(unit);
    AX = (uint16_t)unit;
    call_far_function(unit_take_off_tile, 0);
    AX = (uint16_t)other;
    int16_t last = (int16_t)call_far_function(unit_last_on_tile, 0);
    set_data_word((uint16_t)(unit_record(last) + UNIT_NEXT_ON_TILE), (uint16_t)unit);
    set_data_word((uint16_t)(record + UNIT_PREVIOUS_ON_TILE), (uint16_t)last);
    set_data_word((uint16_t)(record + UNIT_NEXT_ON_TILE), 0xffff);
    set_data_byte((uint16_t)(record + UNIT_X), x);
    set_data_byte((uint16_t)(record + UNIT_Y), y);
}

/* Swaps two units of a tile in its list. The arguments are swapped in place first if the second
 * comes before the first (the caller sees it). Two units next to each other are swapped without
 * updating their neighbours' links, as the original does. */
LIFTED_FAR(unit_stack_swap) /* void (int unit, int other) */
{
    return_nothing();
    for (int16_t unit = (int16_t)arg_far(1); unit >= 0; unit = next_on_tile(unit))
        if ((int16_t)arg_far(0) == unit) {
            uint16_t kept = arg_far(0);
            set_arg_far(0, arg_far(1));
            set_arg_far(1, kept);
            unit = -1;
        }
    int16_t first = (int16_t)arg_far(0), second = (int16_t)arg_far(1);
    uint16_t a = unit_record(first), b = unit_record(second);
    if ((int16_t)data_word((uint16_t)(a + UNIT_NEXT_ON_TILE)) == second) {
        set_data_word((uint16_t)(a + UNIT_NEXT_ON_TILE), data_word((uint16_t)(b + UNIT_NEXT_ON_TILE)));
        set_data_word((uint16_t)(b + UNIT_PREVIOUS_ON_TILE), data_word((uint16_t)(a + UNIT_PREVIOUS_ON_TILE)));
        set_data_word((uint16_t)(b + UNIT_NEXT_ON_TILE), (uint16_t)first);
        set_data_word((uint16_t)(a + UNIT_PREVIOUS_ON_TILE), (uint16_t)second);
        return;
    }
    for (uint16_t link = UNIT_PREVIOUS_ON_TILE; link <= UNIT_NEXT_ON_TILE; link += 2) {
        uint16_t kept = data_word((uint16_t)(a + link));
        set_data_word((uint16_t)(a + link), data_word((uint16_t)(b + link)));
        set_data_word((uint16_t)(b + link), kept);
    }
}

/* Sorts the units of the unit's tile: they are put aside (ASIDE_SORTING) in the order carriers,
 * treasure, then by the holds they take on a ship from 6 down to 1 (with `military`, scouts and
 * dragoons count 2, artillery 3), and put back on the tile, each on top: the units left on the
 * tile come last. The first argument is left as the tile's first unit. */
LIFTED_FAR(unit_stack_sort) /* void (int unit, int military) */
{
    int16_t unit = (int16_t)arg_far(0), last = -1;
    return_nothing();
    if (unit < 0)
        return;
    int16_t x = unit_byte(unit, UNIT_X), y = unit_byte(unit, UNIT_Y);
    for (int16_t each = first_on_tile(unit), next; each >= 0; each = next) {
        next = next_on_tile(each);
        if (carries_cargo(each)) {
            last = each;
            move_unit_to(each, ASIDE_SORTING, ASIDE_SORTING);
        }
    }
    int16_t first = stack_at(x, y);
    set_arg_far(0, (uint16_t)first);
    for (int16_t each = first, next; each >= 0; each = next) {
        next = next_on_tile(each);
        if (unit_type_of(each) == TREASURE) {
            last = each;
            move_unit_to(each, ASIDE_SORTING, ASIDE_SORTING);
        }
    }
    for (int rank = 6; rank >= 1; rank--) {
        first = stack_at(x, y);
        set_arg_far(0, (uint16_t)first);
        for (int16_t each = first, next; each >= 0; each = next) {
            next = next_on_tile(each);
            int type = unit_type_of(each);
            int key = unit_type_field(type, UNIT_TYPE_TRANSPORT_SIZE);
            if (arg_far(1)) {
                if (type == SCOUT || type == DRAGOON || type == CONTINENTAL_CAVALRY)
                    key = 2;
                if (type == ARTILLERY)
                    key = 3;
            }
            if (key == rank) {
                last = each;
                move_unit_to(each, ASIDE_SORTING, ASIDE_SORTING);
            }
        }
    }
    if (last < 0)
        return;
    first = first_on_tile(last);
    if (first < 0)
        return;
    set_arg_far(0, (uint16_t)first);
    for (int16_t each = first, next; each >= 0; each = next) {
        next = next_on_tile(each);
        move_unit_to(each, x, y);
    }
}

/* unit_stack_sort, then the tile's first unit. */
LIFTED_FAR(unit_stack_sort_first) /* int (int unit in AX) */
{
    int16_t unit = (int16_t)AX;
    call_far_function(unit_stack_sort, 2, (uint16_t)unit, 0);
    AX = (uint16_t)first_on_tile(unit);
}

/* Makes the unit the selected one: first on its tile, the map around it revealed and drawn. */
LIFTED_FAR(unit_select) /* void (int unit) */
{
    int16_t unit = (int16_t)arg_far(0);
    if (unit >= 0) {
        int16_t x = unit_byte(unit, UNIT_X), y = unit_byte(unit, UNIT_Y);
        move_unit_to(unit, x, y);
        AX = (uint16_t)unit;
        call_far_function(unit_reveal_surroundings, 0);
        if (!call_far_function(map_view_redraw_area, 5, (uint16_t)x, (uint16_t)y, (uint16_t)x, (uint16_t)y, 0))
            call_far_function(map_view_draw_area, 5, (uint16_t)(x - 3), (uint16_t)(y - 3), 7, 7, 1);
    }
    set_data_word(HEADER_UNIT_INDEX, (uint16_t)unit);
}

/* Changes the low 4 bits of a byte of the unit's record (as the original does: AL is left with
 * the bits changed). */
static void set_low_nibble(int16_t unit, uint16_t field, uint16_t value)
{
    uint16_t address = (uint16_t)(unit_record(unit) + field);
    uint8_t changed = (uint8_t)((data_byte(address) ^ value) & 0x0f);
    set_data_byte(address, data_byte(address) ^ changed);
    AX = (uint16_t)((AX & 0xff00) | changed);
}

/* Sets the unit's nation (the "seen by" bits are kept). */
LIFTED_FAR(unit_set_nation) /* void (int unit, int nation) */
{
    set_low_nibble((int16_t)arg_far(0), UNIT_NATION, arg_far(1));
}

/* The land region of the unit's tile, or -1. */
LIFTED_FAR(unit_land_region) /* int (int unit) */
{
    int16_t unit = (int16_t)arg_far(0);
    AX = call_far_function(map_land_region, 2, unit_byte(unit, UNIT_X), unit_byte(unit, UNIT_Y));
}

/* Deletes the units on the unit's tile. */
LIFTED_FAR(unit_stack_delete) /* void (int unit) */
{
    return_nothing();
    for (int16_t unit = first_on_tile((int16_t)arg_far(0)), next; unit >= 0; unit = next) {
        next = next_on_tile(unit);
        call_far_function(unit_delete, 1, (uint16_t)unit);
        if (unit < next)
            next--;     /* the later units moved down a place */
    }
}

/* A ship's trade route (UNIT_SPECIALTY's low 4 bits) and the next stop on it (the high 4). */
LIFTED_FAR(unit_trade_route) /* int (int unit) */
{
    AX = unit_byte((int16_t)arg_far(0), UNIT_SPECIALTY) & 0x0f;
}

LIFTED_FAR(unit_set_trade_route) /* void (int unit, int route) */
{
    set_low_nibble((int16_t)arg_far(0), UNIT_SPECIALTY, arg_far(1));
}

LIFTED_FAR(unit_trade_route_stop) /* int (int unit) */
{
    AX = (uint16_t)(int16_t)((int8_t)unit_byte((int16_t)arg_far(0), UNIT_SPECIALTY) >> 4);
}

LIFTED_FAR(unit_set_trade_route_stop) /* void (int unit, int stop) */
{
    uint16_t address = (uint16_t)(unit_record((int16_t)arg_far(0)) + UNIT_SPECIALTY);
    uint8_t value = (uint8_t)((data_byte(address) & 0x0f) | (uint8_t)(arg_far(1) << 4));
    set_data_byte(address, value);
    AX = (uint16_t)((AX & 0xff00) | value);
}

/* Scouts, dragoons and the natives' mounted units. */
LIFTED_FAR(unit_is_mounted) /* int (int unit) */
{
    int type = unit_type_of((int16_t)arg_far(0));
    AX = type == DRAGOON || type == SCOUT || type == MOUNTED_BRAVE || type == MOUNTED_WARRIOR;
}

/* Soldiers, dragoons, artillery and the natives' armed units. */
LIFTED_FAR(unit_is_armed) /* int (int unit) */
{
    int type = unit_type_of((int16_t)arg_far(0));
    AX = type == SOLDIER || type == DRAGOON || type == ARTILLERY || type == ARMED_BRAVE || type == MOUNTED_WARRIOR;
}

/* Gives orders to all the units on the unit's tile. */
LIFTED_FAR(unit_stack_set_orders) /* void (int unit, int orders) */
{
    return_nothing();
    for (int16_t unit = first_on_tile((int16_t)arg_far(0)); unit >= 0; unit = next_on_tile(unit))
        set_data_byte((uint16_t)(unit_record(unit) + UNIT_ORDERS), (uint8_t)arg_far(1));
}

/* Lifts a ship off the map with its passengers (ship_lift_with_passengers); other units go
 * aside alone. */
LIFTED_FAR(unit_lift_from_map) /* void (int unit) */
{
    int16_t unit = (int16_t)arg_far(0);
    return_nothing();
    if (unit < 0)
        return;
    if (is_ship(unit_type_of(unit)))
        call_far_function(ship_lift_with_passengers, 1, (uint16_t)unit);
    else
        move_unit_to(unit, ASIDE_LIFTED, ASIDE_LIFTED);
}

/* Lifts the ships of the unit's tile with their passengers (ship_lift_with_passengers), one at
 * a time, then puts the last ship lifted (and the units aside with it) back on the tile. Returns
 * the first unit left on the tile. */
LIFTED_FAR(unit_stack_lift_ships) /* int (int unit) */
{
    int16_t unit = (int16_t)arg_far(0), ship = -1;
    call_far_function(unit_stack_sort, 2, (uint16_t)unit, 0);
    int16_t first = first_on_tile(unit);
    int16_t x = unit_byte(first, UNIT_X), y = unit_byte(first, UNIT_Y);
    int lifted;
    do {
        lifted = 0;
        for (int16_t each = stack_at(x, y); each >= 0 && !lifted;) {
            if (is_ship(unit_type_of(each))) {
                ship = each;
                call_far_function(ship_lift_with_passengers, 1, (uint16_t)each);
                lifted = 1;
            }
            each = next_on_tile(each);
        }
    } while (lifted);
    int16_t left = stack_at(x, y);
    call_far_function(unit_stack_move_to, 3, (uint16_t)ship, (uint16_t)x, (uint16_t)y);
    AX = (uint16_t)left;
}

/* Lifts a ship off the map (ASIDE_LIFTED) with the units of its tile that go aboard: those
 * sentried, on water, or off the map but not in Europe, while there is room (its free holds;
 * none for a ship on a trade route, outside Europe and settlements, unless the other ships of its
 * tile can lift something). They are sentried. Does not nest; returns SHIP_LIFT_ACTIVE as it was. */
LIFTED_FAR(ship_lift_with_passengers) /* int (int ship) */
{
    int16_t ship = (int16_t)arg_far(0), room = 0;
    uint16_t was_lifting = data_word(SHIP_LIFT_ACTIVE);
    int has_room = 1;
    set_data_word(SHIP_LIFT_ACTIVE, 1);
    if (!was_lifting) {
        call_far_function(unit_stack_sort, 2, (uint16_t)ship, 0);
        if (unit_byte(ship, UNIT_ORDERS) == ORDERS_TRADE_ROUTE) {
            has_room = 0;
            int16_t x = unit_byte(ship, UNIT_X), y = unit_byte(ship, UNIT_Y);
            if (!in_europe(ship) && (int16_t)call_far_function(map_settlement_nation, 2, (uint16_t)x, (uint16_t)y) < 0) {
                move_unit_to(ship, ASIDE_SEARCHING, ASIDE_SEARCHING);
                int16_t other = stack_at(x, y);
                int16_t left = (int16_t)call_far_function(unit_stack_lift_ships, 1, (uint16_t)other);
                move_unit_to(ship, x, y);
                if (left >= 0)
                    has_room = 1;
            }
        }
    }
    if (has_room)
        room = (int16_t)(unit_type_field(unit_type_of(ship), UNIT_TYPE_CARGO) - unit_byte(ship, UNIT_CARGO_COUNT));
    int16_t unit = first_on_tile(ship);
    if (unit == ship)
        unit = next_on_tile(ship);
    move_unit_to(ship, ASIDE_LIFTED, ASIDE_LIFTED);
    for (int16_t next; unit >= 0; unit = next) {
        next = next_on_tile(unit);
        uint8_t orders = unit_byte(unit, UNIT_ORDERS);
        int boards = orders == ORDERS_SENTRY, check_water = !boards;
        if (!boards && (int8_t)unit_byte(unit, UNIT_X) < 0) {
            check_water = 0;
            boards = !in_europe(unit);
        }
        if (check_water && call_far_function(map_is_water, 2, unit_byte(unit, UNIT_X), unit_byte(unit, UNIT_Y)))
            boards = 1;
        int16_t size = unit_type_field(unit_type_of(unit), UNIT_TYPE_TRANSPORT_SIZE);
        if (size <= room && boards) {
            room = (int16_t)(room - size);
            set_data_byte((uint16_t)(unit_record(unit) + UNIT_ORDERS), ORDERS_SENTRY);
            move_unit_to(unit, ASIDE_LIFTED, ASIDE_LIFTED);
        }
    }
    set_data_word(SHIP_LIFT_ACTIVE, was_lifting);
    AX = was_lifting;
}

static int not_damaged(int16_t unit)
{
    return !(unit_byte(unit, UNIT_STATUS) & UNIT_STATUS_DAMAGED) || unit_type_of(unit) == ARTILLERY;
}

static int has_moves(int16_t unit)
{
    uint8_t points = (uint8_t)call_far_function(unit_movement_points, 1, (uint16_t)unit);
    return unit_byte(unit, UNIT_MOVES_USED) < points;
}

/* Whether the unit can move this turn: on the map, the playing nation's, not damaged
 * (artillery excepted), with movement points left (its orders do not matter). */
LIFTED_FAR(unit_has_moves_left) /* int (int unit in AX) */
{
    int16_t unit = (int16_t)AX;
    int has = 0;
    if (unit >= 0 && unit < (int16_t)data_word(UNIT_COUNT) && (int8_t)unit_byte(unit, UNIT_X) >= 0 &&
        unit_nation_of(unit) == data_byte(PLAYING_NATION) && not_damaged(unit))
        has = has_moves(unit);
    AX = (uint16_t)has;
}

/* Whether the unit waits for the player's orders: the playing nation's, on the map (or in
 * Europe on a trade route), not sentried or fortified, not damaged (artillery excepted), with
 * movement points left. */
LIFTED_FAR(unit_wants_orders) /* int (int unit in AX) */
{
    int16_t unit = (int16_t)AX;
    int wants = 0;
    if (unit >= 0 && unit < (int16_t)data_word(UNIT_COUNT)) {
        uint8_t orders = unit_byte(unit, UNIT_ORDERS);
        int placed = call_far_function(map_is_inner_tile, 2, unit_byte(unit, UNIT_X), unit_byte(unit, UNIT_Y)) ||
                     (orders == ORDERS_TRADE_ROUTE && in_europe(unit));
        if (placed && unit_nation_of(unit) == data_byte(PLAYING_NATION) && orders != ORDERS_SENTRY &&
            orders != ORDERS_FORTIFIED && not_damaged(unit))
            wants = has_moves(unit);
    }
    AX = (uint16_t)wants;
}

/* The next unit after the given one (round the table) that wants orders, or -1. */
LIFTED_FAR(unit_find_next_wanting_orders) /* int (int unit in AX) */
{
    int16_t count = (int16_t)data_word(UNIT_COUNT), unit = (int16_t)AX, last;
    if (count > unit && unit >= 0) {
        last = unit;
    } else {
        if (count == 0) {
            AX = 0xffff;
            return;
        }
        unit = -1;
        last = (int16_t)(count - 1);
    }
    int wants;
    do {
        if (++unit >= (int16_t)data_word(UNIT_COUNT))
            unit = 0;
        AX = (uint16_t)unit;
        wants = call_far_function(unit_wants_orders, 0);
    } while (!wants && last != unit);
    AX = wants ? (uint16_t)unit : 0xffff;
}

/* The unit of the nation nearest to the tile (the last of the nearest), other than `except`, or
 * -1; the distance is left at NEAREST_UNIT_DISTANCE (9999: none). */
LIFTED_FAR(unit_find_nearest_of_nation) /* int (int nation, int except, int x, int y) */
{
    int16_t nearest = -1, distance = 9999;
    for (int16_t unit = 0; unit < (int16_t)data_word(UNIT_COUNT); unit++) {
        if (unit_nation_of(unit) != (uint8_t)arg_far(0) || (int16_t)arg_far(1) == unit)
            continue;
        int16_t d = (int16_t)call_far_function(map_distance, 2, (uint16_t)(arg_far(2) - unit_byte(unit, UNIT_X)),
                                               (uint16_t)(arg_far(3) - unit_byte(unit, UNIT_Y)));
        if (d <= distance) {
            nearest = unit;
            distance = d;
        }
    }
    set_data_word(NEAREST_UNIT_DISTANCE, (uint16_t)distance);
    AX = (uint16_t)nearest;
}

/* ---- the units around a tile ---- */

/* Whether a unit of another nation than `nation` is next to the tile; the first nation found is
 * left at ADJACENT_FOREIGN_NATION (-1: none). */
LIFTED_FAR(map_find_adjacent_foreign_unit) /* int (int x, int y, int nation) */
{
    set_data_word(ADJACENT_FOREIGN_NATION, 0xffff);
    for (int direction = 0; direction < DIRECTION_COUNT && (int16_t)data_word(ADJACENT_FOREIGN_NATION) < 0;
         direction++) {
        int16_t nation = (int16_t)call_far_function(
            map_unit_nation, 2, (uint16_t)((int8_t)data_byte((uint16_t)(DIRECTION_DX + direction)) + arg_far(0)),
            (uint16_t)((int8_t)data_byte((uint16_t)(DIRECTION_DY + direction)) + arg_far(1)));
        if (nation >= 0 && (int16_t)arg_far(2) != nation)
            set_data_word(ADJACENT_FOREIGN_NATION, (uint16_t)nation);
    }
    AX = (int16_t)data_word(ADJACENT_FOREIGN_NATION) >= 0;
}

/* The same for units and settlements, on the tile's element (land or water); a settlement's
 * nation wins over the units'. */
LIFTED_FAR(map_find_adjacent_foreign_occupant) /* int (int x, int y, int nation) */
{
    set_data_word(ADJACENT_FOREIGN_NATION, 0xffff);
    uint16_t water = call_far_function(map_is_water, 2, arg_far(0), arg_far(1));
    for (int direction = 0; direction < DIRECTION_COUNT && (int16_t)data_word(ADJACENT_FOREIGN_NATION) < 0;
         direction++) {
        uint16_t x = (uint16_t)((int8_t)data_byte((uint16_t)(DIRECTION_DX + direction)) + arg_far(0));
        uint16_t y = (uint16_t)((int8_t)data_byte((uint16_t)(DIRECTION_DY + direction)) + arg_far(1));
        int16_t nation = (int16_t)call_far_function(map_unit_nation, 2, x, y);
        if (nation >= 0 && nation != (int16_t)arg_far(2) && call_far_function(map_is_water, 2, x, y) == water)
            set_data_word(ADJACENT_FOREIGN_NATION, (uint16_t)nation);
        nation = (int16_t)call_far_function(map_settlement_nation, 2, x, y);
        if (nation >= 0 && nation != (int16_t)arg_far(2) && call_far_function(map_is_water, 2, x, y) == water)
            set_data_word(ADJACENT_FOREIGN_NATION, (uint16_t)nation);
    }
    AX = (int16_t)data_word(ADJACENT_FOREIGN_NATION) >= 0;
}

/* Whether another nation than `nation` is next to the tile (map_find_adjacent_foreign_occupant),
 * a tile without a settlement. */
LIFTED_FAR(map_open_tile_near_foreigners) /* int (int x, int y, int nation) */
{
    int16_t found = 0;
    if ((int16_t)call_far_function(map_settlement_nation, 2, arg_far(0), arg_far(1)) < 0)
        found = (int16_t)call_far_function(map_find_adjacent_foreign_occupant, 3, arg_far(0), arg_far(1), arg_far(2));
    AX = (uint16_t)found;
}

/* Whether another nation's settlement or units are next to the tile, on the same element as the
 * tile (any element next to a settlement: a settlement's tile counts as both; the element of a
 * neighbouring settlement is remembered for the units after it). The nation found is left at
 * ADJACENT_FOREIGN_NATION. */
LIFTED_FAR(map_find_adjacent_foreign_nation) /* int (int x, int y, int nation) */
{
    int16_t water = (int16_t)call_far_function(map_is_water, 2, arg_far(0), arg_far(1));
    int on_settlement = (int16_t)call_far_function(map_settlement_nation, 2, arg_far(0), arg_far(1)) >= 0;
    set_data_word(ADJACENT_FOREIGN_NATION, 0xffff);
    for (int direction = 0; direction < DIRECTION_COUNT && (int16_t)data_word(ADJACENT_FOREIGN_NATION) < 0;
         direction++) {
        uint16_t x = (uint16_t)((int8_t)data_byte((uint16_t)(DIRECTION_DX + direction)) + arg_far(0));
        uint16_t y = (uint16_t)((int8_t)data_byte((uint16_t)(DIRECTION_DY + direction)) + arg_far(1));
        int16_t neighbour_water = on_settlement ? water : (int16_t)call_far_function(map_is_water, 2, x, y);
        int16_t nation = (int16_t)call_far_function(map_settlement_nation, 2, x, y);
        if (nation < 0)
            nation = (int16_t)call_far_function(map_unit_nation, 2, x, y);
        else
            water = neighbour_water;
        if (nation >= 0 && (int16_t)arg_far(2) != nation && neighbour_water == water)
            set_data_word(ADJACENT_FOREIGN_NATION, (uint16_t)nation);
    }
    AX = (int16_t)data_word(ADJACENT_FOREIGN_NATION) >= 0;
}
