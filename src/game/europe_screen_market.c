/* The European market (overlay 04): prices moving with the trade, buying and selling goods in
 * Europe (with the receipt drawn over the sky), goods moved between ships in port, the boycotts
 * and the King's tax rate.
 *
 * Functions that can ask the player something are LIFTED_FAR_UNCHECKED; some of them are checked
 * against the original on the calls that cannot (a computer player's turn, prices that do not move
 * for the human player, no amount asked): check_unless_asking. */
#include "europe_screen.h"

/* ---- helpers ---- */

static uint16_t cargo_name(int16_t cargo) { return data_word((uint16_t)(CARGO_NAMES + 2 * cargo)); }
static uint16_t unit_type_name_of(int16_t unit) { return data_word((uint16_t)(UNIT_TYPES + unit_byte(unit, UNIT_TYPE) * UNIT_TYPE_SIZE + UNIT_TYPE_NAME)); }
static int8_t market_byte(int16_t cargo, uint16_t field)
{
    return (int8_t)data_byte((uint16_t)(MARKET_RECORDS + cargo * MARKET_RECORD_SIZE + field));
}
static uint16_t nation_field(int16_t nation, uint16_t field) { return (uint16_t)(EUROPEAN_NATIONS + nation * EUROPEAN_NATION_SIZE + field); }
static uint16_t price_address(int16_t cargo) { return (uint16_t)(europe_nation_record() + EUROPEAN_NATION_PRICES + cargo); }
static uint16_t pressure_address(int16_t cargo) { return (uint16_t)(europe_nation_record() + EUROPEAN_NATION_PRICE_PRESSURE + 2 * cargo); }
static uint32_t data_long(uint16_t offset) { return data_word(offset) | (uint32_t)data_word((uint16_t)(offset + 2)) << 16; }
static void set_data_long(uint16_t offset, uint32_t value)
{
    set_data_word(offset, (uint16_t)value);
    set_data_word((uint16_t)(offset + 2), (uint16_t)(value >> 16));
}
static void add_data_long(uint16_t offset, int32_t value) { set_data_long(offset, data_long(offset) + (uint32_t)value); }

/* The selected nation is a human player's. */
static int human_nation(void)
{
    int16_t nation = europe_nation();
    return nation < EUROPEAN_NATION_COUNT && data_byte((uint16_t)(PLAYERS + nation * PLAYER_SIZE + PLAYER_CONTROL)) == 0;
}

static void set_message_number(uint16_t slot, int32_t number)
{
    call_far_function(message_set_number, 3, slot, (uint16_t)number, (uint16_t)((uint32_t)number >> 16));
}
static void set_message_table_string(uint16_t slot, uint16_t index) { call_far_function(message_set_table_string, 2, slot, index); }

static int16_t buy_price(int16_t cargo) { return (int16_t)call_far_function(european_market_buy_price, 1, (uint16_t)cargo); }
static int16_t sell_price(int16_t cargo) { return (int16_t)call_far_function(european_market_sell_price, 1, (uint16_t)cargo); }

static void label(uint16_t number) { call_far_function(status_append_message_label, 1, number); }
static void status_text(uint16_t string) { call_far_function(status_append, 2, string, DS); }
static void status_number(int16_t number) { call_far_function(status_append_number, 1, (uint16_t)number); }
static void status_name(int16_t cargo) { call_far_function(status_append_table_string, 1, cargo_name(cargo)); }
static void status_remove_last(void) { call_far_function(status_remove_last_character, 0); }
static void status_show_for(uint16_t kind, uint16_t duration) { call_far_function(europe_screen_status_show, 3, kind, duration, 0); }
/* Shown for 0x78 ticks, or until the button is let go if it is held. */
static uint16_t short_duration(void) { return data_word(MOUSE_PREVIOUS_BUTTONS) ? 0 : 0x78; }

/* "How much?" (the section; the default `amount`): the number typed, at most `amount`, or -1 when
 * the player cancelled. */
static int16_t ask_amount(uint16_t section, int16_t amount)
{
    AX = section;
    BX = GAME_TEXT_FILE;
    DX = (uint16_t)amount;
    uint16_t cancelled = call_far_function(message_show_number_input, 0);
    if (cancelled)
        return -1;
    int16_t number = (int16_t)call_far_function(clamp, 3, data_word(MESSAGE_INPUT_NUMBER), cancelled, (uint16_t)amount);
    return number < amount ? number : amount;
}

/* The receipt's text, built in a buffer on the stack. */
static void text_table_string(uint16_t text, uint16_t index) { call_far_function(text_append_table_string, 2, text, index); }
static void text_space(uint16_t text) { call_far_function(text_append_space, 1, text); }
static void text_colon(uint16_t text) { call_far_function(text_append_colon, 1, text); }
static void text_number(uint16_t text, int16_t number) { call_far_function(text_append_number, 3, text, SS, (uint16_t)number); }
static void text_gold(uint16_t text, int32_t gold)
{
    call_far_function(text_append_gold, 4, text, SS, (uint16_t)gold, (uint16_t)((uint32_t)gold >> 16));
}
static void receipt_draw_centered(uint16_t text)
{
    call_far_function(large_text_draw_centered, 7, text, SS, 0, 320, data_word(EUROPE_SCREEN_RECEIPT_Y), 0x30, 0x36);
}
static void receipt_draw_right(uint16_t text, int16_t right)
{
    call_far_function(large_text_draw_right_aligned, 6, text, SS, (uint16_t)right, data_word(EUROPE_SCREEN_RECEIPT_Y), 0x30, 0x36);
}
/* "<Bought/Sold> <amount> <goods> at <price>/ton", centred on the receipt's line. */
static void receipt_first_line(uint16_t text, uint16_t verb, int16_t amount, int16_t cargo, int16_t price)
{
    set_data_byte(text, 0);
    text_table_string(text, data_word(verb));
    text_space(text);
    text_number(text, amount);
    text_space(text);
    text_table_string(text, cargo_name(cargo));
    text_space(text);
    text_table_string(text, data_word(LABEL_AT));
    text_space(text);
    text_number(text, price);
    text_table_string(text, data_word(LABEL_PER_TON));
    receipt_draw_centered(text);
    call_far_function(europe_screen_receipt_next_line, 0);
}

/* Some functions show a message only in some cases: those calls that cannot are checked against
 * the original (when RECOL_VERIFY asks for the function), the others not. Returns 1 when the call
 * was made (and checked): the caller (a LIFTED_FAR_UNCHECKED body) returns at once. */
static int check_unless_asking(const char *name, int *verify, RecompFn original, RecompFn replacement, int asks)
{
    if (*verify < 0)
        *verify = lift_verifying(name);
    if (!*verify || asks)
        return 0;
    lift_verify_call(name, original, replacement, 1);
    SP = (uint16_t)(SP - 4);    /* (the replacement returned: the macro returns again) */
    return 1;
}

/* ---- the prices ---- */

LIFTED_FAR(european_market_lower_price) /* void (int cargo): the price one less, at least 0 */
{
    uint16_t address = price_address((int16_t)arg_far(0));
    int16_t price = (int16_t)((int8_t)data_byte(address) - 1);
    if (price < 0)
        price = 0;
    set_data_byte(address, (uint8_t)price);
    AX = (uint16_t)price;
}

/* What a purchase or sale of `amount` (in AX) adds to the price pressure besides amount << the
 * goods' shift: 16 * (difficulty - 2) per 100 for a human player, -32 per 100 for the others. */
LIFTED_NEAR(european_market_volume_bias) /* int (int amount in AX) */
{
    int16_t amount = (int16_t)AX;
    int16_t bias = human_nation() ? (int16_t)(data_byte(DIFFICULTY) - 2) : -2;
    int16_t product = (int16_t)((uint16_t)(bias << 4) * (uint16_t)amount);
    AX = (uint16_t)(product / 100);
    DX = (uint16_t)(product % 100);
    CX = 100;
}

static int16_t volume_bias(int16_t amount)
{
    AX = (uint16_t)amount;
    return (int16_t)call_near_function(european_market_volume_bias, 0);
}

static int16_t trade_weight(int16_t cargo, int16_t amount)
{
    int16_t bias = volume_bias(amount);
    return (int16_t)(bias + (uint16_t)((uint32_t)(uint16_t)amount << (market_byte(cargo, MARKET_VOLUME_SHIFT) & 31)));
}

/* A purchase in the selected nation's market: the price pressure down in every nation's market,
 * the volumes and the trade's gold. */
LIFTED_FAR(european_market_record_purchase) /* void (int cargo, int amount) */
{
    int16_t cargo = (int16_t)arg_far(0), amount = (int16_t)arg_far(1);
    for (int16_t nation = 0; nation < EUROPEAN_NATION_COUNT; nation++) {
        uint16_t address = nation_field(nation, (uint16_t)(EUROPEAN_NATION_PRICE_PRESSURE + 2 * cargo));
        set_data_word(address, (uint16_t)(data_word(address) - trade_weight(cargo, amount)));
    }
    uint16_t record = europe_nation_record();
    add_data_long((uint16_t)(record + EUROPEAN_NATION_TRADE_VOLUME + 4 * cargo), -(int32_t)amount);
    add_data_long((uint16_t)(record + EUROPEAN_NATION_MARKET_VOLUME + 4 * cargo), -(int32_t)amount);
    int16_t cost = (int16_t)((uint16_t)buy_price(cargo) * (uint16_t)amount);
    add_data_long((uint16_t)(europe_nation_record() + EUROPEAN_NATION_TRADE_GOLD + 4 * cargo), -(int32_t)cost);
    AX = (uint16_t)cost;
}

/* A sale: the pressure up in every market (two thirds in the Dutch one), the volumes, the gold
 * after the tax. */
LIFTED_FAR(european_market_record_sale) /* void (int cargo, int amount) */
{
    int16_t cargo = (int16_t)arg_far(0), amount = (int16_t)arg_far(1);
    int16_t weight = trade_weight(cargo, amount);
    for (int16_t nation = 0; nation < EUROPEAN_NATION_COUNT; nation++) {
        int16_t added = nation == 3 ? (int16_t)((int16_t)(weight << 1) / 3) : weight;
        uint16_t address = nation_field(nation, (uint16_t)(EUROPEAN_NATION_PRICE_PRESSURE + 2 * cargo));
        set_data_word(address, (uint16_t)(data_word(address) + added));
    }
    uint16_t record = europe_nation_record();
    add_data_long((uint16_t)(record + EUROPEAN_NATION_TRADE_VOLUME + 4 * cargo), amount);
    add_data_long((uint16_t)(record + EUROPEAN_NATION_MARKET_VOLUME + 4 * cargo), amount);
    int16_t earned = (int16_t)((uint16_t)sell_price(cargo) * (uint16_t)amount);
    int32_t kept = 100 - (int8_t)data_byte((uint16_t)(europe_nation_record() + EUROPEAN_NATION_TAX_RATE));
    int32_t gold = (int32_t)((uint32_t)(int32_t)earned * (uint32_t)kept) / 100;
    add_data_long((uint16_t)(europe_nation_record() + EUROPEAN_NATION_TRADE_GOLD + 4 * cargo), gold);
    return_long((uint32_t)gold);
}

/* The prices move. With `set` (a new game), the manufactured goods' prices are set from the
 * nations' volumes; otherwise (each turn, after a trade: `cargo`, or -1 for all) the volumes push
 * the pressure, the pressure moves the prices (the human player hears of it: PRICEUP, PRICEDOWN),
 * the computer players' tools, muskets and horses stay cheap, and the selling prices are noted.
 * With `simulate` nothing is shown; returns the messages shown (or that would be). */
static int adjust_prices(int simulate)
{
    int16_t set = (int16_t)arg_far(0), only = (int16_t)arg_far(1);
    int16_t nation = europe_nation();
    int human = human_nation(), messages = 0;
    int32_t total[16];
    for (int16_t cargo = 0; cargo < 16; cargo++) {
        total[cargo] = (int16_t)data_word((uint16_t)(MARKET_FOREIGN_VOLUME + 2 * cargo));
        for (int16_t other = 0; other < EUROPEAN_NATION_COUNT; other++) {
            int32_t volume = (int32_t)data_long(nation_field(other, (uint16_t)(EUROPEAN_NATION_MARKET_VOLUME + 4 * cargo)));
            total[cargo] += volume < 0 ? 0 : volume;
        }
        if (!set && nation == 0) {
            uint16_t address = (uint16_t)(MARKET_FOREIGN_VOLUME + 2 * cargo);
            set_data_word(address, (uint16_t)(data_word(address) - (uint16_t)(total[cargo] >> 7)));
        }
    }
    /* the manufactured goods (rum, cigars, cloth, coats): against their share of the four */
    int32_t sum = total[9] + total[10] + total[11] + total[12];
    if (sum < 1)
        sum = 1;
    for (int16_t cargo = 9; cargo <= 12; cargo++) {
        if (only >= 0 && cargo != only)
            continue;
        if (total[cargo] < 1)
            total[cargo] = 1;
        int32_t wanted = (int32_t)((uint32_t)sum * 3) / total[cargo];
        int16_t difference = (int16_t)((int8_t)data_byte(price_address(cargo)) - (uint16_t)wanted);
        int16_t sign = difference > 0 ? 1 : difference < 0 ? -1 : 0;
        int16_t half = (int16_t)((market_byte(cargo, MARKET_RISE_THRESHOLD) + market_byte(cargo, MARKET_FALL_THRESHOLD)) / 2);
        if (set) {
            int32_t minimum = market_byte(cargo, MARKET_MINIMUM_PRICE), maximum = market_byte(cargo, MARKET_MAXIMUM_PRICE);
            if (minimum >= wanted)
                wanted = minimum;
            if (maximum <= wanted)
                wanted = maximum;
            set_data_byte(price_address(cargo), (uint8_t)wanted);
        } else {
            uint16_t address = pressure_address(cargo);
            set_data_word(address, (uint16_t)(data_word(address) + (uint16_t)(sign * half) * 100));
        }
    }
    if (set)
        return 0;
    /* the raw materials (sugar, tobacco, cotton, furs: half): the same; furs dearer before 1700 */
    sum = (total[4] >> 1) + total[1] + total[2] + total[3];
    if (sum < 1)
        sum = 1;
    for (int16_t cargo = 1; cargo <= 4; cargo++) {
        if (only >= 0 && cargo != only)
            continue;
        int32_t volume = total[cargo];
        if (cargo == 4)
            volume >>= 1;
        if (volume < 1)
            volume = 1;
        int32_t wanted = (int32_t)((uint32_t)sum * 3) / volume;
        if (cargo == 4) {
            if ((int16_t)data_word(YEAR) < 1700)
                wanted++;
            if ((int16_t)data_word(YEAR) < 1600)
                wanted++;
        }
        int16_t difference = (int16_t)((int8_t)data_byte(price_address(cargo)) - (uint16_t)wanted);
        int16_t sign = difference > 0 ? 1 : difference < 0 ? -1 : 0;
        int16_t half = (int16_t)((market_byte(cargo, MARKET_RISE_THRESHOLD) + market_byte(cargo, MARKET_FALL_THRESHOLD)) / 2);
        uint16_t address = pressure_address(cargo);
        set_data_word(address, (uint16_t)(data_word(address) + (uint16_t)(half * sign)));
    }
    for (int16_t cargo = 0; cargo < 16; cargo++) {
        if (only >= 0 && cargo != only)
            continue;
        uint16_t price = price_address(cargo), pressure = pressure_address(cargo);
        uint8_t target = (uint8_t)market_byte(cargo, MARKET_MAXIMUM_PRICE);
        if (cargo >= 14 && !human) {
            int16_t turns = (int16_t)((int16_t)(data_word(TURN) - 600) / 100);
            target = (uint8_t)(target + (uint8_t)((uint8_t)((data_byte(DIFFICULTY) - 4) << 1) + (uint8_t)turns));
            if (only < 0 && (int8_t)data_byte(price) > (int8_t)target)
                set_data_word(pressure, (uint16_t)(data_word(pressure) + market_byte(cargo, MARKET_FALL_THRESHOLD) * 100));
        }
        int16_t drift = market_byte(cargo, MARKET_DRIFT);
        if (nation == 3 && (data_byte(TURN) & 1))
            drift = (int16_t)(drift << 1);
        int16_t rise = (int16_t)(-100 * market_byte(cargo, MARKET_RISE_THRESHOLD));
        set_data_word(pressure, (uint16_t)(data_word(pressure) + drift));
        if (rise >= (int16_t)data_word(pressure)) {
            set_data_word(pressure, (uint16_t)(data_word(pressure) - rise));
            if ((int8_t)data_byte(price) < (int8_t)target) {
                set_data_byte(price, (uint8_t)(data_byte(price) + 1));
                if (human) {
                    messages++;
                    if (!simulate) {
                        set_message_table_string(0, cargo_name(cargo));
                        set_message_table_string(1, data_word((uint16_t)(HOME_PORT_NAMES + 2 * nation)));
                        set_message_number(0, sell_price(cargo));
                        call_far_function(message_show_with_advisor, 2, PRICE_UP_SECTION, 2);
                    }
                }
            }
        }
        int16_t fall = (int16_t)(100 * market_byte(cargo, MARKET_FALL_THRESHOLD));
        if (fall <= (int16_t)data_word(pressure)) {
            set_data_word(pressure, (uint16_t)(data_word(pressure) - fall));
            if ((int8_t)data_byte(price) > market_byte(cargo, MARKET_MINIMUM_PRICE)) {
                set_data_byte(price, (uint8_t)(data_byte(price) - 1));
                if (human) {
                    messages++;
                    if (!simulate) {
                        set_message_table_string(0, cargo_name(cargo));
                        set_message_table_string(1, data_word((uint16_t)(HOME_PORT_NAMES + 2 * nation)));
                        set_message_number(0, sell_price(cargo));
                        call_far_function(message_show_with_advisor, 2, PRICE_DOWN_SECTION, 2);
                    }
                }
            }
        }
        if (only >= 0)
            set_data_word(pressure, (uint16_t)(data_word(pressure) - drift));
        if (!human && (cargo == 15 || cargo == 14 || cargo == 8)) {
            uint8_t cap = (uint8_t)((int16_t)((uint16_t)(4 - data_byte(DIFFICULTY)) * 3) >> 1);
            cap = (uint8_t)(cap + 3);
            if ((int8_t)cap > (int8_t)data_byte(price))
                cap = data_byte(price);
            set_data_byte(price, cap);
        }
        int16_t selling = (int16_t)((int8_t)data_byte(price) - 1);
        if (selling < 0)
            selling = 0;
        set_data_byte((uint16_t)(EUROPEAN_SELL_PRICES + nation * 16 + cargo), (uint8_t)selling);
    }
    return messages;
}

static void adjust_prices_checked(void)
{
    adjust_prices(0);
    return_nothing();
    RET_FAR(0);
}

/* Whether the call would show a message: run on the data, then the data put back. */
static int adjust_prices_asks(void)
{
    uint16_t record = europe_nation_record();
    uint8_t saved[0x30], foreign[0x20], selling[16];
    uint16_t selling_address = (uint16_t)(EUROPEAN_SELL_PRICES + europe_nation() * 16);
    for (int i = 0; i < 0x30; i++)
        saved[i] = data_byte((uint16_t)(record + EUROPEAN_NATION_PRICES + i));
    for (int i = 0; i < 0x20; i++)
        foreign[i] = data_byte((uint16_t)(MARKET_FOREIGN_VOLUME + i));
    for (int i = 0; i < 16; i++)
        selling[i] = data_byte((uint16_t)(selling_address + i));
    int messages = adjust_prices(1);
    for (int i = 0; i < 0x30; i++)
        set_data_byte((uint16_t)(record + EUROPEAN_NATION_PRICES + i), saved[i]);
    for (int i = 0; i < 0x20; i++)
        set_data_byte((uint16_t)(MARKET_FOREIGN_VOLUME + i), foreign[i]);
    for (int i = 0; i < 16; i++)
        set_data_byte((uint16_t)(selling_address + i), selling[i]);
    return messages != 0;
}

LIFTED_FAR_UNCHECKED(european_market_adjust_prices) /* void (int set, int cargo) */
{
    static const char name[] = "european_market_adjust_prices";
    static int verify = -1;
    if (verify < 0)
        verify = lift_verifying(name);
    if (verify && check_unless_asking(name, &verify, orig_european_market_adjust_prices, adjust_prices_checked,
                                      adjust_prices_asks()))
        return;
    adjust_prices(0);
    return_nothing();
}

/* ---- buying and selling ---- */

/* Buys `amount` (100 at most) of the goods onto the ship: the gold paid, which it returns. */
LIFTED_FAR(european_market_buy) /* int (int ship, int cargo, int amount) */
{
    int16_t ship = (int16_t)arg_far(0), cargo = (int16_t)arg_far(1), amount = (int16_t)arg_far(2);
    int16_t price = buy_price(cargo);
    if (amount > 100)
        amount = 100;
    int16_t cost = (int16_t)((uint16_t)price * (uint16_t)amount);
    call_far_function(nation_spend_gold, 3, (uint16_t)europe_nation(), (uint16_t)cost, cost < 0 ? 0xffff : 0);
    call_far_function(european_market_record_purchase, 2, (uint16_t)cargo, (uint16_t)amount);
    call_far_function(unit_load_cargo, 3, (uint16_t)ship, (uint16_t)cargo, (uint16_t)amount);
    AX = (uint16_t)cost;
}

/* Sells `amount` from the unit's hold (the rest stays): the gold it brings before the tax (a
 * hold that is empty: whatever the original's uninitialized variable held). */
LIFTED_FAR(european_market_sell) /* int (int unit, int hold, int amount) */
{
    uint16_t unset = RW(SS, (uint16_t)(SP - 4));    /* the original's [bp - 2] */
    int16_t unit = (int16_t)arg_far(0), amount = (int16_t)arg_far(2);
    int16_t cargo = (int16_t)call_far_function(unit_unload_hold, 2, (uint16_t)unit, arg_far(1));
    if (cargo < 0) {
        AX = unset;
        return;
    }
    if ((int16_t)data_word(HOLD_AMOUNT) > amount) {
        call_far_function(unit_load_cargo, 3, (uint16_t)unit, (uint16_t)cargo, (uint16_t)(data_word(HOLD_AMOUNT) - amount));
        set_data_word(HOLD_AMOUNT, (uint16_t)amount);
    }
    int16_t earned = (int16_t)((uint16_t)sell_price(cargo) * data_word(HOLD_AMOUNT));
    call_far_function(european_market_record_sale, 2, (uint16_t)cargo, data_word(HOLD_AMOUNT));
    AX = (uint16_t)earned;
}

/* ---- the receipt over the sky ---- */

LIFTED_FAR(europe_screen_receipt_clear) /* void (void) */
{
    europe_restore_background(0, 8, 320, 0x50);
    set_data_word(EUROPE_SCREEN_RECEIPT_Y, 12);
}

LIFTED_FAR(europe_screen_receipt_next_line) /* void (void): a line of the large font further down */
{
    FarPointer font = data_far_pointer(LARGE_FONT);
    AX = (uint16_t)(far_byte(font, 0) + 2);
    set_data_word(EUROPE_SCREEN_RECEIPT_Y, (uint16_t)(data_word(EUROPE_SCREEN_RECEIPT_Y) + AX));
}

LIFTED_FAR(europe_screen_receipt_show) /* void (void) */
{
    show_rectangle(0, 8, 320, 0x50);
}

/* Buys goods onto a ship in port (`buy`; otherwise does nothing and returns 0), up to 100 or what
 * fits (`ask`: as much as the player says): 0 when bought, 1 when not (why on the status line;
 * without `ask`, too little gold gets the hint TUTORIAL18). */
LIFTED_FAR_UNCHECKED(europe_buy_goods) /* int (int ship, int cargo, int buy, int ask) */
{
    int16_t ship = (int16_t)arg_far(0), cargo = (int16_t)arg_far(1);
    uint16_t buy = arg_far(2), ask = arg_far(3);
    uint16_t saved = SP;
    int16_t result = 1;
    if (data_word(EUROPE_SCREEN_OPEN) && data_word(EUROPE_SHIP_COUNT) == 0) {
        call_far_function(status_hide, 1, 1);
        label(5);
        status_name(cargo);
        status_remove_last();
        status_text(EUROPE_NO_SHIP_MARK);
        status_show_for(3, short_duration());
        set_data_word(EUROPE_SCREEN_MOUSE_AREA, 0xf);
        AX = 1;
        return;
    }
    if (!buy) {
        AX = 0;
        return;
    }
    uint16_t room_pointer = stack_reserve(2);
    uint16_t text = stack_reserve(0x50);
    do {
        if (!call_far_function(unit_cargo_room, 3, (uint16_t)ship, (uint16_t)cargo, room_pointer)) {
            call_far_function(status_hide, 1, 1);
            label(4);
            status_name(cargo);
            status_remove_last();
            status_text(EUROPE_NO_ROOM_MARK);
            status_show_for(3, 0x78);
            break;
        }
        int16_t amount = (int16_t)data_word(room_pointer);
        if (amount > 100)
            amount = 100;
        if (ask) {
            set_message_table_string(0, cargo_name(cargo));
            set_message_table_string(1, unit_type_name_of(ship));
            set_message_number(0, amount);
            set_message_number(1, buy_price(cargo));
            amount = ask_amount(BUY_AMOUNT_SECTION, amount);
            if (amount <= 0)
                break;
        }
        int16_t cost = (int16_t)((uint16_t)buy_price(cargo) * (uint16_t)amount);
        call_far_function(nation_gold, 1, (uint16_t)europe_nation());
        int32_t gold = (int32_t)((uint32_t)DX << 16 | AX);
        if (gold < cost) {
            call_far_function(status_hide, 1, 1);
            status_name(cargo);
            status_text(EUROPE_OPEN_PARENTHESIS);
            status_remove_last();
            status_number(cost);
            status_remove_last();
            status_text(EUROPE_CLOSE_PARENTHESIS);
            label(8);
            status_show_for(3, short_duration());
            set_data_word(EUROPE_SCREEN_MOUSE_AREA, 0xf);
            if (ask)
                break;
            set_message_table_string(0, cargo_name(cargo));
            set_message_number(0, buy_price(cargo));
            set_message_number(1, (int32_t)data_long((uint16_t)(europe_nation_record() + EUROPEAN_NATION_GOLD)));
            BX = NOT_ENOUGH_GOLD_SECTION;
            call_far_function(message_show_game_text, 0);
            break;
        }
        int16_t paid = (int16_t)call_far_function(european_market_buy, 3, (uint16_t)ship, (uint16_t)cargo, (uint16_t)amount);
        int16_t shown = amount > 100 ? 100 : amount;
        call_far_function(status_hide, 1, 1);
        status_number(shown);
        status_name(cargo);
        label(0);
        status_number(paid);
        status_show_for(1, 0x78);
        call_far_function(europe_screen_receipt_clear, 0);
        receipt_first_line(text, LABEL_BOUGHT, shown, cargo, buy_price(cargo));
        set_data_byte(text, 0);
        text_table_string(text, data_word(LABEL_PRICE));
        text_colon(text);
        text_gold(text, paid);
        receipt_draw_centered(text);
        call_far_function(europe_screen_receipt_next_line, 0);
        call_far_function(europe_screen_receipt_show, 0);
        if (data_word(EUROPE_SCREEN_OPEN))
            call_far_function(europe_screen_redraw, 0);
        call_far_function(european_market_adjust_prices, 2, 0, (uint16_t)cargo);
        result = 0;
    } while (0);
    SP = saved;
    AX = (uint16_t)result;
}

/* Sells the goods of a ship in port, 100 or its whole hold (`ask`: as much as the player says),
 * with the receipt: price, tax, net. 0 when sold, 1 when not. */
LIFTED_FAR_UNCHECKED(europe_sell_goods) /* int (int ship, int cargo, int ask) */
{
    int16_t ship = (int16_t)arg_far(0), cargo = (int16_t)arg_far(1);
    uint16_t ask = arg_far(2);
    uint16_t saved = SP;
    uint16_t text = stack_reserve(0x50);
    int16_t result = 1, amount = 100;
    do {
        int16_t hold = (int16_t)call_far_function(unit_find_cargo, 2, (uint16_t)ship, (uint16_t)cargo);
        if (hold < 0) {
            if (data_word(EUROPE_SCREEN_OPEN)) {
                call_far_function(status_hide, 1, 1);
                label(9);
                status_name(cargo);
                label(10);
                status_show_for(3, 0x78);
            }
            break;
        }
        if (ask) {
            set_message_table_string(0, cargo_name(cargo));
            set_message_table_string(1, unit_type_name_of(ship));
            set_message_table_string(2, data_word((uint16_t)(HOME_PORT_NAMES + 2 * europe_nation())));
            set_message_number(0, (int16_t)data_word(HOLD_AMOUNT));
            set_message_number(1, sell_price(cargo));
            amount = ask_amount(SELL_AMOUNT_SECTION, amount);
            if (amount <= 0)
                break;
        }
        int16_t earned = (int16_t)call_far_function(european_market_sell, 3, (uint16_t)ship, (uint16_t)hold, (uint16_t)amount);
        int8_t rate = (int8_t)data_byte((uint16_t)(europe_nation_record() + EUROPEAN_NATION_TAX_RATE));
        int16_t tax = (int16_t)((int32_t)((uint32_t)(int32_t)earned * (uint32_t)(int32_t)rate) / 100);
        int16_t net = (int16_t)(earned - tax);
        call_far_function(nation_add_gold, 3, (uint16_t)europe_nation(), (uint16_t)net, net < 0 ? 0xffff : 0);
        uint16_t record = europe_nation_record();
        add_data_long((uint16_t)(record + EUROPEAN_NATION_ROYAL_FUND), tax);
        add_data_long((uint16_t)(record + EUROPEAN_NATION_TRADE_INCOME), net);
        call_far_function(status_hide, 1, 1);
        status_number((int16_t)data_word(HOLD_AMOUNT));
        status_name(cargo);
        label(1);
        status_number(earned);
        status_remove_last();
        status_text(EUROPE_FULL_STOP);
        status_number((int8_t)data_byte((uint16_t)(europe_nation_record() + EUROPEAN_NATION_TAX_RATE)));
        status_remove_last();
        label(0x11);
        status_number(tax);
        status_remove_last();
        label(0x12);
        status_number(net);
        status_show_for(1, 0x78);
        call_far_function(europe_screen_receipt_clear, 0);
        receipt_first_line(text, LABEL_SOLD, (int16_t)data_word(HOLD_AMOUNT), cargo, sell_price(cargo));
        /* Price: ... */
        set_data_byte(text, 0);
        text_table_string(text, data_word(LABEL_PRICE));
        text_colon(text);
        receipt_draw_right(text, 0x96);
        set_data_byte(text, 0);
        text_gold(text, earned);
        receipt_draw_right(text, 0xc8);
        call_far_function(europe_screen_receipt_next_line, 0);
        /* <rate>% Tax: ... */
        set_data_byte(text, 0);
        text_number(text, (int8_t)data_byte((uint16_t)(europe_nation_record() + EUROPEAN_NATION_TAX_RATE)));
        text_table_string(text, data_word(LABEL_TAX));
        text_colon(text);
        receipt_draw_right(text, 0x96);
        set_data_byte(text, 0);
        text_gold(text, (int16_t)-tax);
        receipt_draw_right(text, 0xc8);
        call_far_function(europe_screen_receipt_next_line, 0);
        /* a line, then Net: ... */
        AX = 100;
        DX = 200;
        BX = data_word(EUROPE_SCREEN_RECEIPT_Y);
        call_far_function_popping(surface_draw_horizontal_line, 5, 0, SURFACE_ARGS(SCREEN_SURFACE));
        set_data_word(EUROPE_SCREEN_RECEIPT_Y, (uint16_t)(data_word(EUROPE_SCREEN_RECEIPT_Y) + 3));
        set_data_byte(text, 0);
        text_table_string(text, data_word(LABEL_NET));
        text_colon(text);
        receipt_draw_right(text, 0x96);
        set_data_byte(text, 0);
        text_gold(text, net);
        receipt_draw_right(text, 0xc8);
        call_far_function(europe_screen_receipt_next_line, 0);
        call_far_function(europe_screen_receipt_show, 0);
        if (data_word(EUROPE_SCREEN_OPEN))
            call_far_function(europe_screen_redraw, 0);
        call_far_function(european_market_adjust_prices, 2, 0, (uint16_t)cargo);
        result = 0;
    } while (0);
    SP = saved;
    AX = (uint16_t)result;
}

/* Moves the goods of a hold of one ship in port to another, 100 or what fits (`ask`: as much as
 * the player says): 0 when moved, 1 when not. */
static void transfer_goods_amount(void)
{
    int16_t from = (int16_t)arg_far(0), to = (int16_t)arg_far(1), hold = (int16_t)arg_far(2);
    uint16_t ask = arg_far(3);
    uint16_t saved = SP;
    uint16_t room_pointer = stack_reserve(2);
    int16_t result = 1;
    do {
        int16_t cargo = (int16_t)call_far_function(unit_cargo_type, 2, (uint16_t)from, (uint16_t)hold);
        if (!call_far_function(unit_cargo_room, 3, (uint16_t)to, (uint16_t)cargo, room_pointer)) {
            /* (the name of what the destination has in that hold, as the original) */
            int16_t shown = (int16_t)call_far_function(unit_cargo_type, 2, (uint16_t)to, (uint16_t)hold);
            call_far_function(status_hide, 1, 1);
            label(4);
            status_name(shown);
            status_remove_last();
            status_text(EUROPE_TRANSFER_NO_ROOM_MARK);
            status_show_for(3, 0x78);
            break;
        }
        int16_t amount = (int16_t)data_word(room_pointer);
        if (amount > 100)
            amount = 100;
        if ((int16_t)call_far_function(unit_cargo_amount, 2, (uint16_t)from, (uint16_t)hold) <= amount)
            amount = (int16_t)call_far_function(unit_cargo_amount, 2, (uint16_t)from, (uint16_t)hold);
        if (ask) {
            int16_t type = (int16_t)call_far_function(unit_cargo_type, 2, (uint16_t)from, (uint16_t)hold);
            set_message_table_string(0, cargo_name(type));
            set_message_table_string(1, unit_type_name_of(from));
            set_message_table_string(2, unit_type_name_of(to));
            set_message_number(0, amount);
            amount = ask_amount(EUROPE_TRANSFER_AMOUNT_SECTION, amount);
            if (amount <= 0)
                break;
        }
        cargo = (int16_t)call_far_function(unit_unload_hold, 2, (uint16_t)from, (uint16_t)hold);
        if (cargo < 0) {
            call_far_function(europe_screen_status_cargo, 3, 0xb, 0x78, 0);
            break;
        }
        int16_t moved = (int16_t)data_word(HOLD_AMOUNT);
        if (amount < moved) {
            call_far_function(unit_load_cargo, 3, (uint16_t)from, (uint16_t)cargo, (uint16_t)(moved - amount));
            set_data_word(HOLD_AMOUNT, (uint16_t)amount);
            moved = amount;
        }
        call_far_function(unit_load_cargo, 3, (uint16_t)to, (uint16_t)cargo, (uint16_t)moved);
        call_far_function(status_hide, 1, 1);
        status_number((int16_t)data_word(HOLD_AMOUNT));
        status_name(cargo);
        label(2);
        call_far_function(status_append_table_string, 1, unit_type_name_of(to));
        status_show_for(1, 0x78);
        call_far_function(europe_screen_redraw, 0);
        result = 0;
    } while (0);
    SP = saved;
    AX = (uint16_t)result;
}

static void transfer_goods_amount_checked(void)
{
    transfer_goods_amount();
    RET_FAR(0);
}

LIFTED_FAR_UNCHECKED(europe_screen_transfer_goods_amount) /* int (int from, int to, int hold, int ask) */
{
    static const char name[] = "europe_screen_transfer_goods_amount";
    static int verify = -1;
    if (check_unless_asking(name, &verify, orig_europe_screen_transfer_goods_amount, transfer_goods_amount_checked,
                            arg_far(3) != 0))
        return;
    transfer_goods_amount();
}

/* ---- boycotts and the tax rate ---- */

/* The boycott of the goods lifted: a computer player's at once (1); the human player is asked to
 * pay 500 times the buying price in arrears (KISSUP, KISSSORRY when short of gold): 0. */
static void offer_lift_boycott(void)
{
    int16_t cargo = (int16_t)arg_far(0);
    if (!human_nation()) {
        set_data_word((uint16_t)(europe_nation_record() + EUROPEAN_NATION_BOYCOTTS), 0);
        AX = 1;
        return;
    }
    set_message_table_string(0, cargo_name(cargo));
    set_message_table_string(1, data_word((uint16_t)(HOME_PORT_NAMES + 2 * europe_nation())));
    int16_t cost = (int16_t)((uint16_t)buy_price(cargo) * 500);
    set_message_number(0, cost);
    if (call_far_function(message_show_with_advisor, 2, LIFT_BOYCOTT_SECTION, 2) == 2) {
        uint16_t record = europe_nation_record();
        int32_t gold = (int32_t)data_long((uint16_t)(record + EUROPEAN_NATION_GOLD));
        if (gold < cost) {
            set_message_number(0, gold);
            call_far_function(message_show_with_advisor, 2, LIFT_BOYCOTT_UNAFFORDABLE_SECTION, 2);
            AX = 0;
            return;
        }
        add_data_long((uint16_t)(record + EUROPEAN_NATION_GOLD), -(int32_t)cost);
        add_data_long((uint16_t)(record + EUROPEAN_NATION_ROYAL_FUND), cost);
        uint16_t boycotts = (uint16_t)(record + EUROPEAN_NATION_BOYCOTTS);
        set_data_word(boycotts, (uint16_t)(data_word(boycotts) & ~(1u << (cargo & 31))));
    }
    AX = 0;
}

static void offer_lift_boycott_checked(void)
{
    offer_lift_boycott();
    RET_FAR(0);
}

LIFTED_FAR_UNCHECKED(europe_offer_lift_boycott) /* int (int cargo) */
{
    static const char name[] = "europe_offer_lift_boycott";
    static int verify = -1;
    if (check_unless_asking(name, &verify, orig_europe_offer_lift_boycott, offer_lift_boycott_checked, human_nation()))
        return;
    offer_lift_boycott();
}

/* The tax rate changed by `change` (not below 0, at most 75), and what the human player hears:
 * the section's message, or for a rise the offer to refuse it by throwing the colony with the most
 * of some goods' cargo into the harbour (TAXOPTIONS, TEAPARTY: the goods boycotted, the colony's
 * liberty up). */
static void change_tax_rate(int16_t *changed)
{
    int16_t change = (int16_t)arg_far(1);
    uint16_t rate = (uint16_t)(europe_nation_record() + EUROPEAN_NATION_TAX_RATE);
    if (change < 0) {
        uint8_t decrease = (uint8_t)-(uint8_t)change;
        if ((int8_t)decrease > (int8_t)data_byte(rate))
            change = (int16_t)-(int8_t)data_byte(rate);
    }
    set_data_byte(rate, (uint8_t)(data_byte(rate) + (uint8_t)change));
    if ((int8_t)data_byte(rate) > 75) {
        int16_t excess = (int16_t)((int8_t)data_byte(rate) - 75);
        set_data_byte(rate, (uint8_t)(data_byte(rate) - (uint8_t)excess));
        change = (int16_t)(change - excess);
    }
    set_arg_far(1, (uint16_t)change);   /* (the original keeps it in its argument) */
    *changed = change;
}

/* What change_tax_rate would make of the change (it writes only the rate). */
static int16_t tax_rate_change(void)
{
    uint16_t rate = (uint16_t)(europe_nation_record() + EUROPEAN_NATION_TAX_RATE);
    uint8_t saved = data_byte(rate);
    uint16_t argument = arg_far(1);
    int16_t change;
    change_tax_rate(&change);
    set_data_byte(rate, saved);
    set_arg_far(1, argument);
    return change;
}

static void tax_rate_body(void)
{
    uint16_t section = arg_far(0);
    int16_t change;
    change_tax_rate(&change);
    if (change == 0 || !human_nation()) {
        return_nothing();
        return;
    }
    int16_t nation = europe_nation();
    uint16_t record = europe_nation_record();
    int16_t best_colony[16], best_amount[16], volume[16];
    for (int16_t cargo = 0; cargo < 16; cargo++) {
        best_colony[cargo] = -1;
        best_amount[cargo] = 0;
        int32_t traded = (int32_t)data_long((uint16_t)(record + EUROPEAN_NATION_TRADE_VOLUME + 4 * cargo));
        if (traded < 0)
            traded = (int32_t)(0u - (uint32_t)traded);
        volume[cargo] = (int16_t)(traded / 100);
    }
    volume[15] >>= 2;
    volume[8] >>= 2;
    volume[14] >>= 1;
    volume[0] >>= 1;
    uint16_t boycotts = data_word((uint16_t)(record + EUROPEAN_NATION_BOYCOTTS));
    for (int16_t colony = 0; colony < (int16_t)data_word(COLONY_COUNT); colony++) {
        uint16_t colony_record = (uint16_t)(COLONIES + colony * COLONY_SIZE);
        if (data_byte((uint16_t)(colony_record + COLONY_NATION)) != (uint8_t)nation ||
            !(data_byte((uint16_t)(colony_record + COLONY_FLAGS)) & COLONY_FLAG_COASTAL))
            continue;
        for (int16_t cargo = 0; cargo < 16; cargo++) {
            if (boycotts & (1u << cargo))
                continue;
            int16_t goods = (int16_t)data_word((uint16_t)(colony_record + COLONY_GOODS + 2 * cargo));
            if (goods > best_amount[cargo]) {
                best_amount[cargo] = goods;
                best_colony[cargo] = colony;
            }
        }
    }
    int32_t total = 0;
    for (int16_t cargo = 0; cargo < 16; cargo++)
        if (!(boycotts & (1u << cargo)) && best_amount[cargo])
            total += volume[cargo];
    call_far_function(random_between, 2, 1, (uint16_t)total);    /* (drawn, not used) */
    int16_t chosen = -1;
    for (int16_t cargo = 0; cargo < 16; cargo++) {
        if (!best_amount[cargo])
            continue;
        total -= volume[cargo];
        if (total <= 0) {
            chosen = cargo;
            break;
        }
    }
    set_message_number(0, change > 0 ? change : (int16_t)-change);
    set_message_number(1, (int8_t)data_byte((uint16_t)(europe_nation_record() + EUROPEAN_NATION_TAX_RATE)));
    if (chosen < 0 || change < 0 || (boycotts & (1u << (chosen & 31)))) {
        if (change < 0) {
            call_far_function(music_event_mood, 1, 2);
        } else {
            AX = 0x3e;
            call_far_function(sound_command, 0);
        }
        set_data_word(MESSAGE_TRIBE, MESSAGE_KING);
        BX = section;
        call_far_function(message_show_game_text, 0);
        return_nothing();
        return;
    }
    uint16_t saved = SP;
    uint16_t text = stack_reserve(0x52);
    int16_t colony = best_colony[chosen];
    uint16_t colony_record = (uint16_t)(COLONIES + colony * COLONY_SIZE);
    call_far_function(crt_strcpy, 2, text, (uint16_t)(colony_record + COLONY_NAME));
    text_space(text);
    text_table_string(text, cargo_name(chosen));
    call_far_function(message_set_string, 3, 3, text, SS);
    set_data_word(MESSAGE_TRIBE, MESSAGE_KING);
    AX = section;
    BX = GAME_TEXT_FILE;
    DX = 0;
    call_far_function(message_load, 0);
    FarPointer message = far_pointer_result();
    if (!far_pointer_is_null(message)) {
        call_far_function(text_file_open_section, 2, GAME_TEXT_FILE, TAX_OPTIONS_SECTION);
        call_far_function(text_file_read_line, 0);
        call_far_function(message_add_element, 5, message.offset, message.segment, TEXT_FILE_LINE, DS, 1);
        call_far_function(text_file_read_line, 0);
        call_far_function(message_expand_text, 2, TEXT_FILE_LINE, text);
        call_far_function(message_add_element, 5, message.offset, message.segment, text, SS, 2);
        AX = 0x3e;
        call_far_function(sound_command, 0);
        int16_t choice = (int16_t)call_far_function(message_run, 2, message.offset, message.segment);
        call_far_function(memory_free, 2, message.offset, message.segment);
        call_far_function(screen_redraw_all, 0);
        if (choice == 2) {
            uint16_t rate = (uint16_t)(europe_nation_record() + EUROPEAN_NATION_TAX_RATE);
            set_data_byte(rate, (uint8_t)(data_byte(rate) - (uint8_t)change));
            uint16_t goods = (uint16_t)(colony_record + COLONY_GOODS + 2 * chosen);
            int16_t amount = (int16_t)data_word(goods);
            if (amount > 100)
                amount = 100;
            set_data_word(goods, (uint16_t)(data_word(goods) - amount));
            add_data_long((uint16_t)(colony_record + COLONY_LIBERTY_NUMERATOR), amount);
            set_message_number(0, amount);
            set_message_table_string(0, cargo_name(chosen));
            call_far_function(message_set_string, 3, 1, (uint16_t)(colony_record + COLONY_NAME), DS);
            set_message_table_string(2, data_word((uint16_t)(HOME_PORT_NAMES + 2 * nation)));
            AX = 0x56;
            call_far_function(sound_command, 0);
            call_far_function(message_show_with_advisor, 2, TEA_PARTY_SECTION, 1);
            uint16_t boycott_address = (uint16_t)(europe_nation_record() + EUROPEAN_NATION_BOYCOTTS);
            set_data_word(boycott_address, (uint16_t)(data_word(boycott_address) | (1u << (chosen & 31))));
        }
    }
    SP = saved;
    return_nothing();
}

static void tax_rate_checked(void)
{
    tax_rate_body();
    RET_FAR(0);
}

LIFTED_FAR_UNCHECKED(nation_change_tax_rate) /* void (char *section, int change) */
{
    static const char name[] = "nation_change_tax_rate";
    static int verify = -1;
    if (verify < 0)
        verify = lift_verifying(name);
    if (verify && check_unless_asking(name, &verify, orig_nation_change_tax_rate, tax_rate_checked,
                                      tax_rate_change() != 0 && human_nation()))
        return;
    tax_rate_body();
}
