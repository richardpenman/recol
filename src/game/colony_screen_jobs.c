/* The colony screen (overlay 02): changing a colonist's job, with what can stand in the way (a
 * stockade kept manned, enemies near, the last colonist, the schools' limits and teachers, the
 * docks) and the natives' land to buy when the tile is theirs. */
#include "game.h"
#include "lift.h"
#include "colony_screen.h"
#include "game/fixes.h"
#include "helpers.h"

/* The military strength (unit_stack_total's STACK_ARMED_LAND_UNITS) of the colony's own units on
 * its tile and around it, and of the other European nations' around it that are not at peace with
 * it (the strongest of them in *nation). Returns how much the foreigners exceed the colony's. */
LIFTED_FAR(selected_colony_foreign_threat) /* int (int *nation, int *own, int *foreign) */
{
    uint16_t record = selected_colony();
    AX = data_byte((uint16_t)(record + COLONY_X));
    DX = data_byte((uint16_t)(record + COLONY_Y));
    int16_t unit = (int16_t)call_far_function(unit_stack_at, 0);
    int16_t own = unit >= 0 ? (int16_t)call_far_function(unit_stack_total, 2, (uint16_t)unit, STACK_ARMED_LAND_UNITS) : 0;
    int16_t strongest_nation = -1, foreign = 0, strongest = 0;
    for (int16_t direction = 0; direction < DIRECTION_COUNT; direction++) {
        uint16_t colony = selected_colony();
        DX = (uint16_t)((int8_t)data_byte((uint16_t)(DIRECTION_DY + direction)) + data_byte((uint16_t)(colony + COLONY_Y)));
        AX = (uint16_t)((int8_t)data_byte((uint16_t)(DIRECTION_DX + direction)) + data_byte((uint16_t)(colony + COLONY_X)));
        unit = (int16_t)call_far_function(unit_stack_at, 0);
        if (unit < 0)
            continue;
        int16_t nation = data_byte((uint16_t)(UNITS + unit * UNIT_SIZE + UNIT_NATION)) & 0xf;
        if (nation >= EUROPEAN_NATION_COUNT)
            continue;
        int16_t strength = (int16_t)call_far_function(unit_stack_total, 2, (uint16_t)unit, STACK_ARMED_LAND_UNITS);
        uint8_t colony_nation = selected_colony_byte(COLONY_NATION);
        if (colony_nation == nation) {
            own = (int16_t)(own + strength);
        } else if (!(call_far_function(nation_relation, 2, colony_nation, (uint16_t)nation) & RELATION_PEACE)) {
            foreign = (int16_t)(foreign + strength);
            if (strongest <= strength) {
                strongest = strength;
                strongest_nation = nation;
            }
        }
    }
    int16_t threat = (int16_t)(foreign - own);
    if (threat < 0)
        threat = 0;
    if (arg_far(0))
        set_data_word(arg_far(0), (uint16_t)strongest_nation);
    if (arg_far(1))
        set_data_word(arg_far(1), (uint16_t)own);
    if (arg_far(2))
        set_data_word(arg_far(2), (uint16_t)foreign);
    AX = (uint16_t)threat;
}

/* Why the colonist cannot take the job (enum JobChangeProblem), 0 if it can. */
LIFTED_FAR(selected_colony_job_change_problem) /* int (int colonist, int job) */
{
    int16_t colonist = (int16_t)arg_far(0), job = (int16_t)arg_far(1);
    int16_t current = (int16_t)call_far_function(selected_colony_colonist_job, 1, (uint16_t)colonist);
    int16_t specialty = (int16_t)call_far_function(selected_colony_colonist_specialty, 1, (uint16_t)colonist);
    AX = PROBLEM_NONE;
    if (current == job)
        return;
    int16_t kind = (int16_t)call_far_function(selected_colony_job_change_kind, 2, (uint16_t)colonist, (uint16_t)job);
    if (kind == JOB_CHANGE_LEAVING) {
        if (call_far_function(current_colony_has_building, 1, STOCKADE) && (int8_t)selected_colony_byte(COLONY_POPULATION) <= 3) {
            AX = PROBLEM_KEEP_STOCKADE;
            return;
        }
        if (job != JOB_SOLDIER && job != JOB_DRAGOON && call_far_function(selected_colony_foreign_threat, 3, 0, 0, 0)) {
            AX = PROBLEM_SIEGE;
            return;
        }
        if ((int8_t)selected_colony_byte(COLONY_POPULATION) == 1) {
            AX = PROBLEM_ABANDON;
            return;
        }
    }
    if (kind == JOB_CHANGE_JOINING && (int8_t)selected_colony_byte(COLONY_POPULATION) >= 0x20) {
        AX = PROBLEM_FULL;
        return;
    }
    if (job == EXPERT_FISHERMAN && !call_far_function(current_colony_has_building, 1, DOCKS)) {
        AX = PROBLEM_NO_DOCKS;
        return;
    }
    if (job == EXPERT_TEACHER) {
        int16_t teachers = (int16_t)call_far_function(selected_colony_count_job, 1, EXPERT_TEACHER);
        if (call_far_function(current_colony_has_building, 1, UNIVERSITY)) {
            if (teachers >= 3) {
                AX = PROBLEM_UNIVERSITY_FULL;
                return;
            }
        } else if (call_far_function(current_colony_has_building, 1, COLLEGE)) {
            if (teachers >= 2) {
                AX = PROBLEM_COLLEGE_FULL;
                return;
            }
        } else if (call_far_function(current_colony_has_building, 1, SCHOOLHOUSE)) {
            if (teachers >= 1) {
                AX = PROBLEM_SCHOOLHOUSE_FULL;
                return;
            }
        }
        if (specialty == NO_SPECIALTY)
            specialty = INDENTURED_SERVANT;
        int16_t skill = (int16_t)data_word((uint16_t)(JOBS + specialty * JOB_SIZE + JOB_SKILL));
        if (skill > 3) {
            AX = PROBLEM_NOT_A_TEACHER;
            return;
        }
        if (skill == 3 && !call_far_function(current_colony_has_building, 1, UNIVERSITY)) {
            AX = PROBLEM_NEEDS_UNIVERSITY;
            return;
        }
        if (skill == 2 && !call_far_function(current_colony_has_building, 1, COLLEGE)) {
            AX = PROBLEM_NEEDS_COLLEGE;
            return;
        }
    }
    /* more than three in a building job: the building holds three */
    int16_t counts[32] = {0};
    for (int16_t other = 0; other < (int8_t)selected_colony_byte(COLONY_POPULATION); other++)
        if (other != colonist)
            counts[(int16_t)call_far_function(selected_colony_colonist_job, 1, (uint16_t)other) & 31]++;
    uint16_t problem = PROBLEM_NONE;
    /* (the first building job, the distiller's, is 9: the original's job > 9 lets any number
     * of distillers in: FIX_DISTILLERY) */
    if (counts[job & 31] >= 3 && (job > 9 || (job == 9 && fix_enabled(FIX_DISTILLERY))))
        problem = PROBLEM_MORE_THAN_THREE;
    AX = problem;
}

/* Copies a string table entry into `text` in capitals. */
static void copy_upper(uint16_t text, uint16_t string_index)
{
    call_far_function(string_table_entry_far, 1, string_index);
    call_far_function(crt_far_strcpy, 4, text, SS, AX, DX);
    call_far_function(crt_strupr, 1, text);
}

/* The colonist given the job, after telling the player what stands in the way (some problems
 * only ask: ABANDON, GRADUATE, DROPOUT...) and, on native land (the tile set by
 * colony_screen_set_job_tile), offering to buy it (INDIANLAND). Returns 0 when done. */
LIFTED_FAR_UNCHECKED(selected_colony_approve_job_change) /* int (int colonist, int job) */
{
    int16_t colonist = (int16_t)arg_far(0), job = (int16_t)arg_far(1);
    uint16_t saved = SP;
    uint16_t text = stack_reserve(0x50);
    int16_t result = 1;
    int16_t current = (int16_t)call_far_function(selected_colony_colonist_job, 1, (uint16_t)colonist);
    int16_t specialty = (int16_t)call_far_function(selected_colony_colonist_specialty, 1, (uint16_t)colonist);
    int16_t shown_job = job == JOB_DRAGOON ? JOB_SOLDIER : job;
    int16_t problem = (int16_t)call_far_function(selected_colony_job_change_problem, 2, (uint16_t)colonist, (uint16_t)job);
    uint16_t section = 0, advisor = 5;
    int ask = 0;
    switch (problem) {
    case PROBLEM_LEAVING_ONE: BX = ONE_LEAVE_SECTION; call_far_function(message_show_game_text, 0); break;
    case PROBLEM_ENTERING_ONE: BX = ONE_ENTER_SECTION; call_far_function(message_show_game_text, 0); break;
    case PROBLEM_ABANDON:
        call_far_function(crt_far_strcpy, 4, MESSAGE_STRINGS, DS, (uint16_t)(selected_colony() + COLONY_NAME), DS);
        call_far_function(crt_strcpy, 2, text, ABANDON_SECTION);
        if (data_byte((uint16_t)(NATION_COLONY_COUNTS + selected_colony_byte(COLONY_NATION))) < 2 && (int16_t)data_word(YEAR) > 1575)
            call_far_function(crt_strcat, 2, text, ABANDON_SECTION_SUFFIX);
        ask = 1;
        break;
    case PROBLEM_FULL:
        call_far_function(message_set_string, 3, 0, (uint16_t)(selected_colony() + COLONY_NAME), DS);
        section = FULL_SECTION;
        break;
    case PROBLEM_GRADUATE:
        specialty = (int16_t)call_far_function(selected_colony_colonist_specialty, 1, (uint16_t)colonist);
        copy_upper(text, specialty == NO_SPECIALTY ? data_word(LABEL_NO_SPECIALTY) : job_name_index(specialty));
        call_far_function(crt_far_strcpy, 4, MESSAGE_STRINGS, DS, text, SS);
        copy_upper(text, job_name_index(shown_job));
        call_far_function(crt_far_strcpy, 4, MESSAGE_STRINGS + MESSAGE_STRING_SIZE, DS, text, SS);
        call_far_function(crt_strcpy, 2, text, GRADUATE_SECTION);
        ask = 1;
        break;
    case PROBLEM_DROPOUT: case PROBLEM_NO_MATCH: case PROBLEM_NO_SCHOOL:
        copy_upper(text, job_name_index(shown_job));
        call_far_function(crt_far_strcpy, 4, MESSAGE_STRINGS, DS, text, SS);
        call_far_function(crt_strcpy, 2, text, DROPOUT_SECTION);
        if (problem == PROBLEM_NO_MATCH)
            call_far_function(crt_strcpy, 2, text, NO_MATCH_SECTION);
        if (problem == PROBLEM_NO_SCHOOL)
            call_far_function(crt_strcpy, 2, text, NO_SCHOOL_SECTION);
        ask = 1;
        break;
    case PROBLEM_UNIVERSITY_FULL: section = UNIVERSITY_FULL_SECTION; break;
    case PROBLEM_COLLEGE_FULL: section = COLLEGE_FULL_SECTION; break;
    case PROBLEM_SCHOOLHOUSE_FULL: section = SCHOOLHOUSE_FULL_SECTION; break;
    case PROBLEM_MEETING_HALL: section = MEETING_HALL_SECTION; break;
    case PROBLEM_TOWN_HALL: section = TOWN_HALL_SECTION; break;
    case PROBLEM_ASSEMBLY: section = ASSEMBLY_SECTION; break;
    case PROBLEM_NO_DOCKS: section = NO_DOCKS_SECTION; advisor = 0; break;
    case PROBLEM_NOT_A_TEACHER: section = NOT_A_TEACHER_SECTION; break;
    case PROBLEM_NEEDS_COLLEGE: case PROBLEM_NEEDS_UNIVERSITY:
        specialty = (int16_t)call_far_function(selected_colony_colonist_specialty, 1, (uint16_t)colonist);
        call_far_function(message_set_table_string, 2, 0, job_name_index(specialty));
        section = problem == PROBLEM_NEEDS_COLLEGE ? NEEDS_COLLEGE_SECTION : NEEDS_UNIVERSITY_SECTION;
        break;
    case PROBLEM_SIEGE: section = SIEGE_SECTION; advisor = 1; break;
    case PROBLEM_KEEP_STOCKADE: section = KEEP_STOCKADE_SECTION; break;
    case PROBLEM_MORE_THAN_THREE: section = MORE_THAN_THREE_SECTION; break;
    }
    if (ask) {
        if (call_far_function(message_show_with_advisor, 2, text, 5) == 1)
            problem = PROBLEM_NONE;
    } else if (section) {
        call_far_function(message_show_with_advisor, 2, section, advisor);
    }
    if (problem != PROBLEM_NONE)
        goto done;
    if (data_word(COLONY_SCREEN_JOB_TILE_SET)) {
        uint16_t tile_x = data_word(COLONY_SCREEN_JOB_TILE_X), tile_y = data_word(COLONY_SCREEN_JOB_TILE_Y);
        int16_t tribe = (int8_t)data_byte((uint16_t)(SELECTED_COLONY_NATIVE_CLAIMS + 5 * tile_x + tile_y));
        if (tribe >= 0 && (call_far_function(nation_relation, 2, (uint16_t)tribe, selected_colony_byte(COLONY_NATION)) & RELATION_PEACE)) {
            call_far_function(message_set_table_string, 2, 0, call_far_function(nation_adjective, 1, (uint16_t)tribe));
            uint16_t record = selected_colony();
            int16_t map_y = (int16_t)(data_byte((uint16_t)(record + COLONY_Y)) + tile_y - 2);
            int16_t map_x = (int16_t)(data_byte((uint16_t)(record + COLONY_X)) + tile_x - 2);
            call_far_function(village_find_nearest, 4, (uint16_t)map_x, (uint16_t)map_y, 0xffff, 0xffff);
            call_far_function(tribe_select, 1, (uint16_t)(tribe - 4));
            int16_t price = (int16_t)call_far_function(village_land_price, 4, data_word(SELECTED_VILLAGE),
                                                       selected_colony_byte(COLONY_NATION), (uint16_t)map_x, (uint16_t)map_y);
            int32_t long_price = price;
            call_far_function(message_set_number, 3, 1, (uint16_t)long_price, (uint16_t)((uint32_t)long_price >> 16));
            set_data_word(MESSAGE_TRIBE, data_word(SELECTED_TRIBE));
            AX = INDIAN_LAND_SECTION;
            BX = GAME_TEXT_FILE;
            DX = 0;
            call_far_function(message_load, 0);
            FarPointer message = far_pointer(DX, AX);
            if (message.segment | message.offset) {
                call_far_function(nation_gold, 1, selected_colony_byte(COLONY_NATION));
                int32_t gold = (int32_t)((uint32_t)DX << 16 | AX);
                if (long_price > gold)
                    call_far_function(message_element_set_disabled, 4, message.offset, message.segment, 2, 1);
                int16_t choice = (int16_t)call_far_function(message_run, 2, message.offset, message.segment);
                call_far_function_popping(memory_free, 2, message.offset, message.segment);
                if (choice == 1)
                    goto done;      /* (cancelled) */
                if (choice == 2) {  /* bought */
                    call_far_function(nation_spend_gold, 3, selected_colony_byte(COLONY_NATION), (uint16_t)long_price,
                                      (uint16_t)((uint32_t)long_price >> 16));
                    uint16_t sales = (uint16_t)(data_word(SELECTED_TRIBE_RECORD) + TRIBE_LAND_SALES);
                    set_data_byte(sales, (uint8_t)(data_byte(sales) + 1));
                    tile_x = data_word(COLONY_SCREEN_JOB_TILE_X);
                    tile_y = data_word(COLONY_SCREEN_JOB_TILE_Y);
                    set_data_byte((uint16_t)(SELECTED_COLONY_NATIVE_CLAIMS + 5 * tile_x + tile_y), 0xff);
                    call_far_function(selected_colony_set_tile_worked, 3, tile_x, tile_y, 1);
                    call_far_function(message_show_with_tribe_leader, 2, INDIAN_BRIBE_SECTION, data_word(SELECTED_TRIBE));
                }
                /* (otherwise the land is taken) */
            }
        }
    }
    if (job >= 9 && (int8_t)selected_colony_byte(COLONY_POPULATION) > colonist)
        call_far_function(selected_colony_free_colonist_tile, 1, (uint16_t)colonist);
    int16_t placed = (int16_t)call_far_function(selected_colony_set_colonist_job, 2, (uint16_t)colonist, (uint16_t)job);
    if ((job == JOB_MISSIONARY || job == FIREBRAND_PREACHER) && specialty == job) {
        AX = 0x8024;
        call_far_function(sound_command, 0);
    }
    if ((data_byte(HEADER_FLAGS) & HEADER_FLAG_TUTORIAL) && !(data_byte(HEADER_TUTORIAL_SHOWN_2) & TUTORIAL_STOCKADE) &&
        (int8_t)selected_colony_byte(COLONY_POPULATION) >= 3 && !call_far_function(current_colony_has_building, 1, STOCKADE)) {
        call_far_function(message_set_string, 3, 0, (uint16_t)(selected_colony() + COLONY_NAME), DS);
        call_far_function(message_show_with_advisor, 2, STOCKADE_TUTORIAL_SECTION, 1);
        set_data_byte(HEADER_TUTORIAL_SHOWN_2, data_byte(HEADER_TUTORIAL_SHOWN_2) | TUTORIAL_STOCKADE);
    }
    if (current >= 0x13)
        set_data_word(COLONY_SCREEN_JOINED_COLONIST, (uint16_t)placed);
    else if (job >= 0x13)
        set_data_word(COLONY_SCREEN_JOINED_COLONIST, 0xffff);
    set_data_word(COLONY_SCREEN_SELECTED_COLONIST, (uint16_t)placed);
    set_data_word(COLONY_SCREEN_PRESSED_COLONIST, (uint16_t)placed);
    if ((int8_t)selected_colony_byte(COLONY_POPULATION) == 0)
        set_data_word(COLONY_SCREEN_RUNNING, 0);
    result = 0;
done:
    set_data_word(COLONY_SCREEN_JOB_TILE_SET, 0);
    SP = saved;
    AX = (uint16_t)result;
}
