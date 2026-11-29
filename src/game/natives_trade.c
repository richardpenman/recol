/* The natives' trade (overlay 12): what a village has to sell and wants to buy. */
#include "natives.h"

static int16_t supply(int cargo) { return (int16_t)data_word((uint16_t)(VILLAGE_CARGO_SCORES + cargo * 2)); }
static void set_supply(int cargo, int16_t value) { set_data_word((uint16_t)(VILLAGE_CARGO_SCORES + cargo * 2), (uint16_t)value); }
static int16_t demand(int cargo) { return (int16_t)data_word((uint16_t)(VILLAGE_CARGO_DEMAND + cargo * 2)); }
static void set_demand(int cargo, int16_t value) { set_data_word((uint16_t)(VILLAGE_CARGO_DEMAND + cargo * 2), (uint16_t)value); }

/* Half the value, rounded to an even number towards zero. */
static int16_t half_even(int16_t value)
{
    int16_t sign = value < 0 ? -1 : 0;
    int16_t magnitude = (int16_t)((value ^ sign) - sign);
    magnitude = (int16_t)(magnitude >> 2);
    return (int16_t)(((magnitude ^ sign) - sign) << 1);
}

/* The selected village's goods: what it has (VILLAGE_CARGO_SCORES) and wants
 * (VILLAGE_CARGO_DEMAND), from the land around it that no colony works (forests give furs and
 * game, open land crops, hills ore, mountains silver), its people, its tribe's level, muskets and
 * horses; a capital wants more; the goods the tribe traded lately weigh on both. The debug flag 4
 * lists them on the screen and waits for a key. */
static void selected_village_compute_trade_values_body(void)
{
    uint8_t worked[25];
    int16_t hills = 0, mountains = 0, forest_kind = 0, poor_forests = 0, rich_forests = 0, food = 0;
    int16_t game = 0, land = 0, sugar = 0, water = 0, cotton = 0, tobacco = 0, plains = 0;
    for (int i = 0; i < 25; i++)
        worked[i] = 0;
    /* the colonies' worked tiles (counted where they would be around the colony) */
    for (int16_t colony = 0; colony < (int16_t)data_word(COLONY_COUNT); colony++) {
        CALLF(colony_select, U16(colony));
        for (int16_t i = 0; i < 5; i++)
            for (int16_t j = 0; j < 5; j++) {
                uint16_t village = selected_village(), record = data_word(SELECTED_COLONY_RECORD);
                int16_t y = (int16_t)(data_byte((uint16_t)(village + VILLAGE_Y)) - data_byte((uint16_t)(record + COLONY_Y)) + i);
                int16_t x = (int16_t)(data_byte((uint16_t)(village + VILLAGE_X)) - data_byte((uint16_t)(record + COLONY_X)) + j);
                if (!CALLF(map_is_inner_tile, U16(x - 2), U16(y - 2)))
                    continue;
                if (x < 0 || x >= 5 || y < 0 || y >= 5)
                    continue;
                if (!(j == 2 && i == 2) && (int8_t)CALLF(selected_colony_tile_worker, U16(j), U16(i)) < 0)
                    continue;
                worked[i * 5 + j] = 1;
            }
    }
    /* the land around the village */
    uint16_t village = selected_village();
    for (int16_t y = (int16_t)(data_byte((uint16_t)(village + VILLAGE_Y)) - 2);
         data_byte((uint16_t)(village + VILLAGE_Y)) + 2 >= y; y++)
        for (int16_t x = (int16_t)(data_byte((uint16_t)(village + VILLAGE_X)) - 2);
             data_byte((uint16_t)(village + VILLAGE_X)) + 2 >= x; x++) {
            if (!CALLF(map_is_inner_tile, U16(x), U16(y)))
                continue;
            int16_t index = (int16_t)((y - data_byte((uint16_t)(village + VILLAGE_Y)) + 2) * 5 +
                                      (x - data_byte((uint16_t)(village + VILLAGE_X)) + 2));
            if (worked[index])
                continue;
            int16_t terrain = (int16_t)CALLF(map_terrain_type, U16(x), U16(y));
            if (terrain == 0x1b)
                hills++;
            if (terrain == 0x1c)
                mountains++;
            if (terrain == 0x18)
                plains = (int16_t)(plains + 4);
            if (terrain >= 8 && terrain < 0x18) {
                /* forests */
                food++;
                if (terrain < 0x10)
                    forest_kind = (int16_t)(terrain - 8);
                else
                    forest_kind = (int16_t)(terrain - 0x10);
                if (forest_kind < 3) {
                    poor_forests++;
                    plains = (int16_t)(plains + 2);
                    continue;
                }
                rich_forests++;
                game++;
                if (forest_kind == 5)
                    sugar = (int16_t)(sugar + 2);
                if (forest_kind == 4)
                    tobacco = (int16_t)(tobacco + 2);
                if (forest_kind == 3)
                    cotton = (int16_t)(cotton + 2);
                continue;
            }
            if (terrain == 0x19 || terrain == 0x1a) {
                /* water: fish as the tribe's level allows */
                water = (int16_t)(water + selected_tribe_byte(TRIBE_LEVEL) + 1);
                while (water >= 3) {
                    food = (int16_t)(food + 2);
                    water = (int16_t)(water - 3);
                }
                continue;
            }
            if (terrain >= 8)
                continue;
            if (terrain == 5)
                sugar = (int16_t)(sugar + 4);
            if (terrain == 7)
                sugar = (int16_t)(sugar + 2);
            if (terrain == 4)
                tobacco = (int16_t)(tobacco + 4);
            if (terrain == 6)
                tobacco = (int16_t)(tobacco + 2);
            if (terrain == 3)
                cotton = (int16_t)(cotton + 4);
            if (terrain == 0)
                land = (int16_t)(land + 2);
            if (terrain == 2) {
                cotton++;
                food = (int16_t)(food + 2);
            }
            if (terrain > 1) {
                food = (int16_t)(food + 2);
                if (terrain < 6) {
                    food++;
                    if (!(terrain & 4))
                        plains = (int16_t)(plains + 2);
                    else
                        game = (int16_t)(game + 2);
                } else
                    land++;
            } else if (terrain == 1)
                game = (int16_t)(game + 4);
            else if (terrain == 0)
                plains = (int16_t)(plains + 3);
        }
    int16_t people = (int16_t)(selected_village_byte(VILLAGE_POPULATION) + 1);
    int16_t crowd = (int16_t)(people * people);
    for (int cargo = 0; cargo < CARGO_COUNT; cargo++) {
        set_demand(cargo, 0);
        set_supply(cargo, 0);
    }
    uint8_t level = selected_tribe_byte(TRIBE_LEVEL);
    set_supply(FOOD, (int16_t)(supply(FOOD) + (int16_t)((level + people) * food) / (int16_t)(7 - level)));
    set_demand(FOOD, (int16_t)((int16_t)(crowd << 2) >> (level > 1 ? 1 : 0)));
    if (level >= 1) {
        if (level >= 2) {
            uint8_t villages = data_byte((uint16_t)(TRIBE_VILLAGE_COUNTS + data_word(SELECTED_TRIBE)));
            int16_t divisor = villages ? villages : 1;
            set_supply(SILVER, (int16_t)((int16_t)data_word((uint16_t)(selected_tribe() + TRIBE_SILVER)) / divisor));
            int16_t silver = (int16_t)(hills << 2);
            if (level > 2)
                silver = (int16_t)(silver << 1);
            set_supply(SILVER, (int16_t)(supply(SILVER) + silver));
        }
        if (selected_tribe_byte(TRIBE_LEVEL) >= 1)
            set_supply(ORE, (int16_t)(supply(ORE) + mountains * 2 + hills + land));
    }
    int16_t lvl = selected_tribe_byte(TRIBE_LEVEL);
    set_supply(FURS, (int16_t)(supply(FURS) + (int16_t)(poor_forests * 2 + (rich_forests >> 1)) / (int16_t)(lvl + 1)));
    set_supply(COATS, half_even((int16_t)((supply(FURS) + lvl) * 2)));
    set_supply(TOBACCO, (int16_t)(supply(TOBACCO) + tobacco));
    set_supply(SUGAR, (int16_t)(supply(SUGAR) + sugar));
    set_demand(CLOTH, (int16_t)((lvl + people) * people + (game >> 1) + plains));
    set_supply(COTTON, (int16_t)(supply(COTTON) + cotton));
    set_supply(CLOTH, half_even((int16_t)((lvl + supply(COTTON)) * 2)));
    set_demand(COTTON, (int16_t)(supply(CLOTH) + game));
    set_demand(TOBACCO, (int16_t)((6 - lvl) * people + plains * 2 + 5));
    set_demand(CIGARS, (int16_t)((people * 2 - lvl + 7) * 2));
    set_demand(COATS, (int16_t)(plains * 8 + supply(FURS)));
    set_demand(RUM, (int16_t)(((lvl * 2 + people) * 2 + game) * 2));
    set_demand(TRADE_GOODS, (int16_t)((lvl + 2) * (people + 3) + 8));
    set_demand(TOOLS, (int16_t)SHL16((uint16_t)(lvl * people), (uint8_t)((uint8_t)(plains >> 1) + 1)));
    set_demand(MUSKETS, (int16_t)((7 - (int8_t)selected_tribe_byte(TRIBE_MUSKETS) - lvl) * 4));
    set_supply(HORSES, (int16_t)((int16_t)data_word((uint16_t)(selected_tribe() + TRIBE_HORSES)) /
                                 (int16_t)((data_byte((uint16_t)(TRIBE_VILLAGE_COUNTS + data_word(SELECTED_TRIBE))) >> 1) + 1)));
    set_demand(HORSES, (int16_t)((9 - (int8_t)selected_tribe_byte(TRIBE_HORSE_HERDS) - lvl) * 4));
    set_supply(MUSKETS, 0);
    for (int cargo = 0; cargo < CARGO_COUNT; cargo++)
        set_demand(cargo, (int16_t)CALLF(clamp, U16(demand(cargo)), 0, 50));
    if (selected_village_byte(VILLAGE_FLAGS) & VILLAGE_FLAGS_CAPITAL) {
        for (int cargo = 0; cargo <= 7; cargo++)
            set_demand(cargo, (int16_t)(demand(cargo) << 1));
        for (int cargo = 13; cargo <= 15; cargo++)
            set_demand(cargo, (int16_t)(demand(cargo) + (demand(cargo) >> 1)));
        for (int cargo = 7; cargo < CARGO_COUNT; cargo++)
            set_supply(cargo, (int16_t)(supply(cargo) << 1));
    }
    uint16_t text = 0;
    if (data_byte(DEBUG_FLAGS) & 4)
        text = frame_local(0x54);
    for (int cargo = 0; cargo < CARGO_COUNT; cargo++) {
        int16_t had = supply(cargo), wanted = demand(cargo);
        int16_t traded = (int16_t)data_word((uint16_t)(selected_tribe() + TRIBE_GOODS_TRADED + cargo * 2));
        if (traded > 0)
            set_demand(cargo, (int16_t)((int16_t)(-50 - traded) / 100 * 2 + wanted));
        else if (traded < 0)
            set_supply(cargo, (int16_t)(supply(cargo) + (int16_t)(traded + 50) / 100 * 2));
        if ((data_byte(DEBUG_FLAGS) & 4) && (supply(cargo) != 0 || demand(cargo) != 0)) {
            CALLF(string_table_entry_far, data_word((uint16_t)(CARGO_NAMES + cargo * 2)));
            FarPointer name = far_pointer_result();
            CALLF(crt_sprintf, text, TRADE_DEBUG_FORMAT, name.offset, name.segment, U16(supply(cargo)), U16(demand(cargo)));
            CALLF(tiny_text_draw_colored, text, SS, 1, U16((cargo + 1) << 3), 15);
        }
        int16_t has = supply(cargo);
        int16_t value = (int16_t)(supply(cargo) - (demand(cargo) >> 1));
        int16_t least = had > 0 ? 1 : 0;
        set_supply(cargo, least >= value ? least : value);
        value = (int16_t)(demand(cargo) - (has >> 1));
        least = wanted > 0 ? 1 : 0;
        set_demand(cargo, value < least ? least : value);
    }
    if (data_byte(DEBUG_FLAGS) & 4) {
        AX = 0;
        DX = 0;
        BX = 0;
        CALLF(screen_show_rectangle, 0xc8, 0x140, 0);
        CALLF0(key_read);
    }
    return_void();
}

LIFTED_FAR_CHECKED_WHEN(selected_village_compute_trade_values, !(data_byte(DEBUG_FLAGS) & 4)) /* (void) */
{
    frame_open(0xa4, 2);
    selected_village_compute_trade_values_body();
    frame_close();
}

/* ---- trading ---- */

enum {
    TRADE_WHICH_SECTION = 0x1556,   /* "TRADEWHICH" */
    BAD_CARGO_SECTION = 0x1561,     /* "BADCARGO" */
    BAD_HAGGLE_1_SECTION = 0x156a,  /* "BADHAGGLE1" */
    BAD_HAGGLE_0_SECTION = 0x157c,  /* "BADHAGGLE0" */
    BRING_SECTION = 0x1587,         /* "BRING" */
    BAD_HAGGLE_3_SECTION = 0x158d,  /* "BADHAGGLE3" */
    DEFICIT_SECTION = 0x1598,       /* "DEFICIT" */
    BUY_WHICH_SECTION = 0x15a0,     /* "BUYWHICH" */
    NOT_ENOUGH_SECTION = 0x15ae,    /* "NOTENOUGH" */
    BAD_HAGGLE_2_SECTION = 0x15b8,  /* "BADHAGGLE2" */
    PRICE_WORDS = 0x9340,           /* words: string table indices, how eager the village is (0-3) */
    LABEL_WAGON_TRAIN_HOLD = 0x2e0c,    /* LABELS.TXT words for the unit's hold (wagon, ship) */
    LABEL_SHIP_HOLD = 0x2e0e,
};

static int16_t alarm_of(int16_t nation) { return (int16_t)CALLF(tribe_alarm, data_word(SELECTED_TRIBE), U16(nation)); }
static void change_alarm(int16_t nation, int16_t change)
{
    CALLF(tribe_change_alarm, data_word(SELECTED_TRIBE), U16(nation), U16(change), 0);
}
static uint16_t cargo_name(int16_t cargo) { return data_word((uint16_t)(CARGO_NAMES + cargo * 2)); }
static int32_t gold(int16_t nation) { return ai_data_long((uint16_t)(nation_record(nation) + EUROPEAN_NATION_GOLD)); }
static void set_gold(int16_t nation, int32_t value)
{
    ai_set_data_long((uint16_t)(nation_record(nation) + EUROPEAN_NATION_GOLD), value);
}
static void sort_keys(uint16_t values, uint16_t keys)
{
    AX = 16;
    call_far_function_popping(sort_keys_with_bytes, 4, values, DS, keys, SS);
}
static uint16_t village_alarm_field(int16_t nation) { return (uint16_t)(selected_village() + VILLAGE_ALARM + nation * 2); }
static void calm_village(int16_t nation, int16_t amount, int16_t hold)
{
    uint16_t field = village_alarm_field(nation);
    int16_t alarm = (int16_t)(data_word(field) - amount);
    set_data_word(field, (uint16_t)(alarm < 0 ? 0 : alarm));
    if (hold == 100)
        set_data_word(field, 0);
}
static void clear_last_traded_demand(void)
{
    if ((int8_t)selected_village_byte(VILLAGE_LAST_SOLD) >= 0)
        set_demand((int8_t)selected_village_byte(VILLAGE_LAST_SOLD), 0);
    if ((int8_t)selected_village_byte(VILLAGE_LAST_BOUGHT) >= 0)
        set_demand((int8_t)selected_village_byte(VILLAGE_LAST_BOUGHT), 0);
}

/* A wagon train or ship trades with the village (with nation -1, the trade values are only worked
 * out): it sells a hold (the player picks it; the village refuses the goods it has plenty of or
 * just bought; the player may haggle, or give it as a gift, which calms the tribe; a computer
 * player takes the first offer, or gives when the tribe is alarmed), then, if it has room,
 * buys one of the village's goods (the player may haggle). */
static void trade(int16_t unit, int16_t village, int16_t nation, int16_t tribe_nation)
{
    int16_t cargo = -1, buying = 1, hold = 0, amount = 0, choice = 0, haggles = 0;
    int human = nation >= 0 && human_nation(nation);
    if (human && random_number(0, 3) == 0) {
        CALLF(music_set_next_mood, 5);
        if (data_word(SELECTED_TRIBE) == 0)
            CALLF(music_set_next_mood, 7);
        if (data_word(SELECTED_TRIBE) == 1)
            CALLF(music_set_next_mood, 6);
    }
    if (!is_ship_type(unit_type_of(unit)))
        set_unit_byte(unit, UNIT_AI_CARRIES, 0);
    uint16_t sell_keys = frame_local(0x96), buy_keys = frame_local(0x7a), text = frame_local(0x56);
    uint16_t section = frame_local(0xbe);
    for (int i = 0; i < 16; i++) {
        WB(SS, (uint16_t)(buy_keys + i), (uint8_t)i);
        WB(SS, (uint16_t)(sell_keys + i), (uint8_t)i);
    }
    CALLF(random_reseed, data_word(GAME_RANDOM_SEED));
    CALLF0(selected_village_compute_trade_values);
    int16_t food = supply(FOOD);
    set_supply(FOOD, 0);
    if (food > supply(TRADE_GOODS))
        set_demand(FOOD, 0);
    sort_keys(VILLAGE_CARGO_SCORES, sell_keys);
    /* the village does not buy what it has most of (food counts as coats) */
    for (int i = 1; i <= 3; i++) {
        uint16_t key = (uint16_t)(sell_keys + 16 - i);
        int8_t most = (int8_t)RB(SS, key);
        set_demand(most, 0);
        if (most == 0)
            WB(SS, key, COATS);
    }
    if (nation < 0)
        goto finish;
    int16_t alarm;
    if (unit_byte(unit, UNIT_CARGO_COUNT) != 0) {
        hold = 0;
        if (unit_byte(unit, UNIT_CARGO_COUNT) > 1) {
            if (!human)
                hold = random_number(0, (int16_t)(unit_byte(unit, UNIT_CARGO_COUNT) - 1));
            else {
                FarPointer menu = load_game_message(TRADE_WHICH_SECTION);
                if (far_pointer_is_null(menu))
                    goto done;
                for (int16_t index = 0; unit_byte(unit, UNIT_CARGO_COUNT) > index; index++) {
                    cargo = (int16_t)CALLF(unit_cargo_type, U16(unit), U16(index));
                    amount = (int16_t)CALLF(unit_cargo_amount, U16(unit), U16(index));
                    CALLF(crt_itoa, U16(amount), text, 10);
                    CALLF(text_append_space, text);
                    CALLF(text_append_table_string, text, cargo_name(cargo));
                    add_message_line(menu, far_pointer(SS, text), U16(index + 1));
                }
                add_message_line(menu, table_string(data_word(LABEL_NOTHING)), 0x63);
                choice = (int16_t)CALLF(message_run, menu.offset, menu.segment);
                call_far_function_popping(memory_free, 2, menu.offset, menu.segment);
                if (choice == 0 || choice == 0x63)
                    goto done;
                hold = (int16_t)(choice - 1);
            }
        }
        cargo = (int16_t)CALLF(unit_cargo_type, U16(unit), U16(hold));
        amount = (int16_t)CALLF(unit_cargo_amount, U16(unit), U16(hold));
    }
    alarm = alarm_of(nation);
    if (cargo >= 0) {
        /* selling */
        if (human) {
            if ((int8_t)selected_village_byte(VILLAGE_LAST_SOLD) == cargo ||
                (int8_t)selected_village_byte(VILLAGE_LAST_BOUGHT) == cargo || demand(cargo) == 0) {
                set_message_string(0, cargo_name(cargo));
                clear_last_traded_demand();
                sort_keys(VILLAGE_CARGO_DEMAND, buy_keys);
                for (int i = 0; i < 3; i++)
                    set_message_string((uint16_t)(1 + i), cargo_name((int8_t)RB(SS, (uint16_t)(buy_keys + 15 - i))));
                show_with_leader(BAD_CARGO_SECTION);
                goto done;
            }
            if ((int8_t)selected_village_byte(VILLAGE_HAGGLED_CARGO) == cargo) {
                set_message_string(0, cargo_name(cargo));
                show_with_leader(BAD_HAGGLE_1_SECTION);
                goto done;
            }
        }
        int16_t luck = random_number(1, 5);
        int16_t base = 6;
        if (cargo > HORSES)
            base = 7;
        if (cargo == TRADE_GOODS)
            base = (int16_t)(base - random_number(0, 7));
        if (cargo == MUSKETS)
            base = (int16_t)(base + 12 - (int8_t)selected_tribe_byte(TRIBE_MUSKETS));
        if (cargo == HORSES)
            base = (int16_t)(base + 10 - (int8_t)selected_tribe_byte(TRIBE_HORSE_HERDS));
        if (cargo == TOOLS)
            base++;
        int16_t mistrust = (int16_t)(CALLF(percent_quarter, U16(alarm)) << 1);
        if (cargo == MUSKETS || cargo == HORSES)
            mistrust = 0;
        if (demand(cargo) >= 20)
            mistrust = (int16_t)(mistrust >> 1);
        int16_t factor = (int16_t)((base - data_byte(DIFFICULTY) - mistrust + luck + 4) * 2);
        int16_t worth = (int16_t)(factor * demand(cargo));
        if (worth < 0)
            worth = 0;
        int32_t product = (int32_t)(int16_t)(luck * 5 + worth) * amount;
        int16_t quotient = (int16_t)(product / 100);
        int16_t price = (int16_t)(quotient / 2);
        if (price < 1)
            price = 1;
        int16_t eager_base = (int16_t)(demand(cargo) - mistrust + 4);
        int16_t eagerness = (int16_t)(eager_base / 10);
        if (eagerness > 3)
            eagerness = 3;
        int16_t goodwill = (int16_t)(random_number(0, 1) + (eager_base >> 2));
        int16_t most = (int16_t)((demand(cargo) + 1) * 4 + price);
        set_message_string(0, data_word((uint16_t)(PRICE_WORDS + eagerness * 2)));
        set_message_string(1, cargo_name(cargo));
        haggles = 0;
        for (int i = 0; i < 7; i++)
            WB(SS, (uint16_t)(section + i), (uint8_t)"TRADE0"[i]);
        int again;
        do {
            again = 0;
            ai_set_data_long(MESSAGE_NUMBERS, price);
            ai_set_data_long(MESSAGE_NUMBERS + 4, most);
            WB(SS, (uint16_t)(section + 5), (uint8_t)('0' + haggles));
            if (human)
                choice = show_with_leader(section);
            else {
                choice = 1;
                if (alarm >= 50)
                    choice = 3;
            }
            switch (choice) {
            case 1:
                /* sold */
                CALLF(unit_unload_hold, U16(unit), U16(hold));
                set_gold(nation, gold(nation) + price);
                {
                    uint16_t traded = (uint16_t)(selected_tribe() + TRIBE_GOODS_TRADED + cargo * 2);
                    set_data_word(traded, (uint16_t)(data_word(traded) + data_word(HOLD_AMOUNT)));
                }
                set_selected_village_byte(VILLAGE_HAGGLED_CARGO, 0xff);
                if (goodwill > 0) {
                    change_alarm(nation, (int16_t)-(goodwill * 2));
                    calm_village(nation, (int16_t)data_word(HOLD_AMOUNT), (int16_t)data_word(HOLD_AMOUNT));
                }
                /* (the original compares the unit, not the cargo, with muskets and horses) */
                set_selected_village_byte(VILLAGE_LAST_SOLD, unit != MUSKETS && unit != HORSES ? (uint8_t)cargo : 0xff);
                if (cargo == MUSKETS) {
                    if (amount >= 25)
                        set_selected_tribe_byte(TRIBE_MUSKETS, (uint8_t)(selected_tribe_byte(TRIBE_MUSKETS) + 1));
                    if (amount >= 50)
                        set_selected_tribe_byte(TRIBE_MUSKETS, (uint8_t)(selected_tribe_byte(TRIBE_MUSKETS) + 1));
                }
                if (cargo == HORSES) {
                    uint16_t horses = (uint16_t)(selected_tribe() + TRIBE_HORSES);
                    set_data_word(horses, (uint16_t)(data_word(horses) + (amount >> 2)));
                    if (amount >= 25)
                        set_selected_tribe_byte(TRIBE_HORSE_HERDS, (uint8_t)(selected_tribe_byte(TRIBE_HORSE_HERDS) + 1));
                    if (amount >= 50)
                        set_selected_tribe_byte(TRIBE_HORSE_HERDS, (uint8_t)(selected_tribe_byte(TRIBE_HORSE_HERDS) + 1));
                }
                break;
            case 2:
                /* haggling */
                if (goodwill > 0 && random_number(1, (int16_t)(goodwill * 8)) > data_byte(DIFFICULTY)) {
                    goodwill--;
                    int16_t more = random_number((int16_t)((demand(cargo) >> 1) + 1), (int16_t)(demand(cargo) * 2 + 1));
                    more = (int16_t)((int16_t)(more * amount) / 100);
                    if (more < 1)
                        more = 1;
                    price = (int16_t)(price + more);
                    if (price >= most)
                        most = (int16_t)(price + 10);
                    haggles = 1;
                    again = 1;
                    break;
                }
                set_selected_village_byte(VILLAGE_HAGGLED_CARGO, (uint8_t)cargo);
                change_alarm(nation, (int16_t)((mistrust >> 1) + 1));
                if (CALLF(nation_relation, U16(nation), U16(tribe_nation)) & RELATION_PEACE)
                    show_with_leader(BAD_HAGGLE_0_SECTION);
                buying = 0;
                break;
            case 3:
                /* a gift */
                if (haggles != 0) {
                    buying = 0;
                    break;
                }
                CALLF(unit_unload_hold, U16(unit), U16(hold));
                set_selected_village_byte(VILLAGE_HAGGLED_CARGO, 0xff);
                set_selected_village_byte(VILLAGE_LAST_SOLD, unit != MUSKETS && unit != HORSES ? (uint8_t)cargo : 0xff);
                if (goodwill >= 0) {
                    goodwill++;
                    change_alarm(nation, (int16_t)-(goodwill * 4));
                    calm_village(nation, (int16_t)(data_word(HOLD_AMOUNT) * 2), (int16_t)data_word(HOLD_AMOUNT));
                }
                if (cargo == MUSKETS)
                    set_selected_tribe_byte(TRIBE_MUSKETS, (uint8_t)(selected_tribe_byte(TRIBE_MUSKETS) + 1));
                if (cargo == HORSES) {
                    uint16_t horses = (uint16_t)(selected_tribe() + TRIBE_HORSES);
                    set_data_word(horses, (uint16_t)(data_word(horses) + ((int16_t)data_word(HOLD_AMOUNT) >> 2)));
                    set_selected_tribe_byte(TRIBE_HORSE_HERDS, (uint8_t)(selected_tribe_byte(TRIBE_HORSE_HERDS) + 1));
                }
                break;
            default:
                buying = 0;
                break;
            }
        } while (again);
    }
    /* buying */
    if ((int16_t)(unit_type_byte(unit_type_of(unit), UNIT_TYPE_CARGO) - unit_byte(unit, UNIT_CARGO_COUNT)) < 1)
        buying = 0;
    if (!buying)
        goto done;
    clear_last_traded_demand();
    sort_keys(VILLAGE_CARGO_DEMAND, buy_keys);
    {
        int16_t first = (int8_t)RB(SS, (uint16_t)(buy_keys + 15)), second = (int8_t)RB(SS, (uint16_t)(buy_keys + 14));
        if (first != cargo && second != cargo) {
            set_message_string(0, cargo_name(first));
            set_message_string(1, cargo_name(second));
            set_message_string(2, cargo_name((int8_t)RB(SS, (uint16_t)(buy_keys + 13))));
            if (human)
                show_with_leader(BRING_SECTION);
        }
    }
    if (human && (int8_t)selected_village_byte(VILLAGE_HAGGLED_CARGO) == -2) {
        show_with_leader(BAD_HAGGLE_3_SECTION);
        goto done;
    }
    if (cargo < 0) {
        if (human)
            show_with_leader(DEFICIT_SECTION);
        goto done;
    }
    {
        int16_t offered = 0, options[3] = {0, 0, 0};
        for (int16_t i = 0; offered < 3 && i < 16; i++) {
            cargo = (int8_t)RB(SS, (uint16_t)(sell_keys + 15 - i));
            if (cargo == MUSKETS || cargo == FOOD || cargo == TOOLS || cargo == TRADE_GOODS)
                continue;
            set_message_string((uint16_t)offered, cargo_name(cargo));
            options[offered++] = (int16_t)(15 - i);
        }
        if (human)
            choice = show_with_leader(BUY_WHICH_SECTION);
        else {
            choice = 1;
            int16_t best = -9999;
            for (int16_t i = 0; i < 3; i++) {
                /* (the first looked at is past the keys: the haggling count's low byte) */
                int16_t key = i == 0 ? (int8_t)(uint8_t)haggles : (int8_t)RB(SS, (uint16_t)(sell_keys + 16 - i));
                int16_t worth = data_byte((uint16_t)(EUROPEAN_SELL_PRICES + nation * 16 + key));
                if (worth > best) {
                    best = worth;
                    choice = (int16_t)(i + 1);
                }
            }
        }
        if (choice < 1 || choice > 3)
            goto done;
        int16_t key = options[choice - 1];
        cargo = (int8_t)RB(SS, (uint16_t)(sell_keys + key));
        if (is_ship_type(unit_type_of(unit)))
            set_data_word(HOLD_AMOUNT, (uint16_t)((int16_t)data_word(HOLD_AMOUNT) >> 2));
        int16_t price = 200;
        if (cargo >= HORSES)
            price = (int16_t)((8 - selected_tribe_byte(TRIBE_LEVEL)) * 50);
        if (cargo >= SILVER)
            price = (int16_t)(price + data_byte((uint16_t)(EUROPEAN_SELL_PRICES + nation * 16 + cargo)) *
                                          (data_byte(DIFFICULTY) * 2 + 15));
        price = (int16_t)(price + random_number(0, price));
        /* (the original takes the village's goods at the key's place, not the cargo's) */
        price = (int16_t)(price - supply(key) * 4);
        price = (int16_t)(price + alarm_of(nation) * 4);
        price = (int16_t)((int32_t)(int16_t)data_word(HOLD_AMOUNT) * price / 100);
        int16_t luck = random_number(0, 2);
        price = (int16_t)(price + (data_byte(DIFFICULTY) + luck) * 10);
        if (price < 50)
            price = 50;
        set_message_string(0, cargo_name(cargo));
        ai_set_data_long(MESSAGE_NUMBERS + 8, (int16_t)data_word(HOLD_AMOUNT));
        CALLF(message_set_number, 3, (uint16_t)gold(nation), (uint16_t)((uint32_t)gold(nation) >> 16));
        set_message_string(1, data_word(is_ship_type(unit_type_of(unit)) ? LABEL_SHIP_HOLD : LABEL_WAGON_TRAIN_HOLD));
        for (int i = 0; i < 5; i++)
            WB(SS, (uint16_t)(section + i), (uint8_t)"BUY0"[i]);
        haggles = 0;
        int again;
        do {
            again = 0;
            int16_t least = (int16_t)(price >> 1);
            if (least < 10)
                least = 10;
            int16_t step = (int16_t)(price >> 2);
            if (step < 1)
                step = 1;
            ai_set_data_long(MESSAGE_NUMBERS, price);
            ai_set_data_long(MESSAGE_NUMBERS + 4, least);
            WB(SS, (uint16_t)(section + 3), (uint8_t)('0' + haggles));
            choice = 1;
            if (human)
                choice = show_with_leader(section);
            if (choice == 1) {
                if (gold(nation) >= price) {
                    set_gold(nation, gold(nation) - price);
                    set_selected_village_byte(VILLAGE_LAST_BOUGHT, (uint8_t)cargo);
                    if (cargo == RUM)
                        set_selected_village_byte(VILLAGE_LAST_BOUGHT, 0xff);
                    uint16_t traded = (uint16_t)(selected_tribe() + TRIBE_GOODS_TRADED + cargo * 2);
                    set_data_word(traded, (uint16_t)(data_word(traded) - data_word(HOLD_AMOUNT)));
                    CALLF(unit_load_cargo, U16(unit), U16(cargo), data_word(HOLD_AMOUNT));
                    int16_t goodwill = random_number(0, (int16_t)(price / 25 + 1));
                    change_alarm(nation, (int16_t)-goodwill);
                } else {
                    ai_set_data_long(MESSAGE_NUMBERS, gold(nation));
                    if (human)
                        show_with_leader(NOT_ENOUGH_SECTION);
                    change_alarm(nation, 1);
                }
            } else if (choice == 2) {
                int16_t patience = random_number(0, (int16_t)(supply(key) / 25 + 8));
                if (price > 10 && data_byte(DIFFICULTY) + 1 < patience) {
                    price = (int16_t)(price - step);
                    if (price < 10)
                        price = 10;
                    if (random_number(1, (int16_t)(8 - data_byte(DIFFICULTY))) == 1)
                        change_alarm(nation, 1);
                    if (CALLF(nation_relation, U16(nation), U16(tribe_nation)) & RELATION_PEACE) {
                        haggles = 1;
                        again = 1;
                    }
                } else {
                    change_alarm(nation, 2);
                    if (CALLF(nation_relation, U16(nation), U16(tribe_nation)) & RELATION_PEACE) {
                        set_selected_village_byte(VILLAGE_HAGGLED_CARGO, 0xfe);
                        show_with_leader(BAD_HAGGLE_2_SECTION);
                    }
                }
            }
        } while (again);
    }
done:
    {
        uint16_t field = village_alarm_field(nation);
        if ((int16_t)data_word(field) < 0)
            set_data_word(field, 0);
    }
finish:
    (void)village;
}

static void unit_trade_with_village_body(void)
{
    trade((int16_t)frame_arg(0), (int16_t)frame_arg(1), (int16_t)frame_arg(2), (int16_t)frame_arg(3));
    return_void();
}

LIFTED_FAR_CHECKED_WHEN(unit_trade_with_village, !human_nation((int16_t)arg_far(2)))
/* (int unit, int village, int nation, int tribe_nation) */
{
    frame_open(0xd8, 2);
    unit_trade_with_village_body();
    frame_close();
}
