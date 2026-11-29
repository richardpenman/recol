/* The game's names and rules from NAMES.TXT (and a few from LABELS.TXT and PEDIA.TXT), read once
 * at the start (overlay 26, segment 011e): the seasons, the terrain types, the goods, the units,
 * the buildings, the nations and the tribes, the founding fathers, the colours ... Most become
 * string table indices in tables of the data segment. buildings_init then links the levels of the
 * buildings (house, shop, factory) and sets what Europe sells. */
#include "start.h"


/* ---- the text file ---- */

static uint16_t open_section(uint16_t file, uint16_t section) { return CF(text_file_open_section, file, section); }
static uint16_t read_line(void) { return CF0(text_file_read_line); }
static uint16_t read_number(void) { return CF0(text_file_read_number); }
static uint16_t read_field(void) { return CF0(text_file_read_field); }
/* The next field / the whole next line, into the string table: its index. */
static uint16_t read_field_name(void) { return CF0(text_file_read_field_to_string_table); }
static uint16_t read_line_name(void) { return CF0(text_file_read_line_to_string_table); }

/* A line's first field into the string table, at the n-th word of a table. */
static void read_names(uint16_t table, int count)
{
    for (int i = 0; i < count; i++) {
        read_line();
        set_data_word(U(table + 2 * i), read_field_name());
    }
}
/* Whole lines into the string table. */
static void read_line_names(uint16_t table, int count)
{
    for (int i = 0; i < count; i++)
        set_data_word(U(table + 2 * i), read_line_name());
}
/* The numbers of the rest of a line into the bytes of a record. */
static void read_bytes(uint16_t record, const uint8_t *fields, int count)
{
    for (int i = 0; i < count; i++)
        set_data_byte(U(record + fields[i]), (uint8_t)read_number());
}

/* ---- a terrain type ---- */

/* Its name, then the numbers of its record (TERRAIN_TYPES, 16 bytes): four bytes, then what the
 * tile yields of each of 9 goods (the byte at +6 is worked out by names_load). */
static void read_terrain_type(uint16_t type)
{
    uint16_t record = U(TERRAIN_TYPES + type * TERRAIN_TYPE_SIZE);
    read_line();
    set_data_word(record, read_field_name());
    static const uint8_t fields[] = {2, 3, 4, 5};
    read_bytes(record, fields, 4);
    for (int i = 0; i < 9; i++)
        set_data_byte(U(record + TERRAIN_TYPE_YIELDS + i), (uint8_t)read_number());
}

static void names_read_terrain_type_body(void) /* void (int type) */
{
    PUSH(BP);
    BP = SP;
    save_si_di();
    read_terrain_type(frame_arg(0));
    restore_si_di();
    frame_leave();
    start_return_void();
}
LIFTED_FAR(names_read_terrain_type) { names_read_terrain_type_body(); }
LIFTED_FAR(names_read_terrain_type_alias) { names_read_terrain_type_body(); }  /* (the same code reached from segment 0) */

/* ---- NAMES.TXT ---- */

static void names_load_body(void)
{
    enum { POINTER_SEGMENT = 0x0c, POINTER = 0x0e, BEST = 0x0a, I = 0x08, NATION = 0x06, CARGO = 0x04 };
    frame_enter(0xe);
    save_si_di();
    CF(string_table_create, STRING_TABLE_SIZE, 0);

    open_section(NAMES_TEXT_FILE, NAMES_SEASONS_SECTION);
    read_names(SEASON_NAMES, 2);
    /* the terrain types: 8 unforested, the 8 forested ones (copied again after the 8 arctic and
     * water ones' places), then 5 others (arctic, ocean, sea lane, mountains, hills) */
    open_section(0, NAMES_UNFORESTED_SECTION);
    for (uint16_t i = 0; i < 8; i++)
        CF(names_read_terrain_type, i);
    open_section(0, NAMES_FORESTED_SECTION);
    for (uint16_t i = 0; i < 8; i++) {
        CF(names_read_terrain_type, U(i + 8));
        for (uint16_t b = 0; b < TERRAIN_TYPE_SIZE; b++)
            set_data_byte(U(TERRAIN_TYPES + (i + 16) * TERRAIN_TYPE_SIZE + b),
                          data_byte(U(TERRAIN_TYPES + (i + 8) * TERRAIN_TYPE_SIZE + b)));
    }
    open_section(0, NAMES_OTHER_SECTION);
    for (uint16_t i = 0; i < 5; i++)
        CF(names_read_terrain_type, U(i + TERRAIN_ARCTIC));
    open_section(0, NAMES_OTHER_NAMES_SECTION);
    read_names(OTHER_NAMES, 5);
    /* the special resources: a name and their tiles' worth */
    open_section(0, NAMES_RESOURCE_SECTION);
    for (int i = 0; i < 14; i++) {
        read_line();
        set_data_word(U(RESOURCE_NAMES + 2 * i), read_field_name());
        set_data_byte(U(RESOURCE_TILE_VALUES + i), (uint8_t)read_number());
    }
    /* the Europeans: their countries (and colours), nationalities, abbreviations, home ports,
     * their colonies' and leaders' names (the leaders' traits) */
    open_section(0, NAMES_COUNTRY_SECTION);
    for (int i = 0; i < 4; i++) {
        read_line();
        set_data_word(U(COUNTRY_NAMES + 2 * i), read_field_name());
        set_data_byte(U(NATION_COLORS + i), (uint8_t)read_number());
    }
    open_section(0, NAMES_NATIONALITY_SECTION);
    read_line_names(NATIONALITY_NAMES, 4);
    open_section(0, NAMES_NATION_ABBREVIATION_SECTION);
    read_line_names(NATION_ABBREVIATIONS, 4);
    open_section(0, NAMES_HOME_PORT_SECTION);
    read_line_names(HOME_PORT_NAMES, 4);
    open_section(0, NAMES_COLONY_NAME_SECTION);
    for (int i = 0; i < 4; i++)
        CF(crt_far_strcpy, U(PLAYERS + i * PLAYER_SIZE + PLAYER_COUNTRY_NAME), DS, read_line(), DS);
    open_section(0, NAMES_LEADER_NAME_SECTION);
    for (int i = 0; i < 4; i++) {
        read_line();
        CF(crt_far_strcpy, U(PLAYERS + i * PLAYER_SIZE), DS, read_field(), DS);
        static const uint8_t traits[] = {0, 1, 2};
        read_bytes(U(LEADER_TRAITS + 3 * i), traits, 3);
    }
    open_section(0, NAMES_MISSION_SECTION);
    read_line_names(MISSION_NATION_NAMES, 4);
    open_section(0, NAMES_DIFFICULTY_SECTION);
    read_line_names(DIFFICULTY_NAMES, 5);
    open_section(0, NAMES_CLASS_SECTION);
    for (int i = 0; i < 8; i++) {
        read_line();
        set_data_word(U(UNIT_CLASSES + 4 * i), read_field_name());
        set_data_word(U(UNIT_CLASSES + 4 * i + 2), read_number());
    }
    /* the buildings: name, cost in hammers, tools, size, the colonists it needs, upkeep */
    open_section(0, NAMES_BUILDING_SECTION);
    for (int i = 0; i < BUILDING_COUNT; i++) {
        uint16_t record = U(BUILDINGS + i * BUILDING_SIZE);
        read_line();
        set_data_word(U(record + BUILDING_NAME), read_field_name());
        set_data_word(U(record + BUILDING_COST), read_number());
        static const uint8_t fields[] = {BUILDING_TOOLS, BUILDING_SIZE_CLASS, BUILDING_MINIMUM_POPULATION, BUILDING_UPKEEP};
        read_bytes(record, fields, 4);
    }
    /* where each nation's units bought in Europe land (the line's first field is skipped) */
    open_section(0, NAMES_SCENARIO_SECTION);
    read_line();
    read_field();
    for (int nation = 0; nation < 4; nation++) {
        uint16_t record = U(EUROPEAN_NATIONS + nation * EUROPEAN_NATION_SIZE);
        static const uint8_t fields[] = {EUROPEAN_NATION_LANDING_X, EUROPEAN_NATION_LANDING_Y};
        read_bytes(record, fields, 2);
    }
    /* the jobs: names, skill, an expert's price */
    open_section(0, NAMES_JOB_SECTION);
    for (int i = 0; i < 0x1c; i++) {
        uint16_t record = U(JOBS + i * JOB_SIZE);
        read_line();
        set_data_word(U(record + JOB_NAME), read_field_name());
        set_data_word(U(record + JOB_EXPERT_NAME), read_field_name());
        set_data_word(U(record + JOB_SKILL), read_number() & 0xff);
        set_data_word(U(record + JOB_EXPERT_PRICE), read_number());
    }
    /* the goods: names, and for the first 16 their market's numbers */
    open_section(0, NAMES_CARGO_SECTION);
    for (int i = 0; i < 20; i++) {
        read_line();
        set_data_word(U(CARGO_NAMES + 2 * i), read_field_name());
        if (i < 16) {
            static const uint8_t fields[] = {0, 1, 2, 3, 4, 5, 6, 7, 8};
            read_bytes(U(MARKET_INITIAL_PRICE_LOW + i * MARKET_RECORD_SIZE), fields, 9);
        }
    }
    /* each terrain type's best yield: what it yields of a cargo times the cargo's ... (the
     * market's second number), the most of cargos 1 to 8 */
    for (int type = 0; type < 0x1d; type++) {
        int16_t best = 0;
        for (int cargo = 1; cargo < 9; cargo++) {
            int16_t value = (int16_t)((int8_t)data_byte(U(MARKET_INITIAL_PRICE_HIGH + cargo * MARKET_RECORD_SIZE)) *
                                      data_byte(U(TERRAIN_TYPES + type * TERRAIN_TYPE_SIZE + TERRAIN_TYPE_YIELDS + cargo)));
            if (value > best)
                best = value;
        }
        slw(BEST, best);
        set_data_byte(U(TERRAIN_TYPES + type * TERRAIN_TYPE_SIZE + TERRAIN_TYPE_BEST_YIELD), (uint8_t)best);
    }
    /* the unit types */
    open_section(0, NAMES_UNIT_SECTION);
    for (int i = 0; i < 0x17; i++) {
        uint16_t record = U(UNIT_TYPES + i * UNIT_TYPE_SIZE);
        read_line();
        set_data_word(U(record + UNIT_TYPE_NAME), read_field_name());
        set_data_byte(U(record + UNIT_TYPE_ICON), (uint8_t)read_number());
        set_data_byte(U(record + UNIT_TYPE_MOVES), (uint8_t)(read_number() * 3));
        static const uint8_t fields[] = {UNIT_TYPE_ATTACK, UNIT_TYPE_COMBAT, UNIT_TYPE_CARGO, UNIT_TYPE_TRANSPORT_SIZE,
                                         UNIT_TYPE_COST, UNIT_TYPE_TOOLS, UNIT_TYPE_GUNS, UNIT_TYPE_HULL};
        read_bytes(record, fields, 8);
        set_data_byte(U(record + UNIT_TYPE_AI_ROLES), (uint8_t)CF0(text_file_read_binary_number));
    }
    /* the orders: a name and its key (the second field's first letter after the spaces) */
    open_section(NAMES_TEXT_FILE, NAMES_ORDERS_SECTION);
    for (int i = 0; i < 13; i++) {
        read_line();
        set_data_word(U(ORDER_NAMES + 2 * i), read_field_name());
        slw(POINTER, read_field());
        slw(POINTER_SEGMENT, DS);
        while (data_byte(lw(POINTER)) && data_byte(lw(POINTER)) == ' ')
            lw_add(POINTER, 1);
        set_data_byte(U(ORDER_LETTERS + i), data_byte(lw(POINTER)));
    }
    open_section(0, NAMES_ACTIONS_SECTION);
    read_line_names(VILLAGE_ACTION_LABELS, 10);
    open_section(0, NAMES_VALUES_SECTION);
    read_line_names(VALUE_NAMES, 4);
    open_section(0, NAMES_ATTITUDE_SECTION);
    read_line_names(ATTITUDE_NAMES, 5);
    open_section(0, NAMES_ATTITUDINAL_SECTION);
    read_line_names(ATTITUDINAL_NAMES, 5);
    /* the tribes' levels (3 names each) */
    open_section(0, NAMES_LEVELS_SECTION);
    for (int i = 0; i < 5; i++) {
        read_line();
        for (int n = 0; n < 3; n++)
            set_data_word(U(TRIBE_LEVEL_NAMES + 6 * i + 2 * n), read_field_name());
    }
    /* the tribes: 3 names, a number skipped and their colour */
    open_section(0, NAMES_TRIBES_SECTION);
    for (int i = 0; i < 8; i++) {
        read_line();
        for (int n = 0; n < 3; n++)
            set_data_word(U(TRIBE_NAMES + TRIBE_NAMES_SIZE * i + 2 * n), read_field_name());
        read_number();
        set_data_byte(U(NATION_COLORS + 4 + i), (uint8_t)read_number());
    }
    /* the founding fathers' categories, and the fathers */
    open_section(0, NAMES_FOUNDING_SECTION);
    read_line_names(FATHER_CATEGORY_NAMES, 6);
    open_section(0, NAMES_FATHERS_SECTION);
    for (int i = 0; i < 25; i++) {
        read_line();
        set_data_word(U(FATHERS + 6 * i), read_field_name());
        static const uint8_t fields[] = {2, 3, 4, 5};
        read_bytes(U(FATHERS + 6 * i), fields, 4);
    }
    /* the colours (unchanged if the section is missing) */
    if (!open_section(0, NAMES_COLORS_SECTION)) {
        read_line();
        static const uint8_t fields[] = {0, 1, 2, 3, 4, 5, 7, 8, 9};
        read_bytes(GAME_COLORS, fields, 9);
    }
    /* LABELS.TXT */
    open_section(LABELS_TEXT_FILE, LABELS_INFO_SECTION);
    read_line_names(INFO_LABELS, 4);
    open_section(0, LABELS_MISC_SECTION);
    read_line_names(LABEL_WORDS, 0xdd);
    open_section(0, LABELS_ROUTE_SECTION);
    read_line_names(ROUTE_LABELS, 9);
    open_section(0, LABELS_COLONY_MISC_SECTION);
    read_line_names(COLONY_MISC_LABELS, 3);
    open_section(0, LABELS_COLONY_TITLE_SECTION);
    read_line_names(COLONY_TITLE_LABELS, 10);
    open_section(0, LABELS_COLONY_MESSAGE_SECTION);
    read_line_names(COLONY_MESSAGE_LABELS, 0x13);
    open_section(0, LABELS_EUROPE_SECTION);
    read_line_names(EUROPE_BUTTON_LABELS, 3);
    /* PEDIA.TXT: the concepts, their number first */
    open_section(PEDIA_TEXT_FILE_2, PEDIA_MISCELLANEOUS_SECTION);
    read_line();
    set_data_word(PEDIA_MISC_COUNT, CF(crt_atoi, TEXT_FILE_LINE));
    for (int16_t i = 0; i < (int16_t)data_word(PEDIA_MISC_COUNT); i++)
        set_data_word(U(PEDIA_MISC_NAMES + 2 * i), read_line_name());
    restore_si_di();
    frame_leave();
}

LIFTED_FAR(names_load) /* void (void) */
{
    names_load_body();
    start_return_void();
}
LIFTED_FAR(names_load_alias) /* (the same code reached from segment 0) */
{
    names_load_body();
    start_return_void();
}

/* ---- the buildings and the purchases ---- */

/* A building's levels: the previous (DX) and next (argument) buildings, its family (argument; the
 * family's slot layout is the building's size) and the byte at +2 (BL). */
static void set_building_levels(void)
{
    uint16_t building = AX, previous = DX, bl = BX & 0xff;
    uint16_t family = arg_far(0), next = arg_far(1);
    uint16_t record = U(BUILDINGS + building * BUILDING_SIZE);
    set_data_byte(U(record + BUILDING_PREVIOUS_LEVEL), (uint8_t)previous);
    set_data_byte(U(record + BUILDING_UNKNOWN_02), (uint8_t)bl);
    set_data_byte(U(record + BUILDING_NEXT_LEVEL), (uint8_t)next);
    set_data_byte(U(record + BUILDING_FAMILY), (uint8_t)family);
    uint8_t size = data_byte(U(record + BUILDING_SIZE_CLASS));
    set_data_byte(U(BUILDING_SLOT_LAYOUTS + family), size);
    AX = (uint16_t)((family & 0xff00) | size);
    BX = family;
    CX = family;
    DX = building;
}
LIFTED_FAR_POPPING(building_set_levels, 4) /* void (int building in AX, int previous in DX, BL, int family, int next) */
{
    set_building_levels();
    start_return_void();
}
LIFTED_FAR_POPPING(building_set_levels_alias, 4)
{
    set_building_levels();
    start_return_void();
}

/* What Europe sells: purchase n (argument) is a unit type (DX) at a price (BX), with two bytes
 * (arguments); AL goes into the byte before the record. */
static void set_purchase(void)
{
    uint16_t n = arg_far(0), type = DX, price = BX;
    uint16_t record = U(PURCHASES + n * PURCHASE_SIZE);
    set_data_byte(U(record - 1), (uint8_t)AX);
    set_data_byte(U(record + PURCHASE_UNIT_TYPE), (uint8_t)type);
    set_data_byte(U(record + 1), (uint8_t)arg_far(2));
    set_data_word(U(record + PURCHASE_PRICE), price);
    set_data_byte(U(record + 2), (uint8_t)arg_far(1));
    AX = (uint16_t)((price & 0xff00) | (arg_far(1) & 0xff));
    CX = type;
    DX = n;
}
LIFTED_FAR_POPPING(cargo_set_attributes, 6) /* void (AL, int unit_type in DX, int price in BX, int n, int a, int b) */
{
    set_purchase();
    start_return_void();
}
LIFTED_FAR_POPPING(cargo_set_attributes_alias, 6)
{
    set_purchase();
    start_return_void();
}

static void init_buildings(void)
{
    /* the buildings in families of levels: {building, previous, family, next} */
    static const int8_t levels[][4] = {
        {0, -1, 0, 1}, {1, 0, 0, 2}, {2, 1, 0, -1},             /* stockade, fort, fortress */
        {3, -1, 1, 4}, {4, 3, 1, 5}, {5, 4, 1, -1},             /* armory ... */
        {6, -1, 2, 7}, {7, 6, 2, 8}, {8, 7, 2, -1},             /* docks ... */
        {9, -1, 3, -1}, {10, 9, 3, 11}, {11, 10, 3, -1}, {0x1e, 11, 3, 0x1f}, {0x1f, 0x1e, 3, -1},
        {12, -1, 4, 13}, {13, 12, 4, 14}, {14, 13, 4, -1},
        {15, -1, 5, 16}, {16, 15, 5, -1}, {17, -1, 5, -1},
        {18, -1, 6, -1},
        {19, -1, 7, 20}, {20, 19, 7, -1},
        {21, -1, 8, 22}, {22, 21, 8, 23}, {23, 22, 8, -1},
        {24, -1, 9, 25}, {25, 24, 9, 26}, {26, 25, 9, -1},
        {27, -1, 10, 28}, {28, 27, 10, 29}, {29, 28, 10, -1},
        {32, -1, 11, 33}, {33, 32, 11, 34}, {34, 33, 11, -1},
        {35, -1, 12, 36}, {36, 35, 12, -1},
        {37, -1, 13, 38}, {38, 37, 13, -1},
        {39, -1, 14, 40}, {40, 39, 14, 41}, {41, 40, 14, -1},
    };
    for (unsigned i = 0; i < sizeof levels / sizeof levels[0]; i++) {
        AX = (uint16_t)levels[i][0];
        DX = (uint16_t)(int16_t)levels[i][1];
        BX = 0xffff;
        call_far_function_popping(building_set_levels, 2, (uint16_t)levels[i][2], (uint16_t)(int16_t)levels[i][3]);
    }
    /* what Europe sells: {unit type, price, the two bytes} */
    static const uint16_t purchases[][4] = {
        {0x0b, 500, 0xffff, 2}, {0x0d, 1000, 0xffff, 2}, {0x0e, 2000, 0xffff, 4},
        {0x0f, 3000, 0xffff, 6}, {0x10, 2000, 0xffff, 3}, {0x11, 5000, 0xffff, 8},
    };
    for (uint16_t i = 0; i < 6; i++) {
        AX = 0;
        DX = purchases[i][0];
        BX = purchases[i][1];
        call_far_function_popping(cargo_set_attributes, 3, i, purchases[i][2], purchases[i][3]);
    }
}

LIFTED_FAR(buildings_init) /* void (void) */
{
    init_buildings();
    start_return_void();
}
