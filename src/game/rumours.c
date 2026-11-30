/* The Lost City Rumours (overlay 18): what a unit finds entering one. */
#include "natives.h"

/* The far function's argument n changed in place (the caller's stack sees it). */
static void set_frame_arg(int n, uint16_t value) { WW(SS, (uint16_t)(BP + 6 + 2 * n), value); }

/* What a rumour turns out to be (LOSTCITY1 to LOSTCITY9 in GAME.TXT). */
enum Rumour {
    RUMOUR_FOUNTAIN_OF_YOUTH = 1,   /* 8 colonists recruited in Europe */
    RUMOUR_LOST_CITY = 2,           /* a treasure */
    RUMOUR_TRINKETS = 3,            /* a little gold */
    RUMOUR_BURIAL_MOUNDS = 4,       /* mounds the player may dig (BURIAL1 to BURIAL3) */
    RUMOUR_UNIT_LOST = 5,           /* the unit vanishes */
    RUMOUR_NOTHING = 6,
    RUMOUR_GOLD = 7,                /* some gold */
    RUMOUR_NATIVE_BURIAL_GROUND = 8,    /* the nearby tribe angered (when met) */
    RUMOUR_COLONIST = 9,            /* a free colonist joins */
};

/* What digging the mounds finds (BURIAL1 to BURIAL3). */
enum { MOUNDS_NOTHING = 1, MOUNDS_TRINKETS = 2, MOUNDS_TREASURE = 3 };

static int16_t roll(int16_t low, int16_t high) { return (int16_t)CALLF(random_between, U16(low), U16(high)); }
static int16_t unit_nation(int16_t unit) { return (int16_t)(unit_byte(unit, UNIT_NATION) & 0x0f); }
static int16_t playing_nation(void) { return (int16_t)data_word(PLAYING_NATION); }
static int met_selected_tribe(void)
{
    return (CALLF(nation_relation, data_word(PLAYING_NATION), data_word(SELECTED_TRIBE_NATION)) & RELATION_MET) != 0;
}
static void music_mood(uint16_t mood)
{
    CALLF(music_set_next_mood, mood);
    if (!data_word(BACKGROUND_MUSIC_ON))
        CALLF(music_change_mood, mood);
}
/* A treasure train of the unit's nation on its tile, carrying amount hundreds: the new unit
 * (in the unit's place: argument 0), or -1. */
static int16_t create_treasure(uint8_t amount)
{
    int16_t unit = (int16_t)frame_arg(0);
    int16_t treasure = (int16_t)CALLF(unit_create, TREASURE, U16(unit_nation(unit)), unit_byte(unit, UNIT_X),
                                      unit_byte(unit, UNIT_Y));
    set_frame_arg(0, U16(treasure));
    if (treasure >= 0)
        set_unit_byte(treasure, UNIT_SPECIALTY, amount);
    return treasure;
}
/* The section's name and its number in the local text. */
static void section_name(uint16_t text, uint16_t prefix, uint16_t number)
{
    CALLF(crt_strcpy, text, prefix);
    CALLF(text_append_number, text, SS, number);
}
static void set_numbers(int16_t gold, int16_t treasure)
{
    int32_t hundreds = (int16_t)(treasure * 100);
    CALLF(message_set_number, 0, U16(gold), U16(gold < 0 ? 0xffff : 0));
    CALLF(message_set_number, 1, U16(hundreds), U16((uint32_t)hundreds >> 16));
}

/* A unit of the playing nation explores the rumour at x, y (the unit's tile). The outcome is
 * rolled (1 to 9, at least the number of rolls so far, up to 3) and checked: a fountain of youth
 * needs grassland-like land (the terrain's low bits 4 or more) and 4 rumours explored, and is a
 * lost city after independence; a lost city needs hills, mountains or the like (low bits 1), at
 * most 7 found; else nothing or the unit lost, by luck (a roll of 100, scouts 10 more, seasoned
 * scouts 20). A native burial ground needs a village nearby and the tribe met. The unit is lost
 * only to a nation with enough people or colonies; the first time, it is burial mounds instead.
 * With de Soto, a scout's rumours are never empty nor deadly (rolled again). A human player sees
 * the message (and the music); the mounds are dug on a yes (a native burial ground, which angers
 * the tribe, when near a village). The treasure, colonists, gold follow; the map redrawn. */
static void explore_body(void)
{
    enum { TEXT = 0x2a };
    uint16_t x = frame_arg(1), y = frame_arg(2);
    uint16_t text = frame_local(TEXT);
    int16_t answer = 1, redraw = 0, alarm = 0, gold = 0, de_soto = 0, treasure = 0, show = 0, tries = 0;
    int16_t tribe = -1;
    int16_t nation = playing_nation();
    int human = nation == (int16_t)data_word(VIEWING_NATION) && nation < EUROPEAN_NATION_COUNT && is_human_player(nation);
    int16_t unit = (int16_t)frame_arg(0);
    int16_t scout = 0;
    if (unit_type_of(unit) == SCOUT)
        scout = unit_byte(unit, UNIT_SPECIALTY) == SEASONED_SCOUT ? 2 : 1;
    if (CALLF(nation_has_founding_father, U16(nation), HERNANDO_DE_SOTO) && scout) {
        de_soto = 1;
        scout++;
    }
    set_data_byte(RUMOURS_EXPLORED, (uint8_t)(data_byte(RUMOURS_EXPLORED) + 1));
    CALLF(random_reseed, data_word(GAME_RANDOM_SEED));
    int16_t result, luck, terrain;
    for (;;) {
        result = roll(1, 9);
        if (++tries > 3)
            tries = 3;
        if (result < tries)
            result = tries;
        luck = (int16_t)(roll(1, 100) + scout * 10);
        terrain = (int16_t)CALLF(map_terrain_type, x, y);
        if (result == RUMOUR_UNIT_LOST && roll(1, (int16_t)(scout + 1)) != 1) {
            if (de_soto)
                continue;
            result = RUMOUR_NOTHING;
        }
        if (result == RUMOUR_NATIVE_BURIAL_GROUND && roll(1, (int16_t)(scout + 1)) != 1) {
            if (de_soto)
                continue;
            result = RUMOUR_NOTHING;
        }
        if (result == RUMOUR_FOUNTAIN_OF_YOUTH) {
            int allowed = terrain < TERRAIN_ARCTIC && (terrain & 7) >= 4;
            if (!(allowed && data_byte(RUMOURS_EXPLORED) >= 4) && !de_soto)
                result = luck <= 10 ? RUMOUR_UNIT_LOST : RUMOUR_NOTHING;
            if (data_byte(HEADER_FLAGS) & HEADER_FLAG_INDEPENDENCE)
                result = RUMOUR_LOST_CITY;
        }
        if (result == RUMOUR_LOST_CITY) {
            int allowed = terrain == TERRAIN_MOUNTAINS || terrain == TERRAIN_HILLS ||
                          (terrain < TERRAIN_ARCTIC && (terrain & 7) == 1);
            if (de_soto && roll(0, 2) == 0)
                allowed = 1;
            if (!allowed || data_byte(RUMOURS_EXPLORED) < 1 || data_byte(LOST_CITIES_FOUND) >= 7)
                result = luck <= 10 ? RUMOUR_UNIT_LOST : luck < 25 ? RUMOUR_NATIVE_BURIAL_GROUND : RUMOUR_NOTHING;
            else {
                treasure = (int16_t)(roll(1, 20) + (scout + 2) * 10);
                if (create_treasure((uint8_t)treasure) < 0)
                    goto end;
                show = redraw = 1;
                set_data_byte(LOST_CITIES_FOUND, (uint8_t)(data_byte(LOST_CITIES_FOUND) + 1));
                CALLF(nation_empty_hook, U16(unit_nation((int16_t)frame_arg(0))));
            }
        }
        if (result == RUMOUR_NATIVE_BURIAL_GROUND) {
            if (de_soto)
                continue;
            unit = (int16_t)frame_arg(0);
            /* (the village's index, not its distance, is compared) */
            int16_t village = (int16_t)CALLF(village_find_nearest, unit_byte(unit, UNIT_X), unit_byte(unit, UNIT_Y),
                                             0xffff, 0xffff);
            if (village > 2)
                result = RUMOUR_NOTHING;
            else {
                tribe = (int16_t)data_word(SELECTED_TRIBE);
                alarm = (int16_t)(roll(1, 6) + 5 * (data_byte(DIFFICULTY) - scout + 1));
                CALLF(message_set_table_string, 0, CALLF(nation_adjective, data_word(SELECTED_TRIBE_NATION)));
                if (!met_selected_tribe()) {
                    tribe = -1;
                    result = RUMOUR_NOTHING;
                }
            }
        }
        if (result == RUMOUR_TRINKETS) {
            int16_t a = roll(1, 8), b = roll(1, 8), c = roll(1, 8);
            gold = (int16_t)((a + b + c) * 10);
            if (scout)
                gold = (int16_t)((int16_t)((scout + 2) * gold) >> 1);
        }
        if (result == RUMOUR_GOLD) {
            int16_t a = roll(1, 10), b = roll(1, 10), c = roll(1, 10), d = roll(1, 10);
            gold = (int16_t)((a + b + c + d) * 2);
        }
        if (result == RUMOUR_COLONIST) {
            set_data_byte(MESSAGE_STRINGS, 0);
            CALLF(message_set_country_name, 0, 0, U16(nation));
        }
        if (result == RUMOUR_UNIT_LOST) {
            if (data_byte((uint16_t)(NATION_PEOPLE + nation)) <= 4 && data_byte((uint16_t)(NATION_COLONY_COUNTS + nation)) <= 2)
                result = RUMOUR_NOTHING;
            if (unit_type_of((int16_t)frame_arg(0)) == PIONEER && data_byte((uint16_t)(NATION_PEOPLE + nation)) <= 8 &&
                roll(1, 2) == 1)
                result = RUMOUR_NOTHING;
            uint16_t flags = (uint16_t)(PLAYERS + nation * PLAYER_SIZE + PLAYER_FLAGS);
            if (!(data_byte(flags) & PLAYER_FLAG_MOUNDS_FOUND)) {
                set_data_byte(flags, (uint8_t)(data_byte(flags) | PLAYER_FLAG_MOUNDS_FOUND));
                result = RUMOUR_BURIAL_MOUNDS;
            }
        }
        if (result == RUMOUR_UNIT_LOST && de_soto)
            result = RUMOUR_NOTHING;
        if (result == RUMOUR_NOTHING && de_soto)
            continue;
        break;
    }
    set_numbers(gold, treasure);
    section_name(text, LOST_CITY_SECTION, U16(result));
    if (human) {
        if (result == RUMOUR_FOUNTAIN_OF_YOUTH) {
            CALLF(music_play_track, 0x37);
            CALLF(first_event_show, 8);
        } else if (result == RUMOUR_LOST_CITY)
            CALLF(music_play_track, 0x3c);
        else if (result == RUMOUR_BURIAL_MOUNDS)
            CALLF(music_play_track, 0x33);
        else if (gold)
            music_mood(2);
    }
    if (human) {
        set_data_word(MESSAGE_ADVISOR, 3);
        AX = text;
        BX = GAME_TEXT_FILE;
        DX = 0;
        answer = (int16_t)CALLF0(message_show);
    }
    if (alarm && tribe >= 0)
        CALLF(tribe_change_alarm, U16(tribe), U16(unit_nation((int16_t)frame_arg(0))), U16(alarm), 0);
    if (result == RUMOUR_BURIAL_MOUNDS && answer == 1) {
        /* the mounds dug: the natives' when a village is near (the nearer, the likelier) */
        tribe = -1;
        if ((int16_t)CALLF(village_find_nearest, x, y, 0xffff, 0xffff) >= 0 &&
            roll(1, (int16_t)((data_word(NEAREST_DISTANCE) + 5) << (scout & 0xff))) <= 3)
            tribe = (int16_t)(data_byte((uint16_t)(data_word(SELECTED_VILLAGE_RECORD) + VILLAGE_NATION)) - 4);
        if (!met_selected_tribe())
            tribe = -1;
        int16_t kind;
        if (luck < 25) {
            kind = MOUNDS_NOTHING;
            gold = 0;
        } else if (luck < 50 || (tribe < 0 && luck < 65)) {
            kind = MOUNDS_TRINKETS;
            int16_t a = roll(1, 8), b = roll(1, 8), c = roll(1, 8);
            gold = (int16_t)((a + b + c) * 10);
        } else {
            kind = MOUNDS_TREASURE;
            treasure = (int16_t)((roll(1, 8) + (scout + 5) * 2) * 2);
            if (create_treasure((uint8_t)treasure) < 0)
                goto end;
            if (human && tribe < 0)
                CALLF(music_play_track, 0x24);
            CALLF(nation_empty_hook, U16(unit_nation((int16_t)frame_arg(0))));
            show = redraw = 1;
        }
        set_numbers(gold, treasure);
        section_name(text, BURIAL_SECTION, U16(kind));
        if (human)
            CALLF(message_show_with_advisor, text, 3);
        if (tribe >= 0) {
            if (human)
                CALLF(music_play_track, 0x32);
            CALLF(message_set_table_string, 0, CALLF(nation_adjective, U16(tribe + 4)));
            if (human)
                CALLF(message_show_with_advisor, SCREWED_SECTION, 3);
            CALLF(tribe_change_alarm, U16(tribe), U16(nation), 100, 0);
        }
    }
    switch (result) {
    case RUMOUR_FOUNTAIN_OF_YOUTH:
        CALLF(european_nation_select, U16(unit_nation((int16_t)frame_arg(0))));
        for (int i = 0; i < 8; i++)
            CALLF(europe_recruit, 1, 0);
        break;
    case RUMOUR_UNIT_LOST:
        if (human)
            music_mood(1);
        CALLF(unit_delete, frame_arg(0));
        redraw = 1;
        break;
    case RUMOUR_COLONIST:
        unit = (int16_t)frame_arg(0);
        if ((int16_t)CALLF(unit_create, COLONIST, U16(unit_nation(unit)), x, y) < 0)
            goto end;
        CALLF(unit_bring_to_front, U16(unit));
        break;
    }
    if (gold) {
        uint16_t field = (uint16_t)(EUROPEAN_NATIONS + playing_nation() * EUROPEAN_NATION_SIZE + EUROPEAN_NATION_GOLD);
        ai_set_data_long(field, ai_data_long(field) + gold);
    }
end:
    if (human && redraw) {
        CALLF(map_view_draw_area, U16(x - 3), U16(y - 3), 7, 7, show == 0);
        if (show)
            CALLF(screen_show_bytes, 8);
    }
}

/* (checked when no human player watches: no message, no music, no map shown) */
static int human_explores(void)
{
    int16_t nation = (int16_t)data_word(PLAYING_NATION);
    return nation == (int16_t)data_word(VIEWING_NATION) && nation < EUROPEAN_NATION_COUNT && is_human_player(nation);
}

LIFTED_FAR_CHECKED_WHEN(unit_explore_rumour, !human_explores()) /* void (int unit, int x, int y) */
{
    frame_open(0x3c, 0);
    PUSH(DI);
    PUSH(SI);
    explore_body();
    return_void();
    frame_close();
}
