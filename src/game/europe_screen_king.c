/* Europe (overlay 04): the King and the Crown's offers. Training specialists at the Royal
 * University, recruiting the immigrants waiting on the docks, buying artillery and ships; the
 * immigrants the crosses bring (nation_crosses_needed, europe_random_immigrant); the King's taxes
 * (his demands for money, his answers to petitions, the tax rises of each Europe turn) and his
 * wars between the European nations; a new game's nations and prices. */
#include "game.h"
#include "lift.h"
#include "europe_screen.h"

/* ---- helpers ---- */

static int is_human(int16_t nation)
{
    return nation < EUROPEAN_NATION_COUNT &&
           data_byte((uint16_t)(PLAYERS + nation * PLAYER_SIZE + PLAYER_CONTROL)) == 0;
}

static uint8_t difficulty(void) { return data_byte(DIFFICULTY); }

static uint16_t record_field(uint16_t field) { return (uint16_t)(europe_nation_record() + field); }
static uint8_t record_byte(uint16_t field) { return data_byte(record_field(field)); }
static void set_record_byte(uint16_t field, uint8_t value) { set_data_byte(record_field(field), value); }
static uint16_t record_word(uint16_t field) { return data_word(record_field(field)); }
static void set_record_word(uint16_t field, uint16_t value) { set_data_word(record_field(field), value); }

static int32_t record_gold(void)
{
    return (int32_t)(record_word(EUROPEAN_NATION_GOLD) | (uint32_t)record_word(EUROPEAN_NATION_GOLD + 2) << 16);
}
static void set_record_gold(int32_t gold)
{
    set_record_word(EUROPEAN_NATION_GOLD, (uint16_t)gold);
    set_record_word(EUROPEAN_NATION_GOLD + 2, (uint16_t)((uint32_t)gold >> 16));
}

static int16_t random_number(int16_t low, int16_t high)
{
    return (int16_t)call_far_function(random_between, 2, (uint16_t)low, (uint16_t)high);
}

static int has_father(int16_t nation, int father)
{
    return call_far_function(nation_has_founding_father, 2, (uint16_t)nation, (uint16_t)father) != 0;
}

/* message_load of a GAME.TXT section: the message, or a null pointer. */
static FarPointer load_message(uint16_t section)
{
    AX = section;
    BX = GAME_TEXT_FILE;
    DX = 0;
    call_far_function(message_load, 0);
    return far_pointer(DX, AX);
}

/* message_show of a GAME.TXT section: the answer. */
static int16_t show_message(uint16_t section)
{
    AX = section;
    BX = GAME_TEXT_FILE;
    DX = 0;
    return (int16_t)call_far_function(message_show, 0);
}

static void free_message(FarPointer message)
{
    call_far_function_popping(memory_free, 2, message.offset, message.segment);
}

static void add_element(FarPointer message, FarPointer text, uint16_t line)
{
    call_far_function(message_add_element, 5, message.offset, message.segment, text.offset, text.segment, line);
}

static void disable_element(FarPointer message, uint16_t line)
{
    call_far_function(message_element_set_disabled, 4, message.offset, message.segment, line, 1);
}

/* A choice list: its flag 1 and 8 lines at most per page (as the menus of Europe set them). */
static void set_menu_options(FarPointer message, int list)
{
    if (list)
        set_far_byte(message, 0xa, (uint8_t)(far_byte(message, 0xa) | 1));
    set_far_word(message, 0x22, 8);
}

static FarPointer table_string(uint16_t index)
{
    call_far_function(string_table_entry_far, 1, index);
    return far_pointer_result();
}

static void set_message_number(uint16_t slot, int32_t number)
{
    call_far_function(message_set_number, 3, slot, (uint16_t)number, (uint16_t)((uint32_t)number >> 16));
}

/* "<name> |   (Cost: <price>)" into text (the train and purchase menus' lines); `name` is already
 * there; num: a buffer for the number. */
static void append_cost(uint16_t text, uint16_t num, uint16_t separator, int16_t price)
{
    call_far_function(text_append_space, 1, text);
    call_far_function(crt_strcat, 2, text, separator);
    call_far_function(text_append_table_string, 2, text, data_word(LABEL_COST));
    call_far_function(text_append_space, 1, text);
    call_far_function(crt_itoa, 3, (uint16_t)price, num, 10);
    call_far_function(crt_strcat, 2, text, num);
    call_far_function(text_append_table_string, 2, text, data_word(LABEL_COST_END));
}

static uint16_t unit_type_word(int type, uint16_t field)
{
    return data_word((uint16_t)(UNIT_TYPES + type * UNIT_TYPE_SIZE + field));
}

static uint16_t specialty_expert_name(int specialty) { return data_word((uint16_t)(JOBS + specialty * JOB_SIZE + JOB_EXPERT_NAME)); }
static int16_t expert_price(int specialty) { return (int16_t)data_word((uint16_t)(JOBS + specialty * JOB_SIZE + JOB_EXPERT_PRICE)); }

/* ---- the Royal University ---- */

/* The specialists the King trains, by price (those with a price), 20 a page (one page): the one
 * chosen appears on the docks, paid for. F1 shows the specialty in the Colonizopedia. */
LIFTED_FAR_UNCHECKED(europe_train) /* void (void) */
{
    enum { PAGES = 1, PER_PAGE = 20 };
    uint16_t saved = SP;
    uint16_t keys = stack_reserve(0x38), specialties = stack_reserve(0x1c);
    uint16_t text = stack_reserve(0x54), num = stack_reserve(0x16);
    FarPointer message = far_pointer(0, 0);
    int16_t page = 0, count = 0;
    for (int16_t i = 0; i < NO_SPECIALTY; i++) {
        if (expert_price(i) > 0) {
            WW(SS, (uint16_t)(keys + 2 * count), (uint16_t)expert_price(i));
            WB(SS, (uint16_t)(specialties + count), (uint8_t)i);
            count++;
        }
    }
    AX = (uint16_t)count;
    call_far_function_popping(sort_keys_with_bytes, 4, keys, SS, specialties, SS);
    for (;;) {
        message = load_message(KING_RECRUIT_SECTION);
        if (far_pointer_is_null(message))
            break;
        set_menu_options(message, 1);
        int16_t index = 0;
        if (page == 0)
            add_element(message, table_string(data_word(LABEL_NO_SPECIALTY)), 1);
        else
            add_element(message, table_string(data_word(LABEL_MORE)), MENU_PREVIOUS_PAGE);
        for (int16_t i = 0; i < count; i++, index++) {
            int specialty = RB(SS, (uint16_t)(specialties + i));
            if (page * PER_PAGE > index || (page + 1) * PER_PAGE <= index)
                continue;
            WB(SS, text, 0);
            call_far_function(text_append_table_string, 2, text, specialty_expert_name(specialty));
            int16_t price = expert_price(specialty);
            append_cost(text, num, COST_SEPARATOR, price);
            add_element(message, far_pointer(SS, text), (uint16_t)(specialty + 2));
            if (record_gold() < price)
                disable_element(message, (uint16_t)(specialty + 2));
        }
        if (PAGES - 1 > page)
            add_element(message, table_string(data_word(LABEL_MORE)), MENU_NEXT_PAGE);
        set_data_word(MESSAGE_HELP_AVAILABLE, 1);
        int16_t choice = (int16_t)call_far_function(message_run, 2, message.offset, message.segment);
        free_message(message);
        message = far_pointer(0, 0);
        if (choice < 2)
            break;
        if (choice == MENU_PREVIOUS_PAGE)
            page--;
        if (choice == MENU_NEXT_PAGE)
            page++;
        if (data_word(MESSAGE_HELP_REQUESTED) && choice != MENU_PREVIOUS_PAGE && choice != MENU_NEXT_PAGE) {
            call_far_function(pedia_show_job, 1, (uint16_t)(choice - 2));
            call_far_function(europe_screen_reload, 0);
            continue;
        }
        if (choice >= MENU_PREVIOUS_PAGE)
            continue;
        int specialty = choice - 2;
        int16_t price = expert_price(specialty);
        if ((int16_t)call_far_function(europe_create_unit, 1, (uint16_t)specialty) >= 0) {
            set_record_gold(record_gold() - price);
            call_far_function(europe_count_dock_units, 0);
            call_far_function(europe_screen_redraw, 0);
        }
        break;
    }
    if (!far_pointer_is_null(message))
        free_message(message);
    SP = saved;
    return_nothing();
}

/* ---- the King's taxes ---- */

/* The King asks for money (MESSAGE_NUMBERS[0]): paid (the human player: if accepted, KINGFUND)
 * by a tax rise; at 60% or more, no (KINGNO). */
LIFTED_FAR_UNCHECKED(king_demand_tax_increase) /* void (void) */
{
    int human = is_human(europe_nation());
    if ((int8_t)record_byte(EUROPEAN_NATION_TAX_RATE) >= 60) {
        if (human)
            show_message(KING_NO_SECTION);
        return_nothing();
        return;
    }
    int16_t level = human ? difficulty() : 0;
    int16_t hundreds = (int16_t)(6 - ((record_byte(EUROPEAN_NATION_TAX_DEMANDS) + 1) >> 1) - level);
    if (hundreds < 1)
        hundreds = 1;
    int16_t amount = (int16_t)(hundreds * 100);
    set_data_word(MESSAGE_NUMBERS, (uint16_t)amount);
    set_data_word(MESSAGE_NUMBERS + 2, (uint16_t)((int32_t)amount >> 16));
    if (human && show_message(KING_FUND_SECTION) != 1) {
        return_nothing();
        return;
    }
    set_record_gold(record_gold() + amount);
    call_far_function(nation_change_tax_rate, 2, KING_TAX_SECTION,
                      (uint16_t)(record_byte(EUROPEAN_NATION_TAX_DEMANDS) + (difficulty() >> 1) + 5));
    set_record_byte(EUROPEAN_NATION_TAX_DEMANDS, (uint8_t)(record_byte(EUROPEAN_NATION_TAX_DEMANDS) + 1));
    if (human)
        call_far_function(europe_screen_redraw, 0);
    return_nothing();
}

/* The colonists petition against the tax: with the tax high enough, the King may lower it
 * (KINGLOWER), more often refuses (KINGNOTHING); otherwise he raises it (KINGRAISE). */
LIFTED_FAR_UNCHECKED(king_answer_tax_petition) /* void (void) */
{
    int8_t tax = (int8_t)record_byte(EUROPEAN_NATION_TAX_RATE);
    if (tax > 1) {
        int16_t step = (int16_t)((difficulty() & 0xfe) * 2 + 4);
        int16_t limit = (int16_t)(step * ((int16_t)data_word(TURN) / 400 + 1));
        if ((int8_t)(limit + 5) < tax) {
            if (tax <= (int8_t)limit || random_number(1, (int16_t)(difficulty() + 1)) != 1) {
                show_message(KING_NOTHING_SECTION);
                return_nothing();
                return;
            }
            int16_t lower = (int16_t)-random_number(1, (int16_t)(5 - difficulty()));
            call_far_function(nation_change_tax_rate, 2, KING_LOWER_SECTION, (uint16_t)lower);
            return_nothing();
            return;
        }
    }
    int16_t raise = (int16_t)(random_number(1, difficulty()) * 2);
    call_far_function(nation_change_tax_rate, 2, KING_RAISE_SECTION, (uint16_t)raise);
    return_nothing();
}

/* ---- immigrants ---- */

/* The specialty of a new immigrant on the docks (NO_SPECIALTY: a free colonist). Unless `any`,
 * petty criminals and indentured servants come first, less often on the easier levels and not
 * with William Brewster; otherwise a specialty from the nation's sequence, not one already
 * waiting (all three experts: a free colonist). */
LIFTED_FAR(europe_random_immigrant) /* char (int any) */
{
    int16_t tries = 0, result;
    int16_t nation = europe_nation();
    if (!arg_far(0)) {
        int16_t level = is_human(nation) ? difficulty() : 1;
        int16_t r = random_number(1, 15);
        level++;
        if ((level + 2) >> 1 >= r) {
            result = has_father(nation, WILLIAM_BREWSTER) ? NO_SPECIALTY : PETTY_CRIMINAL;
            return_byte((uint8_t)result);
            return;
        }
        r = random_number(1, 10);
        if ((level + 2) >> 1 >= r) {
            result = has_father(nation, WILLIAM_BREWSTER) ? NO_SPECIALTY : INDENTURED_SERVANT;
            return_byte((uint8_t)result);
            return;
        }
        r = random_number(1, 8);
        if ((level + 2) >> 1 >= r) {
            return_byte(NO_SPECIALTY);
            return;
        }
    }
    uint16_t saved = SP;
    uint16_t state = stack_reserve(2);
    for (;;) {
        int not_expert = 0;
        for (int i = 0; i < DOCK_RECRUIT_COUNT; i++)
            if (!call_far_function(specialty_is_expert, 1, record_byte((uint16_t)(EUROPEAN_NATION_DOCK_RECRUITS + i))))
                not_expert = 1;
        if (!not_expert) {
            result = NO_SPECIALTY;
            break;
        }
        do {
            WW(SS, state, record_byte(EUROPEAN_NATION_IMMIGRANT_SEQUENCE));
            set_record_byte(EUROPEAN_NATION_IMMIGRANT_SEQUENCE, (uint8_t)call_far_function(lfsr_step, 2, state, 0x14));
            result = (record_byte(EUROPEAN_NATION_IMMIGRANT_SEQUENCE) + record_byte(EUROPEAN_NATION_IMMIGRANT_OFFSET)) & 0x1f;
        } while (result >= 25);
        switch (result) {
        case EXPERT_TEACHER: result = MASTER_CARPENTER; break;
        case FREE_COLONIST: result = SEASONED_SCOUT; break;
        case MASTER_SUGAR_PLANTER: result = EXPERT_FISHERMAN; break;
        case MASTER_TOBACCO_PLANTER: result = EXPERT_LUMBERJACK; break;
        case MASTER_COTTON_PLANTER: result = EXPERT_FARMER; break;
        case EXPERT_FUR_TRAPPER: result = EXPERT_ORE_MINER; break;
        case VETERAN_DRAGOON: result = MASTER_CARPENTER; break;
        }
        if (++tries > 100)
            break;
        int waiting = 0;
        for (int i = 0; i < DOCK_RECRUIT_COUNT; i++)
            if (record_byte((uint16_t)(EUROPEAN_NATION_DOCK_RECRUITS + i)) == result)
                waiting = 1;
        if (!waiting)
            break;
    }
    SP = saved;
    return_byte((uint8_t)result);
}

/* Recruiting one of the three immigrants on the docks (RECRUIT: the price rises with the recruits
 * bought, falls with the crosses made). `free`: a Lost City Rumour's (LOSTCITY0), `chosen`:
 * William Brewster's choice when the crosses bring one (RECRUITCHOOSE); both free. A computer
 * player takes the second. The immigrant chosen is replaced. */
LIFTED_FAR_UNCHECKED(europe_recruit) /* void (int free, int chosen) */
{
    uint16_t is_free = arg_far(0), chosen = arg_far(1);
    uint16_t saved = SP;
    uint16_t text = stack_reserve(0x54);
    FarPointer message = far_pointer(0, 0);
    int16_t full = (int16_t)((record_byte(EUROPEAN_NATION_RECRUITS_BOUGHT) + difficulty() + 7) * 20);
    int16_t lowest = (int16_t)(full / 5);
    if (lowest < 100)
        lowest = 100;
    int32_t divisor = -1 - (int32_t)(int16_t)record_word(EUROPEAN_NATION_CROSSES_NEEDED);
    int32_t dividend = (int32_t)(int16_t)(full - lowest) * (int16_t)record_word(EUROPEAN_NATION_CROSSES);
    int16_t price = (int16_t)(full + (int16_t)call_far_function_popping(crt_long_divide, 4, (uint16_t)dividend,
                                                                       (uint16_t)((uint32_t)dividend >> 16),
                                                                       (uint16_t)divisor,
                                                                       (uint16_t)((uint32_t)divisor >> 16)));
    if (price < 10)
        price = 10;
    if (is_free || chosen)
        price = 0;
    set_data_word(MESSAGE_NUMBERS, (uint16_t)price);
    set_data_word(MESSAGE_NUMBERS + 2, (uint16_t)((int32_t)price >> 16));
    for (;;) {
        uint16_t section;
        if (is_free) {
            set_data_word(MESSAGE_ADVISOR, 3);
            section = LOST_CITY_RECRUIT_SECTION;
        } else if (chosen) {
            set_data_word(MESSAGE_ADVISOR, 4);
            call_far_function(message_set_table_string, 2, 0,
                              data_word((uint16_t)(HOME_PORT_NAMES + 2 * europe_nation())));
            section = RECRUIT_CHOOSE_SECTION;
        } else {
            set_data_word(MESSAGE_ADVISOR, 2);
            section = RECRUIT_SECTION;
        }
        message = load_message(section);
        if (far_pointer_is_null(message))
            break;
        set_menu_options(message, !is_free && !chosen);
        if (!is_free && !chosen) {
            WB(SS, text, 0);
            call_far_function(text_append_open_parenthesis, 1, text);
            call_far_function(text_append_table_string, 2, text, data_word(LABEL_NO_SPECIALTY));
            call_far_function(text_append_close_parenthesis, 1, text);
            add_element(message, far_pointer(SS, text), 0);
        }
        for (int16_t i = 0; i < DOCK_RECRUIT_COUNT; i++) {
            int specialty = record_byte((uint16_t)(EUROPEAN_NATION_DOCK_RECRUITS + i));
            if (specialty == NO_SPECIALTY)
                specialty = FREE_COLONIST;
            WB(SS, text, 0);
            call_far_function(text_append_table_string, 2, text, specialty_expert_name(specialty));
            add_element(message, far_pointer(SS, text), (uint16_t)(i + 1));
            if (record_gold() < price)
                disable_element(message, (uint16_t)(i + 1));
        }
        set_data_word(MESSAGE_HELP_REQUESTED, 0);
        int16_t choice;
        if (is_human(europe_nation())) {
            set_data_word(MESSAGE_HELP_AVAILABLE, 1);
            choice = (int16_t)(call_far_function(message_run, 2, message.offset, message.segment) - 1);
        } else {
            choice = 1;
        }
        if (choice < 0)
            break;
        int specialty = record_byte((uint16_t)(EUROPEAN_NATION_DOCK_RECRUITS + choice));
        if (data_word(MESSAGE_HELP_REQUESTED)) {
            /* (the message is not freed) */
            if (specialty == NO_SPECIALTY)
                specialty = FREE_COLONIST;
            call_far_function(pedia_show_job, 1, (uint16_t)specialty);
            call_far_function(europe_screen_reload, 0);
            continue;
        }
        if (!is_free)
            set_record_word(EUROPEAN_NATION_CROSSES, 0);
        if ((int16_t)call_far_function(europe_create_unit, 1, (uint16_t)specialty) < 0)
            break;
        set_record_gold(record_gold() - price);
        uint8_t next = (uint8_t)call_far_function(europe_random_immigrant, 1, 0);
        set_record_byte((uint16_t)(EUROPEAN_NATION_DOCK_RECRUITS + choice), next);
        if (!is_free && !chosen) {
            int16_t bought = (int16_t)(record_byte(EUROPEAN_NATION_RECRUITS_BOUGHT) + 1);
            if (bought > 180)
                bought = 180;
            set_record_byte(EUROPEAN_NATION_RECRUITS_BOUGHT, (uint8_t)bought);
            call_far_function(europe_count_dock_units, 0);
            call_far_function(europe_screen_redraw, 0);
        }
        break;
    }
    set_data_word(MESSAGE_ADVISOR, 0xffff);
    if (!far_pointer_is_null(message))
        free_message(message);
    SP = saved;
    return_nothing();
}

/* ---- purchases ---- */

/* Artillery (100 more for each bought) and ships: the one chosen, confirmed (REALLYBUY), appears
 * in Europe, paid for (a land unit on sentry). F1 shows it in the Colonizopedia. */
LIFTED_FAR_UNCHECKED(europe_purchase) /* void (void) */
{
    uint16_t saved = SP;
    uint16_t text = stack_reserve(0x52), num = stack_reserve(0x16);
    FarPointer message = far_pointer(0, 0);
    for (;;) {
        set_data_word(MESSAGE_ADVISOR, 2);
        message = load_message(PURCHASE_SECTION);
        if (far_pointer_is_null(message))
            break;
        set_menu_options(message, 1);
        add_element(message, table_string(data_word(LABEL_NO_SPECIALTY)), 1);
        for (int16_t i = 0; i < PURCHASE_COUNT; i++) {
            uint16_t offer = (uint16_t)(PURCHASES + i * PURCHASE_SIZE);
            int type = data_byte((uint16_t)(offer + PURCHASE_UNIT_TYPE));
            int16_t price = (int16_t)data_word((uint16_t)(offer + PURCHASE_PRICE));
            if (type == ARTILLERY)
                price = (int16_t)(price + (int16_t)record_word(EUROPEAN_NATION_ARTILLERY_BOUGHT) * 100);
            FarPointer name = table_string(unit_type_word(type, UNIT_TYPE_NAME));
            call_far_function(crt_far_strcpy, 4, text, SS, name.offset, name.segment);
            append_cost(text, num, COST_SEPARATOR_2, price);
            add_element(message, far_pointer(SS, text), (uint16_t)(i + 2));
            if (record_gold() < price)
                disable_element(message, (uint16_t)(i + 2));
        }
        set_data_word(MESSAGE_HELP_AVAILABLE, 1);
        int16_t choice = (int16_t)call_far_function(message_run, 2, message.offset, message.segment);
        free_message(message);
        message = far_pointer(0, 0);
        if (choice < 2)
            break;
        uint16_t offer = (uint16_t)(PURCHASES + (choice - 2) * PURCHASE_SIZE);
        int16_t price = (int16_t)data_word((uint16_t)(offer + PURCHASE_PRICE));
        int type = data_byte((uint16_t)(offer + PURCHASE_UNIT_TYPE));
        if (data_word(MESSAGE_HELP_REQUESTED)) {
            call_far_function(pedia_show_unit, 1, (uint16_t)type);
            call_far_function(europe_screen_reload, 0);
            continue;
        }
        if (type == ARTILLERY) {
            price = (int16_t)(price + (int16_t)record_word(EUROPEAN_NATION_ARTILLERY_BOUGHT) * 100);
            set_record_word(EUROPEAN_NATION_ARTILLERY_BOUGHT, (uint16_t)(record_word(EUROPEAN_NATION_ARTILLERY_BOUGHT) + 1));
        }
        call_far_function(message_set_table_string, 2, 0, unit_type_word(type, UNIT_TYPE_NAME));
        set_message_number(0, price);
        if (call_far_function(message_show_with_advisor, 2, REALLY_BUY_SECTION, 2) != 1)
            break;
        set_record_gold(record_gold() - price);
        uint16_t place = (uint16_t)europe_position();
        int16_t unit = (int16_t)call_far_function(unit_create, 4, (uint16_t)type, (uint16_t)europe_nation(), place, place);
        if (unit < 0)
            break;
        uint8_t unit_type = unit_byte(unit, UNIT_TYPE);
        set_unit_byte(unit, UNIT_ORDERS, unit_type >= CARAVEL && unit_type <= MAN_O_WAR ? ORDERS_NONE : ORDERS_SENTRY);
        set_unit_byte(unit, 0x09, record_byte(EUROPEAN_NATION_NEW_UNIT_09));
        set_unit_byte(unit, 0x0a, record_byte(EUROPEAN_NATION_NEW_UNIT_09 + 1));
        call_far_function(europe_screen_draw, 0);
        break;
    }
    set_data_word(MESSAGE_ADVISOR, 0xffff);
    if (!far_pointer_is_null(message))
        free_message(message);
    SP = saved;
    return_nothing();
}

/* ---- the Europe turn ---- */

/* The crosses the nation needs for its next immigrant: from its colonists (twice, plus 8, at most
 * 4000; less for the computer players on the easier levels, and England two thirds); *change gets
 * 2 (the crosses' rise), or -2 for each unit in Europe with a job once an immigrant came. */
LIFTED_FAR(nation_crosses_needed) /* int (int nation, int *change) */
{
    uint8_t nation = (uint8_t)arg_far(0);
    uint16_t change = arg_far(1);
    set_data_word(change, 2);
    int16_t total = 0;
    for (int16_t colony = 0; colony < (int16_t)data_word(COLONY_COUNT); colony++) {
        uint16_t record = (uint16_t)(COLONIES + colony * COLONY_SIZE);
        if (data_byte((uint16_t)(record + COLONY_NATION)) == nation)
            total = (int16_t)(total + (int8_t)data_byte((uint16_t)(record + COLONY_POPULATION)));
    }
    for (int16_t unit = 0; unit < (int16_t)data_word(UNIT_COUNT); unit++) {
        if ((unit_byte(unit, UNIT_NATION) & 0xf) != nation)
            continue;
        total++;
        if ((uint8_t)(unit_byte(unit, UNIT_X) - nation) != (uint8_t)EUROPE_POSITION)
            continue;
        if ((int16_t)call_far_function(unit_job, 1, (uint16_t)unit) < 0)
            continue;
        if (!(data_byte((uint16_t)(EUROPEAN_NATIONS + (int16_t)arg_far(0) * EUROPEAN_NATION_SIZE + EUROPEAN_NATION_FLAGS)) &
              EUROPEAN_NATION_FLAG_IMMIGRATED))
            continue;
        if ((int16_t)data_word(change) > 0)
            set_data_word(change, 0xfffe);
        else
            set_data_word(change, (uint16_t)(data_word(change) - 2));
    }
    if (total < 4000)
        total = (int16_t)(total << 1);
    total = (int16_t)(total + 8);
    if (total > 4000)
        total = 4000;
    int16_t needed = total;
    if (!is_human(europe_nation()))
        needed = (int16_t)((int16_t)((8 - difficulty()) * total) >> 3);
    if (europe_nation() == 0)
        needed = (int16_t)((int16_t)(needed << 1) / 3);
    AX = (uint16_t)needed;
}

/* The King may declare war on a nation at peace with this one (the human player's, after some
 * turns, without Benjamin Franklin, and not at war with another), sending a fund and veteran
 * soldiers (KINGNEWWAR). */
LIFTED_FAR_UNCHECKED(king_declare_war) /* void (void) */
{
    int16_t at_peace = 0, at_war = 0, their_factor = 0, our_factor = 0;
    int16_t nation = europe_nation();
    if (!is_human(nation) || has_father(nation, BENJAMIN_FRANKLIN) ||
        (int16_t)((difficulty() + 2) * (int16_t)data_word(TURN)) < 800) {
        return_nothing();
        return;
    }
    for (int16_t other = 0; other < EUROPEAN_NATION_COUNT; other++) {
        if (other == nation || (int16_t)data_word(TORY_NATION) == other ||
            (data_byte((uint16_t)(EUROPEAN_NATIONS + other * EUROPEAN_NATION_SIZE + EUROPEAN_NATION_FLAGS)) &
             EUROPEAN_NATION_FLAG_NO_WAR))
            continue;
        call_far_function(nation_relation, 2, (uint16_t)nation, (uint16_t)other);
        if (call_far_function(nation_relation, 2, (uint16_t)nation, (uint16_t)other) & RELATION_PEACE)
            at_peace++;
        if ((call_far_function(nation_relation, 2, (uint16_t)nation, (uint16_t)other) & (RELATION_PEACE | RELATION_MET)) ==
            RELATION_MET) {
            at_war++;
            for (int16_t k = 1; k < 15; k++) {
                if ((uint16_t)((nation << 4) + 0x94e6) && (uint16_t)((other << 4) + 0x94e6)) {
                    their_factor = (int16_t)(their_factor + data_word((uint16_t)(NATION_WAR_FACTOR + 2 * other)));
                    our_factor = (int16_t)(our_factor + data_word((uint16_t)(NATION_WAR_FACTOR + 2 * nation)));
                }
            }
        }
    }
    if (!at_peace || at_war || our_factor < their_factor) {
        return_nothing();
        return;
    }
    call_far_function(random_reseed, 1, data_word(GAME_RANDOM_SEED));
    if (difficulty() < random_number(0, (int16_t)(((at_war + 2) * 2 - at_peace) * 20))) {
        return_nothing();
        return;
    }
    int16_t enemy;
    for (;;) {
        enemy = random_number(0, 3);
        if (enemy == nation)
            continue;
        if (!(call_far_function(nation_relation, 2, (uint16_t)nation, (uint16_t)enemy) & RELATION_PEACE))
            continue;
        if (data_byte((uint16_t)(EUROPEAN_NATIONS + enemy * EUROPEAN_NATION_SIZE + EUROPEAN_NATION_FLAGS)) &
            EUROPEAN_NATION_FLAG_NO_WAR)
            continue;
        break;
    }
    int16_t units = 1;
    int16_t fund = (int16_t)((difficulty() + 1) * 100);
    uint8_t ours = data_byte((uint16_t)(NATION_MILITARY + nation)), theirs = data_byte((uint16_t)(NATION_MILITARY + enemy));
    if (ours < theirs) {
        int16_t difference = (int16_t)(theirs - ours);
        units = (int16_t)((difference >> 3) + 1);
        fund = (int16_t)(fund + difference * 25);
    }
    if (6 - difficulty() <= units)
        units = (int16_t)(6 - difficulty());
    if ((int16_t)((5 - difficulty()) * 500) <= fund)
        fund = (int16_t)((5 - difficulty()) * 500);
    call_far_function(message_set_table_string, 2, 0, data_word((uint16_t)(DIFFICULTY_NAMES + 2 * difficulty())));
    call_far_function(message_set_string, 3, 1, (uint16_t)(PLAYERS + nation * PLAYER_SIZE), DS);
    call_far_function(message_set_table_string, 2, 2, call_far_function(nation_adjective, 1, (uint16_t)enemy));
    set_message_number(0, fund);
    set_message_number(1, units);
    call_far_function(message_show_with_king, 1, KING_NEW_WAR_SECTION);
    set_record_gold(record_gold() + fund);
    for (int16_t i = 0; i < units; i++) {
        uint16_t place = (uint16_t)(nation + EUROPE_POSITION);
        int16_t unit = (int16_t)call_far_function(unit_create, 4, SOLDIER, (uint16_t)nation, place, place);
        if (unit < 0)
            break;
        set_unit_byte(unit, UNIT_SPECIALTY, VETERAN_SOLDIER);
    }
    call_far_function(nations_remove_relation_flags, 3, (uint16_t)nation, (uint16_t)enemy, RELATION_PEACE);
    call_far_function(nations_add_relation_flags, 3, (uint16_t)nation, (uint16_t)enemy, RELATION_WAR);
    set_data_word((uint16_t)(WAR_DECLARED_TURNS + 2 * enemy), data_word(TURN));
    return_nothing();
}

/* Every so many turns (fewer as the years pass, more on the easier levels) the King may change
 * the tax, below 86%: a roll (with the rebels, the treasury, the nation's statistics and the turn)
 * picks a victory that lowers it (KINGVICTORY), a new wife (KINGWIFE), a war (KINGWAR), the
 * Navigation Act or the Stamp Act. Returns 1 when he did. */
LIFTED_FAR_UNCHECKED(king_raise_tax) /* int (void) */
{
    int16_t nation = europe_nation();
    if (!data_byte((uint16_t)(NATION_COLONY_COUNTS + nation)) || (int16_t)data_word(TURN) < 30) {
        AX = 0;
        return;
    }
    int16_t period = 18;
    if ((int16_t)data_word(YEAR) > 1600)
        period = 15;
    if ((int16_t)data_word(YEAR) > 1700)
        period -= 3;
    if ((int16_t)data_word(YEAR) > 1750)
        period -= 3;
    int16_t level = is_human(nation) ? (int16_t)(difficulty() - 2) : 0;
    period = (int16_t)(period - 2 * level);
    if ((int16_t)data_word(TURN) % period || (int8_t)record_byte(EUROPEAN_NATION_TAX_RATE) > 85) {
        AX = 0;
        return;
    }
    uint16_t saved = SP;
    uint16_t section = stack_reserve(0x50);
    int16_t roll = random_number(1, 1000);
    int32_t gold = record_gold();
    int16_t hundreds = (int16_t)call_far_function_popping(crt_long_divide, 4, (uint16_t)gold,
                                                         (uint16_t)((uint32_t)gold >> 16), 100, 0);
    int16_t bonus = (int16_t)((int16_t)data_word(REBEL_PERCENT) * 2 - (int8_t)record_byte(EUROPEAN_NATION_TAX_RATE));
    bonus = (int16_t)(bonus * 5 + hundreds + data_byte((uint16_t)(NATION_TAX_FACTOR + nation)) +
                      (int16_t)data_word(TURN) / 30);
    roll = (int16_t)(roll + bonus);
    call_far_function(message_set_table_string, 2, 0, data_word((uint16_t)(DIFFICULTY_NAMES + 2 * difficulty())));
    call_far_function(message_set_string, 3, 1, (uint16_t)(PLAYERS + nation * PLAYER_SIZE), DS);
    int16_t change;
    uint16_t name = 0;
    int16_t line = -1;
    if (roll < 100) {
        change = random_number(2, 5);
        if ((int8_t)record_byte(EUROPEAN_NATION_TAX_RATE) <= change)
            change = (int8_t)record_byte(EUROPEAN_NATION_TAX_RATE);
        if (change <= 0) {
            SP = saved;
            AX = 0;
            return;
        }
        change = (int16_t)-change;
        far_string_copy(far_pointer(SS, section), data_pointer(KING_VICTORY_SECTION));
        name = COUNTRIES_SECTION;
        line = (int16_t)((int8_t)data_byte(KING_WAR_COUNTRY) - 1);
    } else if (roll < 650 && (int8_t)data_byte(KING_WIFE_ORDINAL) < 30) {
        change = 1;
        far_string_copy(far_pointer(SS, section), data_pointer(KING_WIFE_SECTION));
        int16_t wife = (int16_t)((int8_t)data_byte(KING_WIFE_ORDINAL) + 1);
        if (wife < 1)
            wife = 1;
        set_data_byte(KING_WIFE_ORDINAL, (uint8_t)wife);
        name = ORDINAL_SECTION;
        line = (int16_t)((int8_t)(uint8_t)wife - 1);
    } else if (roll < 950) {
        change = 2;
        far_string_copy(far_pointer(SS, section), data_pointer(KING_WAR_SECTION));
        int16_t country;
        do
            country = random_number(1, 8);
        while ((int8_t)data_byte(KING_WAR_COUNTRY) == country);
        set_data_byte(KING_WAR_COUNTRY, (uint8_t)country);
        name = COUNTRIES_SECTION_2;
        line = (int16_t)(country - 1);
    } else if (roll < 1100) {
        change = random_number(3, 4);
        far_string_copy(far_pointer(SS, section), data_pointer(KING_NAVIGATION_ACT_SECTION));
    } else {
        change = random_number(5, 8);
        call_far_function(message_set_string, 3, 2, (uint16_t)(PLAYERS + nation * PLAYER_SIZE + PLAYER_COUNTRY_NAME), DS);
        far_string_copy(far_pointer(SS, section), data_pointer(KING_STAMP_ACT_SECTION));
    }
    if (name) {
        call_far_function(text_file_read_section_line, 3, GAME_TEXT_FILE, name, (uint16_t)line);
        call_far_function(message_set_string, 3, 2, TEXT_FILE_LINE, DS);
    }
    set_record_word(EUROPEAN_NATION_TAX_CHANGE, (uint16_t)change);
    call_far_function(nation_change_tax_rate, 2, section, (uint16_t)change);
    SP = saved;
    AX = 1;
}

/* A European nation's turn in Europe (until independence): the market's prices move, the crosses
 * grow; once they are enough an immigrant appears on the docks (UNREST; with William Brewster
 * chosen among the three); the King's tax, or else his war. */
LIFTED_FAR_UNCHECKED(nation_europe_turn) /* void (int nation) */
{
    int16_t nation = (int16_t)arg_far(0);
    if (data_byte(HEADER_FLAGS) & HEADER_FLAG_INDEPENDENCE) {
        return_nothing();
        return;
    }
    call_far_function(european_nation_select, 1, (uint16_t)nation);
    call_far_function(random_reseed, 1, data_word(GAME_RANDOM_SEED));
    set_record_byte(EUROPEAN_NATION_FLAGS, (uint8_t)(record_byte(EUROPEAN_NATION_FLAGS) & ~EUROPEAN_NATION_FLAG_20));
    call_far_function(european_market_adjust_prices, 2, 0, 0xffff);
    uint16_t saved = SP;
    uint16_t change = stack_reserve(2);
    int16_t needed = (int16_t)call_far_function(nation_crosses_needed, 2, (uint16_t)europe_nation(), change);
    set_record_word(EUROPEAN_NATION_CROSSES_NEEDED, (uint16_t)needed);
    int16_t crosses = (int16_t)(record_word(EUROPEAN_NATION_CROSSES) + RW(SS, change));
    if (crosses < 0)
        crosses = 0;
    set_record_word(EUROPEAN_NATION_CROSSES, (uint16_t)crosses);
    SP = saved;
    if (crosses > needed) {
        if (is_human(nation)) {
            call_far_function(music_set_next_mood, 1, 2);
            if (!data_word(BACKGROUND_MUSIC_ON))
                call_far_function(music_change_mood, 1, 2);
        }
        if (has_father(nation, WILLIAM_BREWSTER)) {
            call_far_function(europe_recruit, 2, 0, 1);
        } else {
            set_record_word(EUROPEAN_NATION_CROSSES, 0);
            int16_t which = random_number(0, 2);
            int specialty = record_byte((uint16_t)(EUROPEAN_NATION_DOCK_RECRUITS + which));
            uint8_t next = (uint8_t)call_far_function(europe_random_immigrant, 1, (data_word(TURN) & 3) == 0);
            set_record_byte((uint16_t)(EUROPEAN_NATION_DOCK_RECRUITS + which), next);
            int16_t unit = (int16_t)call_far_function(europe_create_unit, 1, (uint16_t)specialty);
            if (unit >= 0) {
                call_far_function(unit_move_to_bottom_of_stack, 1, (uint16_t)unit);
                if (is_human(nation)) {
                    if (specialty == NO_SPECIALTY)
                        specialty = FREE_COLONIST;
                    call_far_function(message_set_table_string, 2, 0, data_word((uint16_t)(HOME_PORT_NAMES + 2 * nation)));
                    call_far_function(message_set_table_string, 2, 1, specialty_expert_name(specialty));
                    call_far_function(message_show_with_advisor, 2, UNREST_SECTION, 4);
                    if ((data_byte(HEADER_FLAGS) & HEADER_FLAG_TUTORIAL) &&
                        !(data_byte(HEADER_TUTORIAL_SHOWN_2) & TUTORIAL_IMMIGRANT)) {
                        call_far_function(message_show_with_advisor, 2, IMMIGRANT_TUTORIAL_SECTION, 0);
                        set_data_byte(HEADER_TUTORIAL_SHOWN_2, data_byte(HEADER_TUTORIAL_SHOWN_2) | TUTORIAL_IMMIGRANT);
                    }
                }
                set_record_byte(EUROPEAN_NATION_FLAGS, (uint8_t)(record_byte(EUROPEAN_NATION_FLAGS) | EUROPEAN_NATION_FLAG_IMMIGRATED));
            }
        }
        if (is_human(europe_nation())) {
            int16_t first = europe_first_unit();
            if (call_far_function(unit_stack_total, 2, (uint16_t)first, STACK_LARGEST_HOLDS))
                set_data_word(EUROPE_HUMAN_HAS_SHIP, 1);
        }
    }
    if (!call_far_function(king_raise_tax, 0))
        call_far_function(king_declare_war, 0);
    return_nothing();
}

/* A new game's European nations: their records cleared (the human player's gold by difficulty,
 * the first immigrants on the docks), then the prices in a range per cargo, the same in every
 * market, and each market's prices adjusted. */
LIFTED_FAR(european_nations_init) /* void (void) */
{
    call_far_function(random_reseed, 1, data_word(GAME_RANDOM_SEED));
    for (int16_t nation = 0; nation < EUROPEAN_NATION_COUNT; nation++) {
        call_far_function(european_nation_select, 1, (uint16_t)nation);
        set_record_byte(EUROPEAN_NATION_FLAGS, 0);
        set_record_gold(0);
        if (is_human(europe_nation())) {
            if (difficulty() == 0)
                set_record_gold(1000);
            else if (difficulty() == 1)
                set_record_gold(300);
        }
        set_record_byte(EUROPEAN_NATION_FATHER_COUNT, 0);
        set_record_word(EUROPEAN_NATION_FATHER_ELECTED, 0xffff);
        set_record_word(EUROPEAN_NATION_BELLS_TOWARD_FATHER, 0);
        set_record_word(EUROPEAN_NATION_BELLS, 0);
        set_record_word(EUROPEAN_NATION_TAX_CHANGE, 0);
        for (uint16_t i = 0; i < 4; i++)
            set_record_byte((uint16_t)(EUROPEAN_NATION_FATHERS + i), 0);
        set_record_word(EUROPEAN_NATION_CROSSES, 0);
        set_record_word(0x4a, 0);
        set_record_byte(0x49, 0);
        set_record_byte(0x48, 0);
        set_record_byte(EUROPEAN_NATION_IMMIGRANT_SEQUENCE, (uint8_t)random_number(1, 32));
        set_record_byte(EUROPEAN_NATION_IMMIGRANT_OFFSET, (uint8_t)random_number(0, 31));
        set_record_byte(0x18, 0);
        set_record_word(0x46, 0);
        set_record_byte(0x1b, 0);
        set_record_byte(0x1c, 0);
        set_record_word(EUROPEAN_NATION_BOYCOTTS, 0);
        set_record_byte(EUROPEAN_NATION_REBEL_PERCENT, 0);
        set_record_byte(0x1a, 0);
        set_record_word(EUROPEAN_NATION_ARTILLERY_BOUGHT, 0);
        set_record_byte(EUROPEAN_NATION_TAX_RATE, 0);
        set_record_byte(EUROPEAN_NATION_DOCK_RECRUITS, difficulty() >= 4 ? PETTY_CRIMINAL : INDENTURED_SERVANT);
        set_record_byte(EUROPEAN_NATION_DOCK_RECRUITS + 1,
                        (uint8_t)call_far_function(europe_random_immigrant, 1, difficulty() < 3));
        set_record_byte(EUROPEAN_NATION_DOCK_RECRUITS + 2, (uint8_t)call_far_function(europe_random_immigrant, 1, 1));
        if (is_human(europe_nation())) {
            if (difficulty() == 0) {
                set_record_byte(EUROPEAN_NATION_DOCK_RECRUITS, MASTER_CARPENTER);
                set_record_byte(EUROPEAN_NATION_DOCK_RECRUITS + 1, EXPERT_FARMER);
                set_record_byte(EUROPEAN_NATION_DOCK_RECRUITS + 2, SEASONED_SCOUT);
            } else if (difficulty() == 1) {
                set_record_byte(EUROPEAN_NATION_DOCK_RECRUITS + 1, EXPERT_FARMER);
                set_record_byte(EUROPEAN_NATION_DOCK_RECRUITS + 2, SEASONED_SCOUT);
            }
        }
        if (europe_nation() == 2)
            set_record_byte(EUROPEAN_NATION_DOCK_RECRUITS, JESUIT_MISSIONARY);
        for (uint16_t i = 0; i < 8; i++)   /* the royal fund and the next long */
            set_record_byte((uint16_t)(EUROPEAN_NATION_ROYAL_FUND + i), 0);
        set_record_byte(EUROPEAN_NATION_TAX_DEMANDS, 0);
        set_record_byte(EUROPEAN_NATION_RECRUITS_BOUGHT, 0);
        set_record_word(0x16, 0);
        for (uint16_t cargo = 0; cargo < 16; cargo++) {   /* (the market's records) */
            set_record_word((uint16_t)(0x5c + 2 * cargo), 0);
            for (uint16_t table = 0x7c; table <= 0xfc; table += 0x40) {
                set_record_word((uint16_t)(table + 4 * cargo), 0);
                set_record_word((uint16_t)(table + 4 * cargo + 2), 0);
            }
        }
        for (uint16_t i = 0; i < 4; i++)
            set_record_byte((uint16_t)(0x40 + i), 0);
    }
    for (int16_t cargo = 0; cargo < 16; cargo++) {
        uint16_t range = (uint16_t)(cargo * MARKET_RECORD_SIZE);
        int8_t low = (int8_t)data_byte((uint16_t)(MARKET_INITIAL_PRICE_LOW + range));
        int8_t high = (int8_t)data_byte((uint16_t)(MARKET_INITIAL_PRICE_HIGH + range));
        uint8_t price = (uint8_t)(low + random_number(0, (int16_t)(high - low)));
        for (int16_t nation = 0; nation < EUROPEAN_NATION_COUNT; nation++)
            set_data_byte((uint16_t)(EUROPEAN_NATIONS + nation * EUROPEAN_NATION_SIZE + EUROPEAN_NATION_PRICES + cargo), price);
    }
    for (int16_t nation = 0; nation < EUROPEAN_NATION_COUNT; nation++) {
        call_far_function(european_nation_select, 1, (uint16_t)nation);
        call_far_function(european_market_adjust_prices, 2, 1, 0xffff);
    }
    return_nothing();
}
