/* Units (segment 0427): records of UNIT_SIZE bytes at UNITS in the data segment. The units on
 * the same tile form a list (UNIT_PREVIOUS_ON_TILE, UNIT_NEXT_ON_TILE). These functions take
 * their arguments in registers (AX, DX). */
#include "game.h"
#include "lift.h"
#include "helpers.h"

static uint16_t unit_field_word(int16_t unit, uint16_t field)
{
    return data_word((uint16_t)(UNITS + unit * UNIT_SIZE + field));
}

static int16_t first_on_tile(int16_t unit)
{
    if (unit >= 0)
        for (int16_t previous; (previous = (int16_t)unit_field_word(unit, UNIT_PREVIOUS_ON_TILE)) >= 0;)
            unit = previous;
    return unit;
}

NATIVE_FAR_REGISTERS(AX) int16_t unit_first_on_tile_native(int16_t unit)
{
    return first_on_tile(unit);
}

NATIVE_FAR_REGISTERS(AX) int16_t unit_last_on_tile_native(int16_t unit)
{
    if (unit >= 0)
        for (int16_t next; (next = (int16_t)unit_field_word(unit, UNIT_NEXT_ON_TILE)) >= 0;)
            unit = next;
    return unit;
}

/* The next unit, or -1. */
NATIVE_FAR_REGISTERS(AX) int16_t unit_next_on_tile_native(int16_t unit)
{
    return unit >= 0 ? (int16_t)unit_field_word(unit, UNIT_NEXT_ON_TILE) : unit;
}

/* The first unit on the tile, or -1. */
NATIVE_FAR_REGISTERS(AX, DX) int16_t unit_stack_at_native(int16_t x, int16_t y)
{
    int inner = is_inner_tile(x, y);
    if (inner && unit_nation_at(x, y) < 0)
        return -1;
    int16_t found = -1;
    for (int16_t unit = 0; unit < (int16_t)data_word(UNIT_COUNT) && found < 0; unit++)
        if (data_byte((uint16_t)(UNITS + unit * UNIT_SIZE + UNIT_X)) == (uint8_t)x &&
            data_byte((uint16_t)(UNITS + unit * UNIT_SIZE + UNIT_Y)) == (uint8_t)y)
            found = unit;
    found = first_on_tile(found);
    if (found < 0 && inner) {
        /* the map says there are units, but none is there: "UNITFLAG" in GAME.TXT */
        c_message_set_number(0, x);
        c_message_set_number(1, y);
        uint16_t name = c_nation_adjective(unit_nation_at(x, y));
        c_message_set_table_string(0, name);
        c_message_show(0x1ea, 0x87c, 0);     /* "UNITFLAG" in "GAME" */
    }
    return found;
}

/* The unit's movement points: its type's, and 3 more for ships with Ferdinand Magellan. */
NATIVE_FAR uint8_t unit_movement_points_native(int16_t unit)
{
    uint16_t record = (uint16_t)(UNITS + unit * UNIT_SIZE);
    uint8_t type = data_byte((uint16_t)(record + UNIT_TYPE));
    uint8_t moves = data_byte((uint16_t)(UNIT_TYPES + type * UNIT_TYPE_SIZE + UNIT_TYPE_MOVES));
    uint16_t nation = data_byte((uint16_t)(record + UNIT_NATION)) & 0x0f;
    if (c_nation_has_founding_father(nation, FERDINAND_MAGELLAN) && type >= CARAVEL &&
        type <= MAN_O_WAR)
        moves = (uint8_t)(moves + 3);
    return moves;
}

/* Spends all of the unit's movement points for this turn (the points left in AL). */
NATIVE_FAR uint8_t unit_use_up_moves_native(int16_t unit)
{
    uint8_t moves = c_unit_movement_points(unit);
    set_data_byte((uint16_t)(UNITS + unit * UNIT_SIZE + UNIT_MOVES_USED), moves);
    return moves;
}

/* Takes the unit off its tile: out of the tile's list (the map's flag cleared if it was the
 * only one), its position set to (-1, -1). */
NATIVE_FAR_REGISTERS(AX) void unit_take_off_tile_native(int16_t unit)
{
    uint16_t record = unit_record(unit);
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
        c_map_set_flags(x, y, 1, 0);    /* no more units there */
    set_data_byte((uint16_t)(record + UNIT_X), 0xff);
    set_data_byte((uint16_t)(record + UNIT_Y), 0xff);
}

/* Deletes the unit: the later units move down a place, and the unit indices kept in the units
 * and the header follow. */
NATIVE_FAR void unit_delete_native(int16_t unit)
{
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
    c_unit_take_off_tile(unit);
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
NATIVE_FAR_REGISTERS(AX, DX, BX) void unit_put_on_tile_native(int16_t unit, int16_t x, int16_t y)
{
    int16_t first = c_unit_stack_at(x, y);
    uint16_t record = unit_record(unit);
    set_data_byte((uint16_t)(record + UNIT_X), (uint8_t)x);
    set_data_byte((uint16_t)(record + UNIT_Y), (uint8_t)y);
    set_data_word((uint16_t)(record + UNIT_PREVIOUS_ON_TILE), 0xffff);
    set_data_word((uint16_t)(record + UNIT_NEXT_ON_TILE), (uint16_t)first);
    if (first >= 0) {
        set_data_word((uint16_t)(unit_record(first) + UNIT_PREVIOUS_ON_TILE), (uint16_t)unit);
        return;
    }
    if (!is_inner_tile(x, y))
        return;
    c_map_set_flags(x, y, 1, 1);
    int nation = data_byte((uint16_t)(record + UNIT_NATION)) & 0x0f;
    if (nation < EUROPEAN_NATION_COUNT || !has_rumour(x, y))
        c_map_set_occupant_nation(x, y, nation);
}

static int16_t next_on_tile(int16_t unit)
{
    return unit >= 0 ? (int16_t)unit_field_word(unit, UNIT_NEXT_ON_TILE) : unit;
}

/* The n-th unit of the unit's tile, or -1. */
NATIVE_FAR_REGISTERS(AX, DX) int16_t unit_nth_on_tile_native(int16_t unit, int16_t n)
{
    int16_t found = -1, index = -1;
    for (unit = first_on_tile(unit); unit >= 0 && found < 0; unit = next_on_tile(unit))
        if (++index == n)
            found = unit;
    return found;
}

/* Its place in the tile's list, from 0. */
NATIVE_FAR_REGISTERS(AX) int16_t unit_place_on_tile_native(int16_t unit)
{
    int16_t place = -1;
    for (; unit >= 0; unit = (int16_t)unit_field_word(unit, UNIT_PREVIOUS_ON_TILE))
        place++;
    return place;
}

/* The units on its tile. */
NATIVE_FAR int16_t unit_count_on_tile_native(int16_t unit)
{
    int16_t count = 0;
    for (unit = first_on_tile(unit); unit >= 0; unit = next_on_tile(unit))
        count++;
    return count;
}

/* How far a unit sees: 1 tile, 2 for galleons, privateers and frigates and (with Hernando De
 * Soto) for land units, one more for scouts. Reveals the map around the unit. */
NATIVE_FAR_REGISTERS(AX) void unit_reveal_surroundings_native(int16_t unit)
{
    uint16_t record = unit_record(unit);
    int type = data_byte((uint16_t)(record + UNIT_TYPE));
    int radius = 1;
    if (type == GALLEON || type == PRIVATEER || type == FRIGATE)
        radius = 2;
    int nation = data_byte((uint16_t)(record + UNIT_NATION)) & 0x0f;
    if (c_nation_has_founding_father(nation, HERNANDO_DE_SOTO) &&
        (type < CARAVEL || type > MAN_O_WAR))
        radius = 2;
    if (type == SCOUT)
        radius++;
    c_unit_reveal_map_around(unit, radius);
}

/* Creates a unit at the end of the table and puts it on the tile; returns its index, or -1 when
 * the table is full (a message for the human player). */
NATIVE_FAR int16_t unit_create_native(uint16_t type_argument, int16_t nation, int16_t x, int16_t y)
{
    int type = (uint8_t)type_argument;
    int16_t unit_count = (int16_t)data_word(UNIT_COUNT);
    if (!is_human_european(nation) && unit_count >= MAXIMUM_UNIT_COUNT - 8)
        return -1;
    if (unit_count >= MAXIMUM_UNIT_COUNT ||
        (nation < EUROPEAN_NATION_COUNT && data_byte((uint16_t)(EUROPEAN_UNIT_COUNTERS + nation)) > 200)) {
        if (is_human_european(nation)) {
            c_message_show_game_text(0x1f3);     /* "TOOMANYUNITS" in GAME.TXT */
        }
        return -1;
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
    int16_t colony = (int16_t)c_colony_at(x, y);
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
    c_unit_put_on_tile(unit, x, y);
    c_unit_reveal_surroundings(unit);
    return unit;
}

static int is_soldier(int type)
{
    return type == SOLDIER || type == DRAGOON || (type >= REGULAR && type <= CONTINENTAL_ARMY);
}

/* Adds up something (enum StackTotal) over the units on the unit's tile. */
NATIVE_FAR int16_t unit_stack_total_native(int16_t unit_argument, uint16_t what)
{
    int16_t total = 0;
    for (int16_t unit = first_on_tile(unit_argument); unit >= 0; unit = next_on_tile(unit)) {
        uint16_t record = unit_record(unit);
        int type = data_byte((uint16_t)(record + UNIT_TYPE));
        switch (what) {
        case STACK_VALUE:
            total = (int16_t)(total + unit_type_byte(type, UNIT_TYPE_COST));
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
            total = (int16_t)(total + (!is_ship_type(type) && unit_type_byte(type, UNIT_TYPE_ATTACK) > 1));
            break;
        case STACK_ATTACK_STRENGTH:
            if (is_water(data_byte((uint16_t)(record + UNIT_X)), data_byte((uint16_t)(record + UNIT_Y))) == is_ship_type(type))
                total = (int16_t)(total + U16(c_unit_combat_strength(unit, 1)));
            break;
        case STACK_ARTILLERY:
            total = (int16_t)(total + (type == ARTILLERY));
            break;
        case STACK_CARGO_HOLDS:
            if (is_ship_type(type))
                total = (int16_t)(total + unit_type_byte(type, UNIT_TYPE_CARGO));
            break;
        case STACK_LARGEST_HOLDS:
            if (is_ship_type(type) && !(data_byte((uint16_t)(record + UNIT_STATUS)) & UNIT_STATUS_DAMAGED) &&
                unit_type_byte(type, UNIT_TYPE_CARGO) > total)
                total = unit_type_byte(type, UNIT_TYPE_CARGO);
            break;
        }
    }
    return total;
}

/* The goods in a hold of the unit (enum Cargo), or -1 for a hold not in use. */
NATIVE_FAR int16_t unit_cargo_type_native(int16_t unit, int16_t hold)
{
    uint16_t record = unit_record(unit);
    if (data_byte((uint16_t)(record + UNIT_CARGO_COUNT)) <= hold)
        return -1;
    uint8_t types = data_byte((uint16_t)(record + UNIT_CARGO_TYPES + (hold >> 1)));
    return hold & 1 ? types >> 4 : types & 0x0f;
}

/* (The cargo argument is shifted in place in the call's frame, as the original does, and read
 * there.) The hold's byte of types. */
NATIVE_FAR uint16_t unit_set_cargo_type_native(int16_t unit, int16_t hold, uint16_t cargo)
{
    uint16_t record = unit_record(unit);
    uint16_t types = (uint16_t)(record + UNIT_CARGO_TYPES + (hold >> 1)), kept = 0xf0;
    if (hold & 1) {
        kept = 0x0f;
        set_arg_far(2, (uint16_t)(arg_far(2) << 4));    /* in place, as the original */
    }
    uint16_t value = (uint16_t)((data_byte(types) & kept) | arg_far(2));
    set_data_byte(types, (uint8_t)value);
    return value;
}

NATIVE_FAR uint16_t unit_cargo_amount_native(int16_t unit, uint16_t hold)
{
    return data_byte((uint16_t)(unit_record(unit) + UNIT_CARGO_AMOUNTS + hold));
}

NATIVE_FAR void unit_set_cargo_amount_native(int16_t unit, uint16_t hold, uint16_t amount)
{
    set_data_byte((uint16_t)(unit_record(unit) + UNIT_CARGO_AMOUNTS + hold), (uint8_t)amount);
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
 * a hold already in use (in the call's frame, as the original). Returns the holds in use before a
 * new one; when all went in, the original returns an uninitialised local: its stack word, below
 * the call's frame, returned here. */
NATIVE_FAR uint16_t unit_load_cargo_native(int16_t unit, int16_t cargo, int16_t amount)
{
    uint16_t garbage = RW(SS, (uint16_t)(SP - 4));     /* the original's [bp - 2] */
    uint16_t record = unit_record(unit);
    int16_t remaining = amount;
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
    if (remaining == 0)
        return garbage;
    int type = data_byte((uint16_t)(record + UNIT_TYPE));
    if (unit_type_byte(type, UNIT_TYPE_CARGO) > holds) {
        set_cargo_type_of(record, holds, cargo);
        set_data_byte((uint16_t)(record + UNIT_CARGO_AMOUNTS + holds), (uint8_t)remaining);
        set_data_byte((uint16_t)(record + UNIT_CARGO_COUNT), (uint8_t)(holds + 1));
    }
    return (uint16_t)holds;
}

/* Empties a hold, moving the later holds down; the amount goes to HOLD_AMOUNT. Returns the
 * goods, or -1 for a hold not in use. */
NATIVE_FAR int16_t unit_unload_hold_native(int16_t unit, int16_t hold)
{
    uint16_t record = unit_record(unit);
    int holds = data_byte((uint16_t)(record + UNIT_CARGO_COUNT));
    if (holds <= hold)
        return -1;
    int cargo = cargo_type_of(record, hold);
    set_data_word(HOLD_AMOUNT, data_byte((uint16_t)(record + UNIT_CARGO_AMOUNTS + hold)));
    for (int16_t i = hold; i < holds - 1; i++) {
        set_cargo_type_of(record, i, cargo_type_of(record, i + 1));
        set_data_byte((uint16_t)(record + UNIT_CARGO_AMOUNTS + i), data_byte((uint16_t)(record + UNIT_CARGO_AMOUNTS + i + 1)));
    }
    set_data_byte((uint16_t)(record + UNIT_CARGO_COUNT), (uint8_t)(holds - 1));
    return (int16_t)cargo;
}

/* How much of the goods the unit can still take: 100 per free hold; when none is free, what
 * its holds of those goods lack. Returns the holds with room (*room_amount gets the amount). */
NATIVE_FAR int16_t unit_cargo_room_native(int16_t unit, int16_t cargo, uint16_t room_amount)
{
    uint16_t record = unit_record(unit);
    int holds = data_byte((uint16_t)(record + UNIT_CARGO_COUNT));
    int16_t free_holds = (int16_t)(unit_type_byte(data_byte((uint16_t)(record + UNIT_TYPE)), UNIT_TYPE_CARGO) - holds);
    set_data_word(room_amount, (uint16_t)(free_holds * 100));
    if (free_holds == 0)
        for (int hold = 0; hold < holds; hold++) {
            int amount = data_byte((uint16_t)(record + UNIT_CARGO_AMOUNTS + hold));
            if (cargo_type_of(record, hold) == cargo && amount < 100) {
                free_holds++;
                set_data_word(room_amount, (uint16_t)(data_word(room_amount) + 100 - amount));
            }
        }
    return free_holds;
}

/* The first hold with the goods, or -1; its amount goes to HOLD_AMOUNT. */
NATIVE_FAR int16_t unit_find_cargo_native(int16_t unit, int16_t cargo)
{
    uint16_t record = unit_record(unit);
    int holds = data_byte((uint16_t)(record + UNIT_CARGO_COUNT));
    int16_t found = -1;
    for (int hold = 0; hold < holds && found < 0; hold++)
        if (cargo_type_of(record, hold) == cargo)
            found = (int16_t)hold;
    if (found >= 0)
        set_data_word(HOLD_AMOUNT, data_byte((uint16_t)(record + UNIT_CARGO_AMOUNTS + found)));
    return found;
}

static void move_unit(int16_t unit, uint16_t x, uint16_t y)
{
    c_unit_take_off_tile(unit);
    c_unit_put_on_tile(unit, (int16_t)x, (int16_t)y);
}

/* Moves the unit to the tile (first in its list). */
NATIVE_FAR void unit_move_to_native(int16_t unit, uint16_t x, uint16_t y)
{
    move_unit(unit, x, y);
}

/* Makes the unit the first of its tile's list. */
NATIVE_FAR void unit_bring_to_front_native(int16_t unit)
{
    uint16_t record = unit_record(unit);
    move_unit(unit, data_byte((uint16_t)(record + UNIT_X)), data_byte((uint16_t)(record + UNIT_Y)));
}

/* Moves all the units on the unit's tile to another tile. */
NATIVE_FAR void unit_stack_move_to_native(int16_t unit_argument, uint16_t x, uint16_t y)
{
    for (int16_t unit = first_on_tile(unit_argument); unit >= 0;) {
        int16_t next = next_on_tile(unit);
        move_unit(unit, x, y);
        unit = next;
    }
}

/* The high 4 bits of UNIT_NATION: a bit per European nation that has seen the unit. */
static void add_seen_by(int16_t unit, uint8_t bits)
{
    uint16_t field = (uint16_t)(unit_record(unit) + UNIT_NATION);
    set_data_byte(field, (uint8_t)(data_byte(field) | bits));
}

static uint8_t seen_by_bit(uint16_t nation) { return (uint8_t)(0x10u << (nation & 31)); }

NATIVE_FAR void unit_set_seen_by_native(int16_t unit, uint16_t nation)
{
    if (unit >= 0)
        add_seen_by(unit, seen_by_bit(nation));
}

NATIVE_FAR void unit_clear_seen_by_native(int16_t unit)
{
    if (unit >= 0) {
        uint16_t field = (uint16_t)(unit_record(unit) + UNIT_NATION);
        set_data_byte(field, data_byte(field) & 0x0f);
    }
}

NATIVE_FAR void unit_stack_set_seen_by_native(int16_t unit_argument, uint16_t nation)
{
    for (int16_t unit = first_on_tile(unit_argument); unit >= 0; unit = next_on_tile(unit))
        add_seen_by(unit, seen_by_bit(nation));
}

NATIVE_FAR void unit_stack_clear_seen_by_native(int16_t unit_argument)
{
    for (int16_t unit = first_on_tile(unit_argument); unit >= 0; unit = next_on_tile(unit)) {
        uint16_t field = (uint16_t)(unit_record(unit) + UNIT_NATION);
        set_data_byte(field, data_byte(field) & 0x0f);
    }
}

/* Adds "seen by" bits to the unit and the units after it on its tile. */
NATIVE_FAR void unit_stack_add_seen_by_native(int16_t unit, uint16_t bits)
{
    for (; unit >= 0; unit = next_on_tile(unit))
        add_seen_by(unit, (uint8_t)bits);
}

NATIVE_FAR uint16_t unit_stack_has_ship_native(int16_t unit_argument)
{
    int found = 0;
    for (int16_t unit = first_on_tile(unit_argument); unit >= 0 && !found; unit = next_on_tile(unit))
        found = is_ship_type(data_byte((uint16_t)(unit_record(unit) + UNIT_TYPE)));
    return (uint16_t)found;
}

/* Marks the unit's stack as seen by each European nation with units or a colony next to it. */
NATIVE_FAR void unit_stack_mark_seen_by_neighbours_native(int16_t unit)
{
    uint16_t record = unit_record(unit);
    for (uint16_t nation = 0; nation < EUROPEAN_NATION_COUNT; nation++)
        if (c_map_nation_adjacent(data_byte((uint16_t)(record + UNIT_X)), data_byte((uint16_t)(record + UNIT_Y)), nation))
            c_unit_stack_set_seen_by(unit, nation);
}

/* Whether the unit can still move this turn: on the map, the playing nation's, not sentried or
 * fortified, not damaged (artillery excepted), with movement points left. */
NATIVE_FAR_REGISTERS(AX) uint16_t unit_can_move_native(int16_t unit)
{
    int can = 0;
    if (unit >= 0 && unit < (int16_t)data_word(UNIT_COUNT)) {
        uint16_t record = unit_record(unit);
        int16_t x = data_byte((uint16_t)(record + UNIT_X)), y = data_byte((uint16_t)(record + UNIT_Y));
        uint8_t orders = data_byte((uint16_t)(record + UNIT_ORDERS));
        if (is_inner_tile(x, y) && (data_byte((uint16_t)(record + UNIT_NATION)) & 0x0f) == data_byte(PLAYING_NATION) &&
            orders != ORDERS_SENTRY && orders != ORDERS_FORTIFIED &&
            (!(data_byte((uint16_t)(record + UNIT_STATUS)) & UNIT_STATUS_DAMAGED) ||
             data_byte((uint16_t)(record + UNIT_TYPE)) == ARTILLERY)) {
            uint8_t points = c_unit_movement_points(unit);
            can = data_byte((uint16_t)(record + UNIT_MOVES_USED)) < points;
        }
    }
    return (uint16_t)can;
}

/* ---- more on the tile's lists ---- */

/* A European unit in Europe: at x = EUROPE_POSITION + nation (compared as bytes). */
static int in_europe(int16_t unit)
{
    return (uint8_t)(unit_nation_of(unit) - unit_byte(unit, UNIT_X)) == (uint8_t)-EUROPE_POSITION;
}

static void move_unit_to(int16_t unit, int16_t x, int16_t y)
{
    c_unit_move_to(unit, (uint16_t)x, (uint16_t)y);
}

/* The n-th unit (from 0) of the unit's tile that carries no cargo, or -1. */
NATIVE_FAR_REGISTERS(AX, DX) int16_t unit_nth_non_carrier_on_tile_native(int16_t unit, int16_t n)
{
    int16_t index = -1, found = -1;
    for (unit = first_on_tile(unit); unit >= 0 && found < 0; unit = next_on_tile(unit))
        if (!has_cargo_holds(unit) && ++index == n)
            found = unit;
    return found;
}

/* The units of a type on the unit's tile. */
NATIVE_FAR int16_t unit_stack_count_type_native(int16_t unit, uint16_t type)
{
    int16_t count = 0;
    for (unit = first_on_tile(unit); unit >= 0; unit = next_on_tile(unit))
        if (unit_type_of(unit) == (uint8_t)type)
            count++;
    return count;
}

/* Moves the unit to the end of its tile's list. */
NATIVE_FAR void unit_move_to_bottom_of_stack_native(int16_t unit)
{
    uint16_t record = unit_record(unit);
    if ((int16_t)data_word((uint16_t)(record + UNIT_NEXT_ON_TILE)) < 0)
        return;     /* the last already */
    uint8_t x = data_byte((uint16_t)(record + UNIT_X)), y = data_byte((uint16_t)(record + UNIT_Y));
    int16_t other = first_on_tile(unit);
    if (other == unit)
        other = next_on_tile(unit);
    c_unit_take_off_tile(unit);
    int16_t last = c_unit_last_on_tile(other);
    set_data_word((uint16_t)(unit_record(last) + UNIT_NEXT_ON_TILE), (uint16_t)unit);
    set_data_word((uint16_t)(record + UNIT_PREVIOUS_ON_TILE), (uint16_t)last);
    set_data_word((uint16_t)(record + UNIT_NEXT_ON_TILE), 0xffff);
    set_data_byte((uint16_t)(record + UNIT_X), x);
    set_data_byte((uint16_t)(record + UNIT_Y), y);
}

/* Swaps two units of a tile in its list. The arguments are swapped in place first if the second
 * comes before the first (the caller sees it). Two units next to each other are swapped without
 * updating their neighbours' links, as the original does. */
/* (In the call's frame, where the arguments are swapped.) */
NATIVE_FAR void unit_stack_swap_native(int16_t unit_argument, int16_t other_argument)
{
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
/* (The first argument is changed in the call's frame.) */
NATIVE_FAR void unit_stack_sort_native(int16_t unit, uint16_t military)
{
    int16_t last = -1;
    if (unit < 0)
        return;
    int16_t x = unit_byte(unit, UNIT_X), y = unit_byte(unit, UNIT_Y);
    for (int16_t each = first_on_tile(unit), next; each >= 0; each = next) {
        next = next_on_tile(each);
        if (has_cargo_holds(each)) {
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
            int key = unit_type_byte(type, UNIT_TYPE_TRANSPORT_SIZE);
            if (military) {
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
NATIVE_FAR_REGISTERS(AX) int16_t unit_stack_sort_first_native(int16_t unit)
{
    c_unit_stack_sort(unit, 0);
    return first_on_tile(unit);
}

/* Makes the unit the selected one: first on its tile, the map around it revealed and drawn. */
NATIVE_FAR void unit_select_native(int16_t unit)
{
    if (unit >= 0) {
        int16_t x = unit_byte(unit, UNIT_X), y = unit_byte(unit, UNIT_Y);
        move_unit_to(unit, x, y);
        c_unit_reveal_surroundings(unit);
        if (!c_map_view_redraw_area(x, y, x, y, 0))
            c_map_view_draw_area((uint16_t)(x - 3), (uint16_t)(y - 3), 7, 7, 1);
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

/* Sets the unit's nation (the "seen by" bits are kept; AL left with the bits changed). */
NATIVE_FAR void unit_set_nation_native(int16_t unit, uint16_t nation)
{
    set_low_nibble(unit, UNIT_NATION, nation);
}

/* The land region of the unit's tile, or -1. */
NATIVE_FAR int16_t unit_land_region_native(int16_t unit)
{
    return (int16_t)c_map_land_region(unit_byte(unit, UNIT_X), unit_byte(unit, UNIT_Y));
}

/* Deletes the units on the unit's tile. */
NATIVE_FAR void unit_stack_delete_native(int16_t unit_argument)
{
    for (int16_t unit = first_on_tile(unit_argument), next; unit >= 0; unit = next) {
        next = next_on_tile(unit);
        c_unit_delete(unit);
        if (unit < next)
            next--;     /* the later units moved down a place */
    }
}

/* A ship's trade route (UNIT_SPECIALTY's low 4 bits) and the next stop on it (the high 4). */
NATIVE_FAR uint16_t unit_trade_route_native(int16_t unit)
{
    return unit_byte(unit, UNIT_SPECIALTY) & 0x0f;
}

/* (AL left with the bits changed.) */
NATIVE_FAR void unit_set_trade_route_native(int16_t unit, uint16_t route)
{
    set_low_nibble(unit, UNIT_SPECIALTY, route);
}

NATIVE_FAR int16_t unit_trade_route_stop_native(int16_t unit)
{
    return (int16_t)((int8_t)unit_byte(unit, UNIT_SPECIALTY) >> 4);
}

/* (AL left the byte set.) */
NATIVE_FAR void unit_set_trade_route_stop_native(int16_t unit, uint16_t stop)
{
    uint16_t address = (uint16_t)(unit_record(unit) + UNIT_SPECIALTY);
    uint8_t value = (uint8_t)((data_byte(address) & 0x0f) | (uint8_t)(stop << 4));
    set_data_byte(address, value);
    AX = (uint16_t)((AX & 0xff00) | value);
}

/* Scouts, dragoons and the natives' mounted units. */
NATIVE_FAR uint16_t unit_is_mounted_native(int16_t unit)
{
    int type = unit_type_of(unit);
    return type == DRAGOON || type == SCOUT || type == MOUNTED_BRAVE || type == MOUNTED_WARRIOR;
}

/* Soldiers, dragoons, artillery and the natives' armed units. */
NATIVE_FAR uint16_t unit_is_armed_native(int16_t unit)
{
    int type = unit_type_of(unit);
    return type == SOLDIER || type == DRAGOON || type == ARTILLERY || type == ARMED_BRAVE || type == MOUNTED_WARRIOR;
}

/* Gives orders to all the units on the unit's tile. */
NATIVE_FAR void unit_stack_set_orders_native(int16_t unit, uint16_t orders)
{
    for (unit = first_on_tile(unit); unit >= 0; unit = next_on_tile(unit))
        set_data_byte((uint16_t)(unit_record(unit) + UNIT_ORDERS), (uint8_t)orders);
}

/* Lifts a ship off the map with its passengers (ship_lift_with_passengers); other units go
 * aside alone. */
NATIVE_FAR void unit_lift_from_map_native(int16_t unit)
{
    if (unit < 0)
        return;
    if (is_ship_type(unit_type_of(unit)))
        c_ship_lift_with_passengers(unit);
    else
        move_unit_to(unit, ASIDE_LIFTED, ASIDE_LIFTED);
}

/* Lifts the ships of the unit's tile with their passengers (ship_lift_with_passengers), one at
 * a time, then puts the last ship lifted (and the units aside with it) back on the tile. Returns
 * the first unit left on the tile. */
NATIVE_FAR int16_t unit_stack_lift_ships_native(int16_t unit)
{
    int16_t ship = -1;
    c_unit_stack_sort(unit, 0);
    int16_t first = first_on_tile(unit);
    int16_t x = unit_byte(first, UNIT_X), y = unit_byte(first, UNIT_Y);
    int lifted;
    do {
        lifted = 0;
        for (int16_t each = stack_at(x, y); each >= 0 && !lifted;) {
            if (is_ship_type(unit_type_of(each))) {
                ship = each;
                c_ship_lift_with_passengers(each);
                lifted = 1;
            }
            each = next_on_tile(each);
        }
    } while (lifted);
    int16_t left = stack_at(x, y);
    c_unit_stack_move_to(ship, (uint16_t)x, (uint16_t)y);
    return left;
}

/* Lifts a ship off the map (ASIDE_LIFTED) with the units of its tile that go aboard: those
 * sentried, on water, or off the map but not in Europe, while there is room (its free holds;
 * none for a ship on a trade route, outside Europe and settlements, unless the other ships of its
 * tile can lift something). They are sentried. Does not nest; returns SHIP_LIFT_ACTIVE as it was. */
NATIVE_FAR uint16_t ship_lift_with_passengers_native(int16_t ship)
{
    int16_t room = 0;
    uint16_t was_lifting = data_word(SHIP_LIFT_ACTIVE);
    int has_room = 1;
    set_data_word(SHIP_LIFT_ACTIVE, 1);
    if (!was_lifting) {
        c_unit_stack_sort(ship, 0);
        if (unit_byte(ship, UNIT_ORDERS) == ORDERS_TRADE_ROUTE) {
            has_room = 0;
            int16_t x = unit_byte(ship, UNIT_X), y = unit_byte(ship, UNIT_Y);
            if (!in_europe(ship) && (int16_t)c_map_settlement_nation(x, y) < 0) {
                move_unit_to(ship, ASIDE_SEARCHING, ASIDE_SEARCHING);
                int16_t other = stack_at(x, y);
                int16_t left = c_unit_stack_lift_ships(other);
                move_unit_to(ship, x, y);
                if (left >= 0)
                    has_room = 1;
            }
        }
    }
    if (has_room)
        room = (int16_t)(unit_type_byte(unit_type_of(ship), UNIT_TYPE_CARGO) - unit_byte(ship, UNIT_CARGO_COUNT));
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
        if (check_water && c_map_is_water(unit_byte(unit, UNIT_X), unit_byte(unit, UNIT_Y)))
            boards = 1;
        int16_t size = unit_type_byte(unit_type_of(unit), UNIT_TYPE_TRANSPORT_SIZE);
        if (size <= room && boards) {
            room = (int16_t)(room - size);
            set_data_byte((uint16_t)(unit_record(unit) + UNIT_ORDERS), ORDERS_SENTRY);
            move_unit_to(unit, ASIDE_LIFTED, ASIDE_LIFTED);
        }
    }
    set_data_word(SHIP_LIFT_ACTIVE, was_lifting);
    return was_lifting;
}

static int not_damaged(int16_t unit)
{
    return !(unit_byte(unit, UNIT_STATUS) & UNIT_STATUS_DAMAGED) || unit_type_of(unit) == ARTILLERY;
}

static int has_moves(int16_t unit)
{
    uint8_t points = c_unit_movement_points(unit);
    return unit_byte(unit, UNIT_MOVES_USED) < points;
}

/* Whether the unit can move this turn: on the map, the playing nation's, not damaged
 * (artillery excepted), with movement points left (its orders do not matter). */
NATIVE_FAR_REGISTERS(AX) uint16_t unit_has_moves_left_native(int16_t unit)
{
    int has = 0;
    if (unit >= 0 && unit < (int16_t)data_word(UNIT_COUNT) && (int8_t)unit_byte(unit, UNIT_X) >= 0 &&
        unit_nation_of(unit) == data_byte(PLAYING_NATION) && not_damaged(unit))
        has = has_moves(unit);
    return (uint16_t)has;
}

/* Whether the unit waits for the player's orders: the playing nation's, on the map (or in
 * Europe on a trade route), not sentried or fortified, not damaged (artillery excepted), with
 * movement points left. */
NATIVE_FAR_REGISTERS(AX) uint16_t unit_wants_orders_native(int16_t unit)
{
    int wants = 0;
    if (unit >= 0 && unit < (int16_t)data_word(UNIT_COUNT)) {
        uint8_t orders = unit_byte(unit, UNIT_ORDERS);
        int placed = c_map_is_inner_tile(unit_byte(unit, UNIT_X), unit_byte(unit, UNIT_Y)) ||
                     (orders == ORDERS_TRADE_ROUTE && in_europe(unit));
        if (placed && unit_nation_of(unit) == data_byte(PLAYING_NATION) && orders != ORDERS_SENTRY &&
            orders != ORDERS_FORTIFIED && not_damaged(unit))
            wants = has_moves(unit);
    }
    return (uint16_t)wants;
}

/* The next unit after the given one (round the table) that wants orders, or -1. */
NATIVE_FAR_REGISTERS(AX) int16_t unit_find_next_wanting_orders_native(int16_t unit)
{
    int16_t count = (int16_t)data_word(UNIT_COUNT), last;
    if (count > unit && unit >= 0) {
        last = unit;
    } else {
        if (count == 0)
            return -1;
        unit = -1;
        last = (int16_t)(count - 1);
    }
    int wants;
    do {
        if (++unit >= (int16_t)data_word(UNIT_COUNT))
            unit = 0;
        wants = c_unit_wants_orders(unit);
    } while (!wants && last != unit);
    return wants ? unit : -1;
}

/* The unit of the nation nearest to the tile (the last of the nearest), other than `except`, or
 * -1; the distance is left at NEAREST_UNIT_DISTANCE (9999: none). */
NATIVE_FAR int16_t unit_find_nearest_of_nation_native(uint16_t nation, int16_t except, uint16_t x, uint16_t y)
{
    int16_t nearest = -1, distance = 9999;
    for (int16_t unit = 0; unit < (int16_t)data_word(UNIT_COUNT); unit++) {
        if (unit_nation_of(unit) != (uint8_t)nation || except == unit)
            continue;
        int16_t d = (int16_t)c_map_distance((uint16_t)(x - unit_byte(unit, UNIT_X)), (uint16_t)(y - unit_byte(unit, UNIT_Y)));
        if (d <= distance) {
            nearest = unit;
            distance = d;
        }
    }
    set_data_word(NEAREST_UNIT_DISTANCE, (uint16_t)distance);
    return nearest;
}

/* ---- the units around a tile ---- */

/* Whether a unit of another nation than `nation` is next to the tile; the first nation found is
 * left at ADJACENT_FOREIGN_NATION (-1: none). */
NATIVE_FAR uint16_t map_find_adjacent_foreign_unit_native(uint16_t x, uint16_t y, int16_t nation_argument)
{
    set_data_word(ADJACENT_FOREIGN_NATION, 0xffff);
    for (int direction = 0; direction < DIRECTION_COUNT && (int16_t)data_word(ADJACENT_FOREIGN_NATION) < 0;
         direction++) {
        int16_t nation = (int16_t)c_map_unit_nation((uint16_t)((int8_t)data_byte((uint16_t)(DIRECTION_DX + direction)) + x), (uint16_t)((int8_t)data_byte((uint16_t)(DIRECTION_DY + direction)) + y));
        if (nation >= 0 && nation_argument != nation)
            set_data_word(ADJACENT_FOREIGN_NATION, (uint16_t)nation);
    }
    return (int16_t)data_word(ADJACENT_FOREIGN_NATION) >= 0;
}

/* The same for units and settlements, on the tile's element (land or water); a settlement's
 * nation wins over the units'. */
NATIVE_FAR uint16_t map_find_adjacent_foreign_occupant_native(uint16_t tile_x, uint16_t tile_y, int16_t nation_argument)
{
    set_data_word(ADJACENT_FOREIGN_NATION, 0xffff);
    uint16_t water = c_map_is_water(tile_x, tile_y);
    for (int direction = 0; direction < DIRECTION_COUNT && (int16_t)data_word(ADJACENT_FOREIGN_NATION) < 0;
         direction++) {
        uint16_t x = (uint16_t)((int8_t)data_byte((uint16_t)(DIRECTION_DX + direction)) + tile_x);
        uint16_t y = (uint16_t)((int8_t)data_byte((uint16_t)(DIRECTION_DY + direction)) + tile_y);
        int16_t nation = (int16_t)c_map_unit_nation(x, y);
        if (nation >= 0 && nation != nation_argument && c_map_is_water(x, y) == water)
            set_data_word(ADJACENT_FOREIGN_NATION, (uint16_t)nation);
        nation = (int16_t)c_map_settlement_nation(x, y);
        if (nation >= 0 && nation != nation_argument && c_map_is_water(x, y) == water)
            set_data_word(ADJACENT_FOREIGN_NATION, (uint16_t)nation);
    }
    return (int16_t)data_word(ADJACENT_FOREIGN_NATION) >= 0;
}

/* Whether another nation than `nation` is next to the tile (map_find_adjacent_foreign_occupant),
 * a tile without a settlement. */
NATIVE_FAR uint16_t map_open_tile_near_foreigners_native(uint16_t x, uint16_t y, int16_t nation)
{
    uint16_t found = 0;
    if ((int16_t)c_map_settlement_nation(x, y) < 0)
        found = c_map_find_adjacent_foreign_occupant(x, y, nation);
    return found;
}

/* Whether another nation's settlement or units are next to the tile, on the same element as the
 * tile (any element next to a settlement: a settlement's tile counts as both; the element of a
 * neighbouring settlement is remembered for the units after it). The nation found is left at
 * ADJACENT_FOREIGN_NATION. */
NATIVE_FAR uint16_t map_find_adjacent_foreign_nation_native(uint16_t tile_x, uint16_t tile_y, int16_t nation_argument)
{
    int16_t water = (int16_t)c_map_is_water(tile_x, tile_y);
    int on_settlement = (int16_t)c_map_settlement_nation(tile_x, tile_y) >= 0;
    set_data_word(ADJACENT_FOREIGN_NATION, 0xffff);
    for (int direction = 0; direction < DIRECTION_COUNT && (int16_t)data_word(ADJACENT_FOREIGN_NATION) < 0;
         direction++) {
        uint16_t x = (uint16_t)((int8_t)data_byte((uint16_t)(DIRECTION_DX + direction)) + tile_x);
        uint16_t y = (uint16_t)((int8_t)data_byte((uint16_t)(DIRECTION_DY + direction)) + tile_y);
        int16_t neighbour_water = on_settlement ? water : (int16_t)c_map_is_water(x, y);
        int16_t nation = (int16_t)c_map_settlement_nation(x, y);
        if (nation < 0)
            nation = (int16_t)c_map_unit_nation(x, y);
        else
            water = neighbour_water;
        if (nation >= 0 && nation_argument != nation && neighbour_water == water)
            set_data_word(ADJACENT_FOREIGN_NATION, (uint16_t)nation);
    }
    return (int16_t)data_word(ADJACENT_FOREIGN_NATION) >= 0;
}
