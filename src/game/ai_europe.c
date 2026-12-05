/* What a computer player does in Europe each turn (overlay 13): the king's subsidy, ships and
 * artillery bought, colonists recruited and armed, pioneers and missionaries made of colonists on
 * the docks, soldiers recruited for the ships, then the ships loaded (goods its colonies want) and
 * sent. */
#include "ai_strategy.h"
#include "helpers.h"

/* Fields of the European nations' records the Europe screen also uses. */
enum {
    NATION_DOCK_SPECIALTIES = 0x02,     /* 3 bytes: the specialties of the recruits on the docks */
    NATION_RECRUIT_BASE = 0x06,         /* byte: the recruits' price, in 20s, before the crosses */
    NATION_CROSSES = 0x2e,              /* word */
    NATION_CROSSES_NEEDED = 0x30,       /* word */
    NATION_MUSKETS_IN_EUROPE = 0x49,    /* byte: muskets kept in Europe, in 50s */
    NATION_HORSES_IN_EUROPE = 0x4a,     /* word: horses kept in Europe */
};

static void set_nrec_byte(uint16_t field, uint8_t value) { set_data_byte((uint16_t)(selected_nation_record() + field), value); }
static uint16_t nrec_word(uint16_t field) { return data_word((uint16_t)(selected_nation_record() + field)); }
static void set_nrec_word(uint16_t field, uint16_t value) { set_data_word((uint16_t)(selected_nation_record() + field), value); }
static int expert(int16_t unit) { return c_specialty_is_expert((int8_t)unit_byte(unit, UNIT_SPECIALTY)) != 0; }
static int8_t need(int cargo) { return (int8_t)data_byte((uint16_t)(AI_CARGO_NEEDS + cargo)); }
static void adjust_need(int cargo, int delta)
{
    set_data_byte((uint16_t)(AI_CARGO_NEEDS + cargo), (uint8_t)(data_byte((uint16_t)(AI_CARGO_NEEDS + cargo)) + delta));
}

/* The gold is made at least the purchase's price. */
static void gold_at_least_price(int purchase)
{
    int32_t price = (int16_t)data_word((uint16_t)(AI_PURCHASES + purchase * AI_PURCHASE_SIZE + AI_PURCHASE_PRICE));
    if (selected_nation_gold() < price)
        set_data_long((uint16_t)(selected_nation_record() + EUROPEAN_NATION_GOLD), price);
}

/* An expert armed: his specialty goes to the docks, in place of a recruit who is no expert, whose
 * specialty he takes (none if all are experts). */
static void swap_expert_to_docks(int16_t unit)
{
    if (!expert(unit))
        return;
    uint16_t specialty = NO_SPECIALTY;
    for (uint16_t k = 0; k < 3; k++) {
        if (c_specialty_is_expert(selected_nation_byte((uint16_t)(NATION_DOCK_SPECIALTIES + k))))
            continue;
        specialty = selected_nation_byte((uint16_t)(NATION_DOCK_SPECIALTIES + k));
        set_nrec_byte((uint16_t)(NATION_DOCK_SPECIALTIES + k), unit_byte(unit, UNIT_SPECIALTY));
        break;
    }
    set_unit_byte(unit, UNIT_SPECIALTY, (uint8_t)specialty);
}

/* With a college, a new soldier may be a veteran. */
static int veteran_roll(int16_t nation)
{
    return nation_statistic(AI_VETERAN_CHANCES, nation) >= random_up_to((int16_t)(nation_unit_type_count(nation, DRAGOON) + nation_unit_type_count(nation, SOLDIER)));
}

/* Lowers a price by DIFFICULTY tenths (from the 100th turn). */
static int16_t difficulty_discount(int16_t price)
{
    int16_t tenths = (int16_t)((int16_t)(data_byte(DIFFICULTY) * price) * 10);
    return (int16_t)(tenths / -100);
}

/* ---- a strategy's say (ai_strategy.h); none unless ai_strategy_on(nation) ---- */

static int boycotted(int16_t nation, int cargo)
{
    return (data_word((uint16_t)(nation_record(nation) + EUROPEAN_NATION_BOYCOTTS)) >> cargo) & 1;
}

/* military_purchases: the original's choice to arm a colonist kept or not, or made. */
static int strategy_arm(int16_t nation, int arm, int16_t unit)
{
    int percent = ai_knob(nation, AI_KNOB_MILITARY_PURCHASES);
    if (arm && percent < 100)
        arm = ai_strategy_random(nation, 100) < percent;
    else if (!arm && percent > 100 && (int16_t)data_word(TURN) >= 20)
        arm = ai_strategy_random(nation, 400) < percent - 100;
    return ai_strategy_decide(nation, AI_DECIDE_ARM_COLONIST, arm, unit, 0);
}

/* military_purchases: soldiers recruited to fill the ships. */
static int strategy_recruit_soldiers(int16_t nation)
{
    int percent = ai_knob(nation, AI_KNOB_MILITARY_PURCHASES);
    int recruit = percent >= 100 || ai_strategy_random(nation, 100) < percent;
    return ai_strategy_decide(nation, AI_DECIDE_RECRUIT_SOLDIERS, recruit, 0, 0);
}

/* ship_purchases: one of the original's optional ships bought or not. */
static int16_t buy_ship(int16_t nation, int16_t purchase, uint16_t priority)
{
    if (ai_strategy_on(nation)) {
        int percent = ai_knob(nation, AI_KNOB_SHIP_PURCHASES);
        int buy = percent >= 100 || ai_strategy_random(nation, 100) < percent;
        if (!ai_strategy_decide(nation, AI_DECIDE_BUY_SHIP, buy, purchase, 0))
            return 0;
    }
    return (int16_t)c_ai_buy_unit(purchase, priority);
}

/* ship_purchases above 100: a merchantman or a galleon the original did not buy, sometimes. */
static int16_t extra_ship(int16_t nation)
{
    int percent = ai_knob(nation, AI_KNOB_SHIP_PURCHASES);
    if (percent <= 100 || nation_statistic(NATION_SHIP_HOLDS, nation) >= 24 ||
        ai_strategy_random(nation, 200) >= percent - 100)
        return 0;
    int16_t purchase = nation_statistic(NATION_SHIP_HOLDS, nation) >= 8 ? 3 : 2;
    if (!ai_strategy_decide(nation, AI_DECIDE_BUY_SHIP, 1, purchase, 0))
        return 0;
    return (int16_t)c_ai_buy_unit(purchase, 20);
}

NATIVE_FAR void ai_nation_buy_in_europe_native(int16_t nation)
{
    int strategy = ai_strategy_on(nation);
    int16_t europe = (int16_t)(nation - 20);
    /* locals the original may read before setting: what its frame held */
    int16_t bought = (int16_t)RW(SS, (uint16_t)(SP - 2 - 0x3c));
    int16_t price36 = (int16_t)RW(SS, (uint16_t)(SP - 2 - 0x36));
    int16_t settle = 0, landsmen = 0, armed = 0, college = 0, artillery = 0, holds_short = 0, sail_first = 0;
    int16_t no_recruits = 0;
    int16_t unit, first, price18 = 0, picked = 0;
    c_european_nation_select(nation);

    /* the king's subsidy */
    int16_t subsidy = (int16_t)((int16_t)(data_word(YEAR) - 1500) / 50 + nation_statistic(NATION_COLONY_COUNTS, nation));
    if ((int16_t)data_word(TURN) < 20)
        subsidy = 0;
    if ((int16_t)data_word(YEAR) >= 1700)
        subsidy = (int16_t)(subsidy << 1);
    int16_t amount = (int16_t)(data_byte(DIFFICULTY) * subsidy);
    if (data_byte(DIFFICULTY) == 3)
        amount = (int16_t)((amount >> 1) + amount);
    if (data_byte(DIFFICULTY) == 4)
        amount = (int16_t)(amount << 1);
    amount = (int16_t)(amount << 2);
    selected_nation_add_gold(amount);

    for (int16_t colony = 0; colony < (int16_t)data_word(COLONY_COUNT) && !college; colony++) {
        c_colony_select(colony);
        if (data_byte((uint16_t)(data_word(SELECTED_COLONY_RECORD) + COLONY_NATION)) == (uint8_t)nation &&
            c_current_colony_has_building(COLLEGE))
            college = 1;
    }
    /* after the declaration, men-of-war in Europe go to the king */
    if (independence_declared())
        for (unit = stack_at(europe, europe); unit >= 0; unit = next_unit_on_tile(unit))
            if (unit_nation_of(unit) == (uint8_t)nation && unit_type_of(unit) == MAN_O_WAR) {
                c_unit_delete(unit);
                set_data_word(REF_UNIT_COUNTS + 4, (uint16_t)(data_word(REF_UNIT_COUNTS + 4) + 1));
            }
    int16_t no_ships = nation_statistic(NATION_SHIP_COUNT, nation) < 1;
    int16_t raiders = 0;
    for (int16_t other = 0; other < EUROPEAN_NATION_COUNT; other++)
        if (other != nation)
            raiders = (int16_t)(raiders + nation_unit_type_count(other, PRIVATEER) + (nation_unit_type_count(other, FRIGATE) << 2));
    raiders = (int16_t)(raiders >> 2);
    if (independence_declared())
        raiders = 0;

    /* a frigate or a privateer against the raiders of its colonies */
    uint8_t near_privateers = data_byte(AI_COLONIES_NEAR_PRIVATEERS), near_ships = data_byte(AI_COLONIES_NEAR_SHIPS);
    int16_t frigate = 0, privateer = 0;
    if ((near_privateers || near_ships) && raiders) {
        frigate = 1;
        if ((nation_statistic(NATION_COLONY_COUNTS, nation) >> 1) > near_privateers &&
            (int16_t)(nation_statistic(NATION_POPULATION, nation) >> 1) > (int16_t)data_word(AI_POPULATION_NEAR_PRIVATEERS) &&
            ((int16_t)data_word(TURN) <= 200 || selected_nation_gold() < 2000))
            frigate = 0;
        if (frigate)
            frigate = nation_unit_type_count(nation, FRIGATE) == 0 && nation_unit_type_count((int16_t)data_word(PLAYER_NATION), FRIGATE) != 0;
    }
    if ((near_privateers || near_ships) && raiders && !frigate) {
        privateer = 1;
        if ((nation_statistic(NATION_COLONY_COUNTS, nation) >> 1) > near_ships &&
            (int16_t)(nation_statistic(NATION_POPULATION, nation) >> 1) > (int16_t)data_word(AI_POPULATION_NEAR_SHIPS) &&
            ((int16_t)data_word(TURN) <= 100 || selected_nation_gold() < 1000))
            privateer = 0;
        if (privateer)
            privateer = nation_unit_type_count(nation, PRIVATEER) < 2 && nation_unit_type_count((int16_t)data_word(PLAYER_NATION), PRIVATEER) != 0;
    }
    if (no_ships)
        gold_at_least_price(1);
    if (privateer)
        gold_at_least_price(4);
    if (frigate)
        gold_at_least_price(5);

    int16_t most_warships = 0, tied = 0;
    for (int16_t other = 0; other < EUROPEAN_NATION_COUNT; other++)
        if (nation_statistic(NATION_WARSHIPS, other) >= most_warships)
            most_warships = nation_statistic(NATION_WARSHIPS, other);
    for (int16_t other = 0; other < EUROPEAN_NATION_COUNT; other++)
        if (nation_statistic(NATION_WARSHIPS, other) == most_warships)
            tied++;
    int16_t warship_wanted = frigate || nation_statistic(NATION_WARSHIPS, nation) < most_warships || tied > 1;
    int16_t carriers = (int16_t)(((nation_statistic(NATION_PEOPLE, nation) >> 1) + nation_statistic(NATION_COLONY_COUNTS, nation) * 2) >> 1);
    if ((uint8_t)carriers >= nation_statistic(NATION_SHIP_HOLDS, nation) && !independence_declared())
        holds_short = 1;

    /* ships */
    if (!independence_declared() &&
        (int16_t)((nation_statistic(NATION_PEOPLE, nation) >> 1) + nation_statistic(NATION_COLONY_COUNTS, nation)) >= nation_statistic(NATION_SHIP_HOLDS, nation)) {
        bought = 0;
        if (frigate)
            bought = (int16_t)c_ai_buy_unit(5, 100);
        if (!bought && frigate)
            return;
        if (privateer)
            bought = (int16_t)c_ai_buy_unit(4, 100);
        if (!bought && privateer)
            return;
        if (!bought && nation_statistic(NATION_WARSHIPS, nation) < 8 && random_up_to(1) && warship_wanted)
            bought = buy_ship(nation, 5, 0x23);
        if (!bought && random_up_to(3))
            bought = buy_ship(nation, 3, 50);
        if (!bought && !random_up_to(1) && nation_statistic(NATION_SHIP_HOLDS, nation) < 12)
            bought = buy_ship(nation, 2, 20);
        if (!bought && nation_statistic(NATION_SHIP_HOLDS, nation) <= 2)
            bought = (int16_t)c_ai_buy_unit(1, 20);
        if (!bought && nation_statistic(NATION_WARSHIPS, nation) < 4 && !random_up_to(3) && warship_wanted && !holds_short)
            bought = buy_ship(nation, 4, 30);
        if (!bought && strategy)
            bought = extra_ship(nation);
    }
    if (!bought && no_ships)
        return;

    /* artillery when the colonies lack muskets */
    first = stack_at(europe, europe);
    artillery = (int16_t)c_unit_stack_total(first, STACK_ARTILLERY);
    if (!artillery && !independence_declared() && (int8_t)data_byte(AI_CARGO_NEEDS + MUSKETS) > 0 && !random_up_to(3) &&
        !holds_short && nation_statistic(NATION_SHIP_HOLDS, nation) > 4) {
        c_ai_buy_unit(0, 0x14);
        first = stack_at(europe, europe);
        artillery = (int16_t)c_unit_stack_total(first, STACK_ARTILLERY);
    }
    int16_t expansion = (int16_t)c_ai_nation_expansion_score(nation);
    for (unit = first; unit >= 0; unit = next_unit_on_tile(unit))
        if (!is_ship_type(unit_type_of(unit)))
            landsmen = 1;
    if ((int16_t)data_word(TURN) % 3 == 0)
        no_recruits = 1;
    if (unit_byte(unit, UNIT_STATUS) & 0x20)    /* (unit is -1 here: the byte before the units) */
        no_recruits = 1;
    if (nation_statistic(NATION_COLONY_COUNTS, nation) == 0)
        no_recruits = 0;

    /* a recruit */
    if (!independence_declared() && !landsmen && !holds_short && !no_recruits &&
        (int16_t)((int8_t)nation_statistic(AI_EXPANDING, nation) - nation_statistic(NATION_COLONIST_UNITS, nation)) >=
            (int16_t)(nation_statistic(NATION_COLONY_COUNTS, nation) >> 1)) {
        uint16_t record = selected_nation_record();
        int32_t divisor = -1 - (int32_t)(int16_t)data_word((uint16_t)(record + NATION_CROSSES_NEEDED));
        int16_t base = (int16_t)((data_byte((uint16_t)(record + NATION_RECRUIT_BASE)) - data_byte(DIFFICULTY) + 7) * 20);
        int32_t dividend = (int32_t)base * (int16_t)data_word((uint16_t)(record + NATION_CROSSES));
        int16_t quotient = (int16_t)c_crt_long_divide(dividend, divisor);
        int16_t extra = (int16_t)((uint16_t)(30 * nation_statistic(NATION_PEOPLE, nation)) - data_word(TURN));
        extra = (int16_t)(extra << 1);
        if (extra < 0)
            extra = 0;
        price36 = (int16_t)(quotient + base);
        if ((int32_t)(int16_t)(price36 + extra) <= data_long((uint16_t)(record + EUROPEAN_NATION_GOLD))) {
            set_data_long((uint16_t)(record + EUROPEAN_NATION_GOLD),
                             data_long((uint16_t)(record + EUROPEAN_NATION_GOLD)) - price36);
            picked = random_up_to(2);
            unit = (int16_t)c_europe_create_unit(selected_nation_byte((uint16_t)(NATION_DOCK_SPECIALTIES + picked)));
            if (unit >= 0) {
                first = unit;
                uint8_t next = (uint8_t)c_europe_random_immigrant(0);
                set_nrec_byte((uint16_t)(NATION_DOCK_SPECIALTIES + picked), next);
            }
        }
    }

    /* the colonists on the docks (the experts after the others) */
    for (int16_t pass = 0; pass < 2; pass++) {
        first = stack_at(europe, europe);
        for (unit = first; unit >= 0; unit = next_unit_on_tile(unit)) {
            if (independence_declared() || (int16_t)c_unit_job(unit) < 0)
                continue;
            if (expert(unit) != (pass != 0))
                continue;
            if (unit_type_of(unit) == PIONEER)
                settle |= expansion;
            if (unit_type_of(unit) != COLONIST || no_recruits)
                goto missionary;
            {
                int16_t is_expert = expert(unit);
                int arm;
                if ((int8_t)data_byte(AI_CARGO_NEEDS + MUSKETS) > 0 && random_up_to((int16_t)(is_expert + 1)) == 0)
                    arm = 1;
                else
                    arm = expansion != 0 && random_up_to((int16_t)(is_expert + 2)) == 0 && (int16_t)data_word(TURN) >= 100;
                if (strategy)
                    arm = strategy_arm(nation, arm, unit);
                if (arm) {
                    price18 = (int16_t)(buy_price(MUSKETS) * 50);
                    if (selected_nation_byte(NATION_MUSKETS_IN_EUROPE))
                        price18 = 0;
                    if (selected_nation_gold() >= price18 && !holds_short) {
                        if (selected_nation_byte(NATION_MUSKETS_IN_EUROPE))
                            set_nrec_byte(NATION_MUSKETS_IN_EUROPE, (uint8_t)(selected_nation_byte(NATION_MUSKETS_IN_EUROPE) - 1));
                        else
                            c_european_market_record_purchase(MUSKETS, 50);
                        selected_nation_add_gold(-price18);
                        set_unit_byte(unit, UNIT_TYPE, SOLDIER);
                        swap_expert_to_docks(unit);
                        expansion = 0;
                        armed = 1;
                        adjust_need(MUSKETS, -1);
                        if (college && veteran_roll(nation))
                            set_unit_byte(unit, UNIT_SPECIALTY, VETERAN_SOLDIER);
                        price18 = (int16_t)(buy_price(HORSES) * 50);
                        if (nrec_word(NATION_HORSES_IN_EUROPE) >= 50)
                            price18 = 0;
                        if (selected_nation_gold() < price18)
                            continue;
                        selected_nation_add_gold(-price18);
                        set_unit_byte(unit, UNIT_TYPE, DRAGOON);
                        if (nrec_word(NATION_HORSES_IN_EUROPE) >= 50)
                            set_nrec_word(NATION_HORSES_IN_EUROPE, (uint16_t)(nrec_word(NATION_HORSES_IN_EUROPE) - 50));
                        else
                            c_european_market_record_purchase(HORSES, 50);
                        continue;
                    }
                }
            }
            /* a pioneer */
            if (unit_type_of(unit) != COLONIST)
                goto missionary;
            if ((int16_t)(expansion - nation_unit_type_count(nation, PIONEER)) <= 0 || random_up_to(2) != 0 || settle != 0)
                goto missionary;
            if ((int16_t)data_word(TURN) >= 100 && nation_unit_type_count(nation, PIONEER) >= random_up_to(2))
                continue;
            if (expert(unit) && random_up_to(4) != 0)
                continue;
            price18 = (int16_t)(buy_price(TOOLS) * 100);
            if (selected_nation_gold() < price18)
                goto missionary;
            selected_nation_add_gold(-price18);
            c_european_market_record_purchase(TOOLS, 100);
            set_unit_byte(unit, UNIT_TYPE, PIONEER);
            settle |= expansion;
            expansion = 0;
            armed = 1;
            adjust_need(TOOLS, -1);
            continue;
        missionary:
            if (unit_type_of(unit) != COLONIST || nation_unit_type_count(nation, MISSIONARY) >= ai_knob(nation, AI_KNOB_MISSIONARIES) ||
                (int16_t)data_word(TURN) <= 50)
                continue;
            if ((int16_t)data_word(TURN) >= 200 && random_up_to(3) != 0)
                continue;
            if ((int16_t)data_word(TURN) % 7 != 0)
                continue;
            if (expert(unit) && random_up_to(7) != 0)
                continue;
            set_unit_byte(unit, UNIT_TYPE, MISSIONARY);
            set_data_byte((uint16_t)(NATION_UNIT_TYPE_COUNTS + nation * 0x13 + MISSIONARY),
                          (uint8_t)(nation_unit_type_count(nation, MISSIONARY) + 1));
        }
    }

    /* soldiers recruited to fill the ships' holds */
    int16_t soldiers = (int16_t)c_unit_stack_total(first, STACK_SOLDIERS);
    int16_t largest = 0, room = 0;
    if (independence_declared())
        soldiers = (int16_t)(soldiers + c_unit_stack_total(first, STACK_ARTILLERY));
    if (soldiers != 0 && !holds_short && !no_recruits && !independence_declared() &&
        (!strategy || strategy_recruit_soldiers(nation))) {
        largest = (int16_t)c_unit_stack_total(first, STACK_LARGEST_HOLDS);
        room = (int16_t)(largest - soldiers);
        if ((int16_t)data_word(TURN) > 80) {
            /* the muskets and horses kept are evened out */
            while ((uint16_t)(selected_nation_byte(NATION_MUSKETS_IN_EUROPE) + 1) < (uint16_t)(nrec_word(NATION_HORSES_IN_EUROPE) / 50)) {
                set_nrec_word(NATION_HORSES_IN_EUROPE, (uint16_t)(nrec_word(NATION_HORSES_IN_EUROPE) - 50));
                set_nrec_byte(NATION_MUSKETS_IN_EUROPE, (uint8_t)(selected_nation_byte(NATION_MUSKETS_IN_EUROPE) + 1));
            }
            while ((uint16_t)(nrec_word(NATION_HORSES_IN_EUROPE) / 50 + 1) < selected_nation_byte(NATION_MUSKETS_IN_EUROPE)) {
                set_nrec_byte(NATION_MUSKETS_IN_EUROPE, (uint8_t)(selected_nation_byte(NATION_MUSKETS_IN_EUROPE) - 1));
                set_nrec_word(NATION_HORSES_IN_EUROPE, (uint16_t)(nrec_word(NATION_HORSES_IN_EUROPE) + 50));
            }
        }
        if (artillery == 0 && largest >= 6) {
            if ((int16_t)data_word(TURN) >= 40)
                price36 = (int16_t)((10 - data_byte(DIFFICULTY)) * 100);
            if (selected_nation_byte(EUROPEAN_NATION_AI_COUNTDOWNS)) {
                set_nrec_byte(EUROPEAN_NATION_AI_COUNTDOWNS, (uint8_t)(selected_nation_byte(EUROPEAN_NATION_AI_COUNTDOWNS) - 1));
                price36 = 0;
            }
            int16_t price = price36;
            if (selected_nation_gold() >= price) {
                unit = (int16_t)c_unit_create(ARTILLERY, nation, europe, europe);
                if (unit >= 0) {
                    room--;
                    selected_nation_add_gold(-price);
                }
            }
        }
        int16_t recruited;
        do {
            recruited = 0;
            uint16_t record = selected_nation_record();
            int32_t divisor = -1 - (int32_t)(int16_t)data_word((uint16_t)(record + NATION_CROSSES_NEEDED));
            int16_t base = (int16_t)(((data_byte((uint16_t)(record + NATION_RECRUIT_BASE)) + 7) << 1) -
                                     (data_byte(DIFFICULTY) & 0xfe));
            base = (int16_t)(base * 10);
            int32_t dividend = (int32_t)base * (int16_t)data_word((uint16_t)(record + NATION_CROSSES));
            int16_t quotient = (int16_t)c_crt_long_divide(dividend, divisor);
            int16_t price = (int16_t)(base + quotient);
            price36 = price;
            if (selected_nation_byte(NATION_MUSKETS_IN_EUROPE) == 0) {
                price = (int16_t)(price + buy_price(MUSKETS) * 50);
                price36 = price;
            }
            if ((int16_t)data_word(TURN) >= 100)
                price36 = (int16_t)(price36 + difficulty_discount(price));
            if (selected_nation_gold() < price36)
                break;
            picked = random_up_to(2);
            unit = (int16_t)c_europe_create_unit(selected_nation_byte((uint16_t)(NATION_DOCK_SPECIALTIES + picked)));
            if (unit < 0)
                goto ships;
            if (unit_type_of(unit) == SOLDIER || unit_type_of(unit) == DRAGOON) {
                if (selected_nation_byte(NATION_MUSKETS_IN_EUROPE) == 0) {
                    price36 = (int16_t)(price36 + (int16_t)(buy_price(MUSKETS) * -50));
                    c_european_market_record_sale(MUSKETS, 50);
                } else
                    set_nrec_byte(NATION_MUSKETS_IN_EUROPE, (uint8_t)(selected_nation_byte(NATION_MUSKETS_IN_EUROPE) + 1));
            } else if (unit_type_of(unit) == PIONEER) {
                price36 = (int16_t)(price36 + (int16_t)((int16_t)c_european_market_sell_price(TOOLS) * -100));
                c_european_market_record_sale(TOOLS, 100);
            } else if (unit_type_of(unit) == SCOUT)
                set_unit_byte(unit, UNIT_TYPE, DRAGOON);
            if (unit_type_of(unit) != DRAGOON) {
                set_unit_byte(unit, UNIT_TYPE, SOLDIER);
                swap_expert_to_docks(unit);
            }
            selected_nation_add_gold(-price36);
            if (selected_nation_byte(NATION_MUSKETS_IN_EUROPE) == 0)
                c_european_market_record_purchase(MUSKETS, 50);
            else
                set_nrec_byte(NATION_MUSKETS_IN_EUROPE, (uint8_t)(selected_nation_byte(NATION_MUSKETS_IN_EUROPE) - 1));
            if (college && unit_byte(unit, UNIT_SPECIALTY) != VETERAN_SOLDIER && veteran_roll(nation))
                set_unit_byte(unit, UNIT_SPECIALTY, VETERAN_SOLDIER);
            price18 = (int16_t)(buy_price(HORSES) * 50);
            if ((int16_t)data_word(TURN) >= 100)
                price18 = (int16_t)(price18 + difficulty_discount(price18));
            if (nrec_word(NATION_HORSES_IN_EUROPE) >= 50)
                price18 = 0;
            if (selected_nation_gold() >= price18)
                selected_nation_add_gold(-price18);
            set_unit_byte(unit, UNIT_TYPE, DRAGOON);
            if (nrec_word(NATION_HORSES_IN_EUROPE) >= 50)
                set_nrec_word(NATION_HORSES_IN_EUROPE, (uint16_t)(nrec_word(NATION_HORSES_IN_EUROPE) - 50));
            else
                c_european_market_record_purchase(HORSES, 50);
            uint8_t next = (uint8_t)c_europe_random_immigrant(0);
            set_nrec_byte((uint16_t)(NATION_DOCK_SPECIALTIES + picked), next);
            sail_first = 1;
            recruited = 1;
            room = (int16_t)(room - unit_type_byte(unit_type_of(unit), UNIT_TYPE_TRANSPORT_SIZE));
        } while (recruited && room > 0);
    }

ships:;
    /* the ships unload, load what the colonies want and sail: one at a time, the one whose holds
     * fit the soldiers first */
    int16_t enough = nation_statistic(EUROPE_UNIT_COUNTS, nation) ? nation_statistic(EUROPE_UNIT_COUNTS, nation) : 0;
    enough = (int16_t)(enough + (data_byte(TURN) & 1));
    int16_t sailed;
    do {
        sailed = 0;
        for (unit = stack_at(europe, europe); !sailed && unit >= 0; unit = next_unit_on_tile(unit)) {
            if ((unit_byte(unit, UNIT_STATUS) & UNIT_STATUS_DAMAGED) && unit_type_of(unit) != ARTILLERY)
                continue;
            if (!is_ship_type(unit_type_of(unit)))
                continue;
            set_unit_byte(unit, UNIT_HOME_VILLAGE, 0xff);
            while (unit_byte(unit, UNIT_CARGO_COUNT) != 0) {
                uint16_t cargo = c_unit_cargo_type(unit, 0);
                if (cargo == MUSKETS) {
                    set_data_word(HOLD_AMOUNT, c_unit_cargo_amount(unit, 0));
                    set_data_word(HOLD_AMOUNT, (uint16_t)((int16_t)(data_word(HOLD_AMOUNT) + 0x31) / 50));
                    set_nrec_byte(NATION_MUSKETS_IN_EUROPE,
                                  (uint8_t)(selected_nation_byte(NATION_MUSKETS_IN_EUROPE) + (uint8_t)data_word(HOLD_AMOUNT)));
                    c_unit_unload_hold(unit, 0);
                } else if (cargo == HORSES) {
                    c_unit_unload_hold(unit, 0);
                    set_nrec_word(NATION_HORSES_IN_EUROPE, (uint16_t)(nrec_word(NATION_HORSES_IN_EUROPE) + data_word(HOLD_AMOUNT)));
                } else if (strategy && boycotted(nation, (int)cargo)) {
                    c_unit_unload_hold(unit, 0);    /* (boycotted: thrown away, a strategy's refused tax) */
                } else {
                    int32_t income = (int16_t)c_european_market_sell(unit, 0, 100);
                    c_nation_add_gold(data_word(SELECTED_EUROPEAN_NATION), income);
                }
            }
            if (sail_first && unit_type_byte(unit_type_of(unit), UNIT_TYPE_CARGO) == (uint8_t)largest) {
                sail_first = 0;
                sailed = 1;
                c_unit_sail_from_europe(unit);
                continue;
            }
            for (int16_t cargo = MUSKETS; cargo >= 0; cargo--) {
                if (unit_type_byte(unit_type_of(unit), UNIT_TYPE_CARGO) == unit_byte(unit, UNIT_CARGO_COUNT) ||
                    holds_short || nation_statistic(NATION_COLONY_COUNTS, nation) == 0)
                    break;
                if (need(cargo) < (int8_t)enough && !no_recruits)
                    continue;
                if (armed || settle) {
                    int16_t free = (int16_t)(unit_type_byte(unit_type_of(unit), UNIT_TYPE_CARGO) -
                                             unit_byte(unit, UNIT_CARGO_COUNT));
                    if (free <= 2 && !no_recruits)
                        continue;
                }
                price18 = (int16_t)(buy_price((uint16_t)cargo) * (int16_t)data_word(HOLD_AMOUNT));
                if (selected_nation_gold() < price18)
                    continue;
                if (strategy && boycotted(nation, cargo))
                    continue;
                c_european_market_buy(unit, cargo, 100);
                adjust_need(cargo, -1);
            }
            c_unit_sail_from_europe(unit);
            sailed = 1;
        }
    } while (sailed);
}
