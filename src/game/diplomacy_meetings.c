/* Diplomacy (overlay 15): a European nation meeting a tribe (unit_meet_tribe). */
#include "diplomacy.h"
#include "game/fixes.h"

static uint16_t tribe_field(uint16_t field) { return (uint16_t)(data_word(SELECTED_TRIBE_RECORD) + field); }
static uint16_t village_field(uint16_t field) { return (uint16_t)(data_word(SELECTED_VILLAGE_RECORD) + field); }
static uint16_t colony_field(uint16_t field) { return (uint16_t)(data_word(SELECTED_COLONY_RECORD) + field); }
static int16_t selected_tribe(void) { return S16(data_word(SELECTED_TRIBE)); }

static int16_t colony_goods(int16_t cargo) { return S16(data_word(colony_field((uint16_t)(COLONY_GOODS + cargo * 2)))); }
static void add_colony_goods(int16_t cargo, int16_t amount)
{
    uint16_t field = colony_field((uint16_t)(COLONY_GOODS + cargo * 2));
    set_data_word(field, (uint16_t)(data_word(field) + amount));
}
static uint16_t cargo_name(int16_t cargo) { return data_word((uint16_t)(CARGO_NAMES + cargo * 2)); }
static void set_message_number(uint16_t slot, int16_t number)
{
    CALLF(message_set_number, slot, U16(number), number < 0 ? 0xffff : 0);
}

/* The tribe's music: the Arawaks', the Aztecs' and the Incas' have their own moods. */
static uint16_t tribe_mood_music(void)
{
    uint16_t mood = 5;
    if (selected_tribe() == 0)
        mood = 7;
    if (selected_tribe() == 1)
        mood = 6;
    return mood;
}

static void redraw_unit_tile(int16_t unit)
{
    CALLF(map_view_redraw_tile, unit_byte(unit, UNIT_X), unit_byte(unit, UNIT_Y));
}

static int16_t show_leader(uint16_t section)
{
    return S16(CALLF(message_show_with_tribe_leader, section, U16(selected_tribe())));
}

/* The tribe's alarm toward the nation lowered by `step` until at most 70 (from `change`). */
static void calm_tribe(int16_t nation, int16_t change)
{
    while (S16(S16(CALLF(tribe_alarm, U16(selected_tribe()), U16(nation))) + change) > 70)
        change = S16(change - 5);
    CALLF(tribe_change_alarm, U16(selected_tribe()), U16(nation), U16(change), 0);
}

/* A European nation's unit and a tribe's unit next to each other (unit: the one that moved, d:
 * the direction to the other). The first time, the tribe welcomes the Europeans (INDIANWELCOME;
 * a human player may decline: INDIANSHUN) and makes peace (tribe_first_contact). Later, a brave
 * next to a colony (or to a wagon train) may, depending on its village's and the tribe's alarm:
 * beg for food (INDIANBEGFOOD; refused, the alarm rises), convert (INDIANSCONVERT, at the
 * village's mission), give food or goods (INDIANGIVEFOOD, INDIANGIVESTUFF), demand goods from the
 * colony or the wagon train (INDIANCITY, INDIANWAGONS: muskets and horses arm and mount the
 * brave), or just comment (INDIANCOMMENT). Computer players answer by rules. The result: whether
 * anything happened (a brave then has used its moves). Shown to a human player only: checked
 * for the computer players. */
LIFTED_FAR_CHECKED_WHEN(unit_meet_tribe, !is_human_european(S16(arg_far(0)))) /* int (int nation, int tribe nation, int unit, int d) */
{
    uint16_t saved = SP;
    int16_t nation = S16(entry_arg(saved, 0)), tribe = S16(entry_arg(saved, 1));
    int16_t mover = S16(entry_arg(saved, 2));
    int16_t wagon = -1, colony = -1, result = 0, angry = 0, gave = 0;
    int human = is_human_european(nation);
    uint16_t bp = (uint16_t)(SP - 2);
    uint16_t order = (uint16_t)(bp - 0x2a);    /* 16 bytes: the goods by worth (sort_keys_with_bytes) */
    SP = (uint16_t)(bp - 0x56);
    int16_t x, y, nx, ny, alarm, choice, amount = 0, cargo = -1, change;
    int16_t village_alarm, unwelcome, hostile, friendly = 0, capacity = 0;
    CALLF(tribe_select, U16(tribe - 4));
    alarm = S16(CALLF(tribe_alarm, U16(selected_tribe()), U16(nation)));
    uint16_t relation = CALLF(nation_relation, U16(nation), U16(tribe));
    if (!(relation & RELATION_MET)) {
        CALLF(nations_add_relation_flags, U16(nation), U16(tribe), RELATION_MET);
        uint16_t field = tribe_field((uint16_t)(TRIBE_ALARM + nation * 2));
        int16_t limited = S16(data_word(field));
        if (limited > 20)
            limited = 20;
        set_data_word(field, U16(limited));
        CALLF(tribe_alarm, U16(selected_tribe()), U16(nation));
        CALLF(message_set_table_string, 0, CALLF(nation_adjective, U16(tribe)));
        CALLF(message_set_table_string, 1,
              data_word((uint16_t)(SETTLEMENT_NAMES + data_byte(tribe_field(TRIBE_LEVEL)) * SETTLEMENT_NAMES_SIZE + SETTLEMENT_NAME_PLURAL)));
        CALLF(message_set_number, 0, data_byte((uint16_t)(TRIBE_VILLAGE_COUNTS + selected_tribe())), 0);
        if (human) {
            uint16_t mood = tribe_mood_music();
            if (S16(data_word(TURN)) < 20 && data_word(BACKGROUND_MUSIC_ON) != 0 && selected_tribe() >= 2)
                CALLF(music_set_next_mood, mood);
            else
                CALLF(music_change_mood, mood);
            redraw_unit_tile(mover);
            CALLF(first_event_show, selected_tribe() == 0 ? 5 : selected_tribe() == 1 ? 4 : 3);
            choice = show_leader(INDIAN_WELCOME_SECTION);
        } else
            choice = 1;
        if (choice != 2)
            CALLF(tribe_first_contact, U16(nation), U16(tribe));
        else {
            CALLF(tribe_change_alarm, U16(selected_tribe()), U16(nation), 100, 0);
            CALLF(message_set_table_string, 0, CALLF(nation_people_name, U16(tribe)));
            show_leader(INDIAN_SHUN_SECTION);
        }
        result = 1;
        set_data_word(tribe_field((uint16_t)(TRIBE_MOOD + nation * 2)), 2);
        goto done;
    }
    x = unit_byte(mover, UNIT_X);
    y = unit_byte(mover, UNIT_Y);
    nx = S16(x + direction_dx(S16(entry_arg(saved, 3))));
    ny = S16(y + direction_dy(S16(entry_arg(saved, 3))));
    if (unit_byte(mover, UNIT_STATUS) & UNIT_STATUS_NATIVE_VISITING)
        goto done;
    if (S16(CALLF(map_village_nation, U16(x), U16(y))) >= 0)
        goto done;
    {
        int16_t stack = ai_stack_at(nx, ny);
        set_entry_arg(saved, 2, U16(stack));
        if (unit_nation_of(mover) < EUROPEAN_NATION_COUNT) {
            /* a European unit moved next to the brave: only a wagon train counts */
            if (unit_type_of(stack) != WAGON_TRAIN)
                goto done;
            wagon = mover;
            set_entry_arg(saved, 3, entry_arg(saved, 3) ^ 4);
            if (S16(entry_arg(saved, 2)) < 0)
                goto done;
        } else {
            if (stack >= 0 && unit_type_of(stack) == WAGON_TRAIN)
                wagon = stack;
            colony = S16(CALLF(colony_at, U16(nx), U16(ny)));
            set_entry_arg(saved, 2, U16(mover));
        }
    }
    int16_t brave = S16(entry_arg(saved, 2));
    x = unit_byte(brave, UNIT_X);
    y = unit_byte(brave, UNIT_Y);
    nx = S16(x + direction_dx(S16(entry_arg(saved, 3))));
    ny = S16(y + direction_dy(S16(entry_arg(saved, 3))));
    if ((int8_t)unit_byte(brave, UNIT_HOME_VILLAGE) < 0)
        goto done;
    CALLF(village_select, U16((int8_t)unit_byte(brave, UNIT_HOME_VILLAGE)));
#define village_alarm_field village_field((uint16_t)(VILLAGE_ALARM + nation * 2))
#define mood_field tribe_field((uint16_t)(TRIBE_MOOD + nation * 2))
    village_alarm = S16(data_word(village_alarm_field));
    unwelcome = village_alarm >= 0x80;
    hostile = alarm >= 75;
    if (data_word(mood_field) == 1)
        unwelcome = 1;
    if (hostile)
        goto done;
    if (unwelcome && S16(CALLF(random_between, 1, 0x80)) < village_alarm - 0x80)
        goto done;
    {
        int16_t roll = S16(CALLF(random_between, 1, 0x148));
        int16_t threshold = S16(alarm - 25);
        if (threshold < 0)
            threshold = 0;
        friendly = S16((threshold << 2) + village_alarm) <= roll;
        angry = friendly;
        if (unwelcome || hostile)
            angry = 0;
        if (angry && alarm >= 50) {
            angry = 0;
            set_data_word(mood_field, 2);
        }
    }
    if (human && colony >= 0) {
        CALLF(map_view_centre_on, U16(nx), U16(ny), 0);
        CALLF(unit_animate_move, U16(mover), 0xc0, 0xffff, U16(x), U16(y), U16(nx), U16(ny));
        CALLF(map_view_draw_area, U16(nx), U16(ny), 2, 2, 1);
        if (CALLF(random_between, 0, 8) == 0)
            CALLF(music_set_next_mood, tribe_mood_music());
    }
    CALLF0(selected_village_compute_trade_values);
    {
        int16_t hunger = S16(data_word(VILLAGE_CARGO_DEMAND) - data_word(VILLAGE_CARGO_SCORES));
        if (hunger > 0 && !hostile && colony >= 0) {
            CALLF(colony_select, U16(colony));
            if (colony_goods(FOOD) >= 75) {
                int16_t asked = S16(colony_goods(FOOD) >> 1);
                if (S16(CALLF(random_between, 1, 100)) <= hunger) {
                    CALLF(message_set_table_string, 0, CALLF(nation_adjective, U16(tribe)));
                    result = 1;
                    CALLF(message_set_string, 1, colony_field(COLONY_NAME), DS);
                    set_message_number(0, asked);
                    set_message_number(1, colony_goods(FOOD));
                    if (human) {
                        redraw_unit_tile(S16(entry_arg(saved, 2)));
                        choice = show_leader(INDIAN_BEG_FOOD_SECTION);
                    } else
                        choice = nation == 2 ? 1 : 2;
                    if (choice == 2) {
                        add_colony_goods(FOOD, S16(-asked));
                        set_data_word(village_alarm_field, 0);
                        change = (data_byte(village_field(VILLAGE_FLAGS)) & VILLAGE_FLAGS_CAPITAL) ? -10 : -5;
                        calm_tribe(nation, change);
                        gave = 1;
                        if (!angry && CALLF(random_between, 0, data_byte(DIFFICULTY)) != 0)
                            goto done;
                        angry = 1;
                        set_data_word(mood_field, 2);
                    } else {
                        set_data_word(village_alarm_field,
                                      U16(data_word(village_alarm_field) + (S16(data_word(village_alarm_field)) >> 1)));
                        change = S16(((data_byte(DIFFICULTY) + 1) >> 1) + 1);
                        if (data_byte(village_field(VILLAGE_FLAGS)) & VILLAGE_FLAGS_CAPITAL)
                            change = S16(change << 1);
                        if (friendly)
                            change = S16(change >> 1);
                        /* (the original raises the tribe's alarm toward itself: a write past the
                         * alarm table into the next tribe's record, which turns the Arawaks into
                         * Aztecs or Incas and the Tupi's into colony 0's name: FIX_TRIBE_ALARM) */
                        CALLF(tribe_change_alarm, U16(selected_tribe()),
                              U16(fix_enabled(FIX_TRIBE_ALARM) ? nation : tribe), U16(change), 0);
                        if (data_word(mood_field) == 2)
                            set_data_word(mood_field, 0);
                        if (angry)
                            goto done;
                    }
                }
            }
        }
    }
    if (angry) {
        /* a generous brave */
        if (colony < 0)
            goto done;
        set_data_word(mood_field, 2);
        CALLF(colony_select, U16(colony));
        capacity = S16(CALLF0(selected_colony_storage_capacity));
        set_data_word(village_alarm_field, 0);
        CALLF(message_set_table_string, 0, CALLF(nation_adjective, U16(tribe)));
        uint8_t mission = data_byte(village_field(VILLAGE_MISSION));
        if ((mission & 0x0f) == (uint16_t)nation) {
            int16_t chance = S16(data_byte(tribe_field(TRIBE_LEVEL)) + 2);
            if (mission & VILLAGE_MISSION_JESUIT)
                chance = S16(chance << 1);
            if (S16(CALLF(random_between, 0, 15)) < chance) {
                if (human) {
                    CALLF(message_set_string, 0, colony_field(COLONY_NAME), DS);
                    show_leader(INDIANS_CONVERT_SECTION);
                }
                int16_t convert = S16(CALLF(unit_create, COLONIST, data_byte(colony_field(COLONY_NATION)),
                                            data_byte(colony_field(COLONY_X)), data_byte(colony_field(COLONY_Y))));
                set_entry_arg(saved, 2, U16(convert));
                if (convert < 0)
                    goto done;
                set_unit_byte(convert, UNIT_SPECIALTY, INDIAN_CONVERT);
                goto happened;
            }
        }
        if (S16(data_word(VILLAGE_CARGO_SCORES)) > S16(data_word(VILLAGE_CARGO_DEMAND)) && !gave && colony_goods(FOOD) <= 25) {
            int16_t given = S16(75 - colony_goods(FOOD));
            set_message_number(0, given);
            add_colony_goods(FOOD, given);
            if (human) {
                redraw_unit_tile(S16(entry_arg(saved, 2)));
                show_leader(INDIAN_GIVE_FOOD_SECTION);
            }
            goto happened;
        }
        set_data_word(VILLAGE_CARGO_SCORES, 0);
        for (int16_t c = 0; c < CARGO_COUNT; c++) {
            WB(SS, (uint16_t)(order + c), (uint8_t)c);
            if (colony_goods(c) > S16(capacity - 10))
                set_data_word((uint16_t)(VILLAGE_CARGO_SCORES + c * 2), 1);
        }
        AX = CARGO_COUNT;
        call_far_function_popping(sort_keys_with_bytes, 4, VILLAGE_CARGO_SCORES, DS, order, SS);
        int16_t pick = S16(CALLF(random_between, 1, 3));
        for (;;) {
            int ok = 1;
            cargo = (int8_t)RB(SS, (uint16_t)(bp - 0x1a - pick));
            if (cargo == SILVER && data_byte(tribe_field(TRIBE_LEVEL)) < 2)
                ok = 0;
            if (cargo == FOOD)
                ok = 0;
            if (!ok)
                pick++;
            else
                break;
        }
        uint16_t price = data_byte((uint16_t)(EUROPEAN_SELL_PRICES + data_byte(colony_field(COLONY_NATION)) * 16 + cargo));
        amount = S16(100 / (int16_t)(price + 1));
        int16_t most = S16(data_word((uint16_t)(VILLAGE_CARGO_SCORES + 0x20 - pick * 2)) + 5);
        if (amount > most)
            amount = most;
        if (amount > 100)
            amount = 100;
        if (amount < 5)
            amount = 5;
        if (amount > S16(capacity - colony_goods(cargo)))
            amount = S16(capacity - colony_goods(cargo));
        if (amount < 2)
            amount = 2;
        CALLF(message_set_string, 1, colony_field(COLONY_NAME), DS);
        set_message_number(0, amount);
        CALLF(message_set_table_string, 2, cargo_name(cargo));
        add_colony_goods(cargo, amount);
        if (human) {
            redraw_unit_tile(S16(entry_arg(saved, 2)));
            show_leader(INDIAN_GIVE_STUFF_SECTION);
        }
        goto happened;
    }
    /* a demanding brave */
again:
    if (data_word(mood_field) == 2 || (colony < 0 && wagon < 0)) {
        if (human) {
            CALLF(message_set_table_string, 0, CALLF(nation_adjective, U16(tribe)));
            CALLF(message_set_table_string, 1, CALLF(nation_people_name, U16(nation)));
            show_leader(INDIAN_COMMENT_SECTION);
        }
        set_data_word(village_alarm_field, 0);
        goto done;
    }
    if (colony >= 0) {
        CALLF(colony_select, U16(colony));
        int16_t best = 0;
        cargo = -1;
        for (int16_t c = 0; c < CARGO_COUNT; c++) {
            int16_t have = colony_goods(c);
            if (have > 100)
                have = 100;
            int16_t worth = data_byte((uint16_t)(EUROPEAN_SELL_PRICES + nation * 16 + c));
            if (c == HORSES)
                worth = S16(worth - (int8_t)data_byte(tribe_field(TRIBE_HORSE_HERDS)) + 10);
            if (c == MUSKETS)
                worth = S16(worth + S16(CALLF(random_between, 1, 4)) - data_byte(tribe_field(TRIBE_LEVEL)) +
                            data_byte(DIFFICULTY) + 4);
            int16_t value = S16(worth * have);
            if (value > best) {
                best = value;
                cargo = c;
                amount = have;
            }
        }
        if (cargo < 0) {
            colony = -1;
            goto again;
        }
        set_data_word(mood_field, 1);
        if (CALLF(random_between, 0, U16(data_byte(DIFFICULTY) + 1)) == 0)
            amount = S16(amount >> 1);
        CALLF(message_set_table_string, 0, CALLF(nation_adjective, U16(nation)));
        CALLF(message_set_table_string, 1, CALLF(nation_adjective, U16(tribe)));
        CALLF(message_set_table_string, 2, cargo_name(cargo));
        CALLF(message_set_string, 3, colony_field(COLONY_NAME), DS);
        set_message_number(0, amount);
        if (human) {
            CALLF(music_change_mood, tribe_mood_music());
            redraw_unit_tile(S16(entry_arg(saved, 2)));
            choice = show_leader(INDIAN_CITY_SECTION);
        } else {
            choice = 2;
            if (cargo == MUSKETS)
                choice = 1;
            if (CALLF(unit_stack_total, U16(ai_stack_at(nx, ny)), STACK_ARMED_LAND_UNITS) != 0)
                choice = 1;
        }
        if (choice != 2)
            goto refused;
        set_data_word(village_alarm_field, 0);
        calm_tribe(nation, S16(S16(best << 2) / -100));
        add_colony_goods(cargo, S16(-amount));
        brave = S16(entry_arg(saved, 2));
        if (cargo == MUSKETS) {
            if (!CALLF(unit_is_armed, U16(brave)))
                set_unit_byte(brave, UNIT_TYPE, (uint8_t)(unit_type_of(brave) + 1));
            else
                set_data_byte(tribe_field(TRIBE_MUSKETS), (uint8_t)(data_byte(tribe_field(TRIBE_MUSKETS)) + 1));
        }
        if (cargo == HORSES) {
            if (!CALLF(unit_is_mounted, U16(brave)))
                set_unit_byte(brave, UNIT_TYPE, (uint8_t)(unit_type_of(brave) + 2));
            else
                set_data_word(tribe_field(TRIBE_HORSES), (uint16_t)(data_word(tribe_field(TRIBE_HORSES)) + 0x32));
            set_data_byte(tribe_field(TRIBE_HORSE_HERDS), (uint8_t)(data_byte(tribe_field(TRIBE_HORSE_HERDS)) + 1));
        }
        goto happened;
    }
    /* the wagon train's first hold */
    set_data_word(mood_field, 1);
    cargo = S16(CALLF(unit_cargo_type, U16(wagon), 0));
    amount = S16(CALLF(unit_cargo_amount, U16(wagon), 0));
    CALLF(message_set_table_string, 0, CALLF(nation_adjective, U16(nation)));
    CALLF(message_set_table_string, 1, CALLF(nation_adjective, U16(tribe)));
    CALLF(message_set_table_string, 2, cargo_name(cargo));
    set_message_number(0, amount);
    if (human) {
        CALLF(music_change_mood, tribe_mood_music());
        CALLF(map_view_centre_on, U16(nx), U16(ny), 0);
        CALLF(unit_animate_move, U16(mover), 0xc0, 0xffff, U16(x), U16(y), U16(nx), U16(ny));
        CALLF(map_view_draw_area, U16(nx), U16(ny), 2, 2, 1);
        redraw_unit_tile(S16(entry_arg(saved, 2)));
        choice = show_leader(INDIAN_WAGONS_SECTION);
    } else
        choice = 1;
    if (choice == 1) {
        int16_t worth = S16(data_byte((uint16_t)(EUROPEAN_SELL_PRICES + nation * 16 + cargo)) * amount);
        set_data_word(village_alarm_field, 0);
        CALLF(tribe_change_alarm, U16(selected_tribe()), U16(nation), U16(S16(S16(worth << 2) / -100)), 0);
        CALLF(unit_unload_hold, U16(wagon), 0);
        goto happened;
    }
refused:
    set_data_word(village_alarm_field, (uint16_t)(data_word(village_alarm_field) + 0x80));
happened:
    result = 1;
done:
    SP = saved;
    if (result && unit_nation_of(mover) >= EUROPEAN_NATION_COUNT)
        CALLF(unit_use_up_moves, U16(mover));
    AX = U16(result);
#undef village_alarm_field
#undef mood_field
}
