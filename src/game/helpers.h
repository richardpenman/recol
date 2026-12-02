/* Helpers shared by the replacements of src/game: calls with their arguments on the stack, the
 * records of the data segment (units, nations, colonies...), the original's stack frames. Each is
 * defined here once (tools/find_duplicates.py finds the copies). */
#ifndef RECOL_HELPERS_H
#define RECOL_HELPERS_H

#include "game.h"
#include "lift.h"

/* Calls a function of the program with its arguments on the stack (cdecl, far). */
#define ARGUMENT_COUNT_(_1, _2, _3, _4, _5, _6, _7, _8, _9, _10, n, ...) n
#define ARGUMENT_COUNT(...) ARGUMENT_COUNT_(__VA_ARGS__, 10, 9, 8, 7, 6, 5, 4, 3, 2, 1, 0)
#define CALLF(function, ...) call_far_function(function, ARGUMENT_COUNT(__VA_ARGS__), __VA_ARGS__)
#define CALLF0(function) call_far_function(function, 0)
#define S16(value) ((int16_t)(value))
#define U16(value) ((uint16_t)(value))

/* ---- The calls' arguments, the original's stack frames and the results ---- */

/* A 32-bit argument (two words, the low first). */
static inline uint32_t arg_long(int n) { return (uint32_t)arg_far(n + 1) << 16 | arg_far(n); }
/* The arguments of a far function whose SP was `entry` at its start. */
static inline uint16_t arg_far_at(uint16_t entry, int n) { return RW(SS, (uint16_t)(entry + 4 + 2 * n)); }
static inline void set_arg_far_at(uint16_t entry, int n, uint16_t v) { WW(SS, (uint16_t)(entry + 4 + 2 * n), v); }
/* The far function's argument n, read through BP. */
static inline uint16_t frame_arg(int n) { return RW(SS, (uint16_t)(BP + 6 + 2 * n)); }
static inline int16_t frame_int(int n) { return (int16_t)frame_arg(n); }
static inline void set_frame_arg(int n, uint16_t value) { WW(SS, (uint16_t)(BP + 6 + 2 * n), value); }
/* The frame: PUSH BP, BP = SP, SP -= size (enter size, 0, then the registers pushed), and back. */
static inline void frame_enter(uint16_t size)
{
    PUSH(BP);
    BP = SP;
    SP = (uint16_t)(SP - size);
}
/* The original's stack frame (enter locals, 0 and the registers it saves), so that the calls
 * made from the replacement find the stack where the original's do (callees that read locals they
 * have not set see the same); its arguments and locals (bp - offset) are reached through BP. */
static inline void frame_enter_saving(uint16_t locals, int saved_registers)
{
    PUSH(BP);
    BP = SP;
    SP = (uint16_t)(SP - locals - 2 * saved_registers);
}
static inline void frame_leave(void)
{
    SP = BP;
    BP = POP();
}
/* The original's locals (BP - offset): the address, the word (signed: local_int), the byte. */
static inline uint16_t local_address(uint16_t offset) { return (uint16_t)(BP - offset); }
static inline uint8_t local_byte(uint16_t offset) { return RB(SS, local_address(offset)); }
static inline int16_t local_int(uint16_t offset) { return (int16_t)RW(SS, local_address(offset)); }
static inline uint16_t local_word(uint16_t offset) { return RW(SS, local_address(offset)); }
static inline uint32_t local_long(uint16_t offset) { return local_word(offset) | (uint32_t)local_word((uint16_t)(offset - 2)) << 16; }
static inline void set_local_word(uint16_t offset, int value) { WW(SS, local_address(offset), (uint16_t)value); }
static inline void set_local_byte(uint16_t offset, int value) { WB(SS, local_address(offset), (uint8_t)value); }
static inline void local_word_add(uint16_t offset, int value) { set_local_word(offset, local_word(offset) + value); }
/* Space on the emulated stack for a function's local variables that callees get pointers to. */
static inline uint16_t stack_reserve(uint16_t bytes)
{
    SP = (uint16_t)(SP - bytes);
    return SP;
}
/* No result, or a word (the result flags nested replacements set are cleared). */
static inline void result_none(void)
{
    lift_result_long = 0;
    lift_result_byte = 0;
    return_nothing();
}
static inline void result_word(uint16_t value)
{
    AX = value;
    lift_result_long = 0;
    lift_result_byte = 0;
    lift_result_void = 0;
}
static inline void result_word_keeping_void(uint16_t value)
{
    AX = value;
    lift_result_long = 0;
    lift_result_byte = 0;
}
/* Some functions show a message only in some cases: those calls that cannot are checked against
 * the original (when RECOL_VERIFY asks for the function), the others not. Returns 1 when the call
 * was made (and checked): the caller (a LIFTED_FAR_UNCHECKED body) returns at once. */
static inline int check_unless_asking(const char *name, int *verify, RecompFn original, RecompFn replacement, int asks)
{
    if (*verify < 0)
        *verify = lift_verifying(name);
    if (!*verify || asks)
        return 0;
    lift_verify_call(name, original, replacement, 1);
    SP = (uint16_t)(SP - 4);    /* (the replacement returned: the macro returns again) */
    return 1;
}

/* ---- The data segment ---- */

static inline int16_t data_int(uint16_t offset) { return (int16_t)data_word(offset); }
static inline int32_t data_long(uint16_t offset)
{
    return (int32_t)(data_word(offset) | (uint32_t)data_word((uint16_t)(offset + 2)) << 16);
}
static inline uint32_t data_unsigned_long(uint16_t offset) { return data_word(offset) | (uint32_t)data_word((uint16_t)(offset + 2)) << 16; }
static inline void set_data_long(uint16_t offset, int32_t value)
{
    set_data_word(offset, (uint16_t)value);
    set_data_word((uint16_t)(offset + 2), (uint16_t)((uint32_t)value >> 16));
}
static inline void set_word(uint16_t offset, int16_t value) { set_data_word(offset, (uint16_t)value); }
static inline void or_byte(uint16_t offset, uint8_t bits) { set_data_byte(offset, (uint8_t)(data_byte(offset) | bits)); }
static inline void increment_byte(uint16_t field) { set_data_byte(field, (uint8_t)(data_byte(field) + 1)); }
static inline int8_t table_byte(uint16_t table, int i) { return (int8_t)data_byte((uint16_t)(table + i)); }
static inline void read_record(uint16_t record, uint16_t words[4])
{
    for (int i = 0; i < 4; i++)
        words[i] = data_word((uint16_t)(record + 2 * i));
}
static inline void write_record(uint16_t record, const uint16_t words[4])
{
    for (int i = 0; i < 4; i++)
        set_data_word((uint16_t)(record + 2 * i), words[i]);
}
/* A surface record (4 words: passed by value). */
static inline uint16_t surface_word(uint16_t surface, int i) { return data_word((uint16_t)(surface + 2 * i)); }

/* ---- Units ---- */

static inline uint16_t unit_record(int16_t unit) { return (uint16_t)(UNITS + unit * UNIT_SIZE); }
static inline uint8_t unit_byte(int16_t unit, uint16_t field) { return data_byte((uint16_t)(unit_record(unit) + field)); }
static inline void set_unit_byte(int16_t unit, uint16_t field, uint8_t value)
{
    set_data_byte((uint16_t)(unit_record(unit) + field), value);
}
/* A unit's field's address. */
static inline uint16_t unit_field(int16_t unit, uint16_t field) { return (uint16_t)(UNITS + unit * UNIT_SIZE + field); }
static inline int unit_nation_of(int16_t unit) { return unit_byte(unit, UNIT_NATION) & 0x0f; }
static inline uint8_t unit_x(int16_t unit) { return unit_byte(unit, UNIT_X); }
static inline uint8_t unit_y(int16_t unit) { return unit_byte(unit, UNIT_Y); }
static inline void set_unit_orders(int16_t unit, uint8_t orders) { set_unit_byte(unit, UNIT_ORDERS, orders); }
static inline uint8_t unit_type_of(int16_t unit) { return unit_byte(unit, UNIT_TYPE); }
static inline uint8_t unit_type_byte(uint8_t type, uint16_t field)
{
    return data_byte((uint16_t)(UNIT_TYPES + type * UNIT_TYPE_SIZE + field));
}
static inline uint16_t unit_type_word(uint8_t type, uint16_t field)
{
    return data_word((uint16_t)(UNIT_TYPES + type * UNIT_TYPE_SIZE + field));
}
static inline uint8_t unit_type_byte_of_unit(int16_t unit, uint16_t field) { return unit_type_byte(unit_type_of(unit), field); }
static inline uint16_t unit_type_name(uint8_t type)
{
    return data_word((uint16_t)(UNIT_TYPES + type * UNIT_TYPE_SIZE + UNIT_TYPE_NAME));
}
static inline uint16_t unit_type_name_of(int16_t unit)
{
    return data_word((uint16_t)(UNIT_TYPES + unit_type_of(unit) * UNIT_TYPE_SIZE + UNIT_TYPE_NAME));
}
static inline int is_ship_type(uint8_t type) { return type >= CARAVEL && type <= MAN_O_WAR; }
static inline int unit_is_ship(int16_t unit) { return is_ship_type(unit_type_of(unit)); }
static inline int has_cargo_holds(int16_t unit) { return unit_type_byte(unit_type_of(unit), UNIT_TYPE_CARGO) != 0; }
/* Calls taking their arguments in registers. */
static inline int16_t stack_at(int16_t x, int16_t y)
{
    AX = (uint16_t)x;
    DX = (uint16_t)y;
    return (int16_t)CALLF0(unit_stack_at);
}
static inline int16_t next_unit_on_tile(int16_t unit)
{
    AX = (uint16_t)unit;
    return (int16_t)CALLF0(unit_next_on_tile);
}
static inline int16_t first_unit_on_tile(int16_t unit)
{
    AX = U16(unit);
    return (int16_t)CALLF0(unit_first_on_tile);
}

/* ---- Nations and players ---- */

static inline uint16_t nation_record(int16_t nation)
{
    return (uint16_t)(EUROPEAN_NATIONS + nation * EUROPEAN_NATION_SIZE);
}
static inline uint16_t nation_field(int16_t nation, uint16_t field) { return (uint16_t)(nation_record(nation) + field); }
static inline uint16_t player_record(int16_t nation) { return (uint16_t)(PLAYERS + nation * PLAYER_SIZE); }
static inline int is_human_player(int16_t nation)
{
    return data_byte((uint16_t)(PLAYERS + nation * PLAYER_SIZE + PLAYER_CONTROL)) == 0;
}
static inline int is_human_european(int16_t nation) { return nation < EUROPEAN_NATION_COUNT && is_human_player(nation); }
static inline int any_human_player(void)
{
    for (int16_t nation = 0; nation < EUROPEAN_NATION_COUNT; nation++)
        if (is_human_player(nation))
            return 1;
    return 0;
}
static inline int16_t playing_nation(void) { return (int16_t)data_word(PLAYING_NATION); }
static inline int header_flag(uint16_t flag) { return (data_word(HEADER_FLAGS) & flag) != 0; }
static inline int independence_declared(void) { return data_byte(HEADER_FLAGS) & HEADER_FLAG_INDEPENDENCE; }
static inline int32_t gold_of_nation(int16_t nation)
{
    return data_long((uint16_t)(nation_record(nation) + EUROPEAN_NATION_GOLD));
}
static inline void set_gold_of_nation(int16_t nation, int32_t gold)
{
    set_data_long((uint16_t)(nation_record(nation) + EUROPEAN_NATION_GOLD), gold);
}
static inline uint16_t selected_nation_record(void) { return data_word(SELECTED_EUROPEAN_NATION_RECORD); }
static inline uint8_t selected_nation_byte(uint16_t field) { return data_byte((uint16_t)(selected_nation_record() + field)); }
static inline int32_t selected_nation_gold(void) { return data_long((uint16_t)(selected_nation_record() + EUROPEAN_NATION_GOLD)); }
static inline void selected_nation_add_gold(int32_t v) { set_data_long((uint16_t)(selected_nation_record() + EUROPEAN_NATION_GOLD), selected_nation_gold() + v); }
static inline uint8_t nation_statistic(uint16_t array, int16_t nation) { return data_byte((uint16_t)(array + nation)); }
/* The units of a type a nation has built (19 bytes per nation: the European units' types). */
static inline uint8_t nation_unit_type_count(int16_t nation, int type)
{
    return data_byte((uint16_t)(NATION_UNIT_TYPE_COUNTS + nation * 19 + type));
}
static inline uint8_t region_byte(uint16_t table, int16_t nation, int16_t region) { return data_byte((uint16_t)(table + nation * 16 + region)); }
static inline int has_father(int16_t nation, int16_t father)
{
    return CALLF(nation_has_founding_father, U16(nation), U16(father)) != 0;
}
static inline uint16_t adjective(int16_t nation) { return CALLF(nation_adjective, U16(nation)); }
static inline uint16_t people_name(int16_t nation) { return CALLF(nation_people_name, U16(nation)); }

/* ---- Colonies, cargo and jobs ---- */

static inline uint16_t colony_record(int16_t colony) { return (uint16_t)(COLONIES + colony * COLONY_SIZE); }
static inline uint8_t colony_byte(int16_t colony, uint16_t field)
{
    return data_byte((uint16_t)(colony_record(colony) + field));
}
static inline uint16_t selected_colony(void) { return data_word(SELECTED_COLONY_RECORD); }
static inline uint16_t selected_colony_field(uint16_t field) { return (uint16_t)(data_word(SELECTED_COLONY_RECORD) + field); }
static inline uint8_t selected_colony_byte(uint16_t field) { return data_byte((uint16_t)(selected_colony() + field)); }
static inline void set_selected_colony_byte(uint16_t field, uint8_t value)
{
    set_data_byte((uint16_t)(selected_colony() + field), value);
}
static inline int8_t selected_colony_population(void) { return (int8_t)selected_colony_byte(COLONY_POPULATION); }
/* The selected colony's goods: a word per cargo. */
static inline uint16_t selected_colony_goods_field(int16_t cargo) { return (uint16_t)(selected_colony() + COLONY_GOODS + 2 * cargo); }
static inline int16_t selected_colony_goods(int16_t cargo) { return (int16_t)data_word(selected_colony_goods_field(cargo)); }
static inline void set_selected_colony_goods(int16_t cargo, int amount) { set_data_word(selected_colony_goods_field(cargo), (uint16_t)amount); }
/* The selected colony's production of a cargo (selected_colony_compute_production). */
static inline int16_t production_of(int16_t cargo) { return (int16_t)data_word((uint16_t)(PRODUCTION + 2 * cargo)); }
static inline uint16_t cargo_name(int16_t cargo) { return data_word((uint16_t)(CARGO_NAMES + 2 * cargo)); }
static inline int16_t buy_price(int16_t cargo) { return (int16_t)CALLF(european_market_buy_price, U16(cargo)); }
static inline uint16_t job_name_index(int16_t job) { return data_word((uint16_t)(JOBS + job * JOB_SIZE + JOB_NAME)); }
static inline uint16_t job_expert_name(int16_t job) { return data_word((uint16_t)(JOBS + job * JOB_SIZE + JOB_EXPERT_NAME)); }
static inline FarPointer selected_route(void) { return data_far_pointer(SELECTED_TRADE_ROUTE); }
static inline uint8_t route_stop_count(void) { return far_byte(selected_route(), TRADE_ROUTE_STOP_COUNT); }

/* ---- The natives ---- */

static inline uint16_t selected_tribe_record(void) { return data_word(SELECTED_TRIBE_RECORD); }
static inline uint16_t selected_tribe_field(uint16_t field) { return (uint16_t)(data_word(SELECTED_TRIBE_RECORD) + field); }
/* The selected village's and tribe's records (village_select, tribe_select). */
static inline uint16_t selected_village(void) { return data_word(SELECTED_VILLAGE_RECORD); }
static inline uint16_t selected_village_alarm_field(int16_t nation) { return (uint16_t)(selected_village() + VILLAGE_ALARM + nation * 2); }
static inline int16_t alarm_of(int16_t nation) { return (int16_t)CALLF(tribe_alarm, data_word(SELECTED_TRIBE), U16(nation)); }
static inline void change_selected_tribe_alarm(int16_t nation, int16_t change)
{
    CALLF(tribe_change_alarm, data_word(SELECTED_TRIBE), U16(nation), U16(change), 0);
}

/* ---- The map ---- */

static inline int16_t map_width(void) { return (int16_t)data_word(MAP_WIDTH); }
static inline int16_t map_height(void) { return (int16_t)data_word(MAP_HEIGHT); }
static inline int8_t direction_dx(int d) { return (int8_t)data_byte((uint16_t)(DIRECTION_DX + d)); }
static inline int8_t direction_dy(int d) { return (int8_t)data_byte((uint16_t)(DIRECTION_DY + d)); }
static inline uint16_t cursor_x(void) { return data_word(CURSOR_X); }
static inline uint16_t cursor_y(void) { return data_word(CURSOR_Y); }
static inline uint8_t region_at(int16_t x, int16_t y) { return (uint8_t)CALLF(map_region, U16(x), U16(y)); }
static inline int water_tile(int16_t x, int16_t y) { return CALLF(map_is_water, U16(x), U16(y)) != 0; }
/* Terrain types (map_terrain_type). */
static inline int is_water_type(uint16_t type) { return type == TERRAIN_OCEAN || type == TERRAIN_SEA_LANE; }
static inline int is_forested(int16_t type) { return type >= TERRAIN_FIRST_FORESTED && type < TERRAIN_ARCTIC; }
/* The world options of a new game (a word each: the land mass, the temperature, ...). */
static inline int16_t world_option(int16_t option) { return (int16_t)data_word((uint16_t)(WORLD_OPTIONS + 2 * option)); }

/* ---- Messages, texts and the screen ---- */

static inline FarPointer load_game_message(uint16_t section)
{
    AX = section;
    BX = GAME_TEXT_FILE;
    DX = 0;
    CALLF0(message_load);
    return far_pointer(DX, AX);
}
static inline void add_message_line(FarPointer message, FarPointer text, uint16_t line)
{
    CALLF(message_add_element, message.offset, message.segment, text.offset, text.segment, line);
}
static inline FarPointer table_string(uint16_t index)
{
    CALLF(string_table_entry_far, index);
    return far_pointer_result();
}
static inline void set_table_string(uint16_t slot, uint16_t index) { CALLF(message_set_table_string, slot, index); }
static inline void set_message_number(uint16_t slot, int32_t number)
{
    CALLF(message_set_number, slot, (uint16_t)number, (uint16_t)((uint32_t)number >> 16));
}
static inline void set_message_int16(uint16_t slot, int16_t number)
{
    CALLF(message_set_number, slot, U16(number), number < 0 ? 0xffff : 0);
}
static inline uint16_t show_advisor(uint16_t section, uint16_t advisor)
{
    return CALLF(message_show_with_advisor, section, advisor);
}
static inline int16_t show_with_advisor(uint16_t section, uint16_t advisor)
{
    return (int16_t)CALLF(message_show_with_advisor, section, advisor);
}
static inline void text_clear(uint16_t text) { WB(SS, text, 0); }
static inline void text_table_string(uint16_t text, uint16_t index)
{
    call_far_function(text_append_table_string, 2, text, index);
}
static inline void append_number(uint16_t text, uint16_t value) { call_far_function(text_append_number, 3, text, SS, value); }
/* The tiny font's height (its first byte). */
static inline uint8_t tiny_font_height(void) { return far_byte(data_far_pointer(TINY_FONT), 0); }
static inline int16_t tiny_text_width_of(uint16_t text)
{
    FarPointer font = data_far_pointer(TINY_FONT);
    AX = 0;
    return (int16_t)call_far_function_popping(font_text_width, 4, text, SS, font.offset, font.segment);
}
/* The colours of the texts (the Colonizopedia's, the reports'). */
static inline uint8_t text_colour(void) { return data_byte(TEXT_COLOR_DEFAULT); }
static inline uint8_t highlight_colour(void) { return data_byte(TEXT_COLOR_HIGHLIGHT); }
static inline int status_visible(void) { return data_byte(STATUS_VISIBLE) != 0; }
/* What is under a part of the screen: the picture (screen_restore_background). */
static inline void restore_background(int16_t x, int16_t y, int16_t width, int16_t height)
{
    call_far_function(screen_restore_background, 4, (uint16_t)x, (uint16_t)y, (uint16_t)width, (uint16_t)height);
}
static inline int mouse_in(int16_t x, int16_t y, int16_t width, int16_t height)
{
    return call_far_function(mouse_in_rectangle, 4, (uint16_t)x, (uint16_t)y, (uint16_t)width, (uint16_t)height) != 0;
}
/* Whether Alt is held (the BIOS's keyboard flags at 0040:0017, bit 3). */
static inline uint16_t alt_down(void) { return (uint16_t)(RB(0x40, 0x17) & 8); }
/* An index moved past either end of 0 .. count - 1 to the other (wrap_index). */
static inline uint16_t wrap(int16_t index, int16_t count) { return CALLF(wrap_index, U16(index), U16(count)); }

/* ---- The rest ---- */

static inline int16_t abs16(int16_t value) { return value > 0 ? value : (int16_t)-value; }
static inline int16_t quarter_of(int16_t percent) { return (int16_t)CALLF(percent_quarter, U16(percent)); }
static inline int16_t random_number(int16_t low, int16_t high)
{
    return (int16_t)CALLF(random_between, U16(low), U16(high));
}
static inline int16_t random_up_to(int16_t high) { return (int16_t)CALLF(random_between, 0, U16(high)); }
static inline int32_t clock_now(void)
{
    uint16_t low = call_far_function(clock_ticks, 0);
    return (int32_t)(low | (uint32_t)DX << 16);
}
static inline void free_memory(FarPointer block)
{
    call_far_function_popping(memory_free, 2, block.offset, block.segment);
}
static inline FarPointer load_sheet_into_arena(uint16_t name)
{
    AX = 0;
    BX = name;
    call_far_function(sprite_arena_load_sheet, 0);
    return far_pointer_result();
}
static inline void sound_effect(uint16_t command)
{
    AX = command;
    CALLF0(sound_command);
}
/* 20ba: a drum note's digitized sound. */
static inline uint16_t drum_sound(uint8_t note)
{
    return note < 0x25 ? 4 : note < 0x2a ? 3 : note < 0x32 ? 2 : note < 0x37 ? 1 : 0;
}
static inline void goto_debug(uint16_t format, int16_t a, int16_t b, int16_t c)
{
    CALLF(debug_warning, format, U16(a), U16(b), U16(c));
}

#endif
