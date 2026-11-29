/* The Colonizopedia (overlay 22): the pages of a job (a profession) and of a building.
 *
 * A job's page: the expert's icon and name, the buildings the job is done in (each level, its
 * picture from BUILDING.SS and its name), and what the job makes (a goods icon and name). A
 * building's page: its picture and name, the expert who works in it and the goods made there, and
 * the building it needs first ("Prerequisite: Stockade"). They wait for a key or a click: not
 * checked. */
#include "pedia.h"

static FarPointer building_sheet(void) { return data_far_pointer(BUILDING_SPRITES); }
static int16_t building_width(int16_t building) { return sheet_sprite_word(building_sheet(), (int16_t)(building + 1), 0); }
static int16_t building_height(int16_t building) { return sheet_sprite_word(building_sheet(), (int16_t)(building + 1), 2); }
static uint16_t building_name(int16_t building) { return data_word((uint16_t)(BUILDINGS + building * BUILDING_SIZE + BUILDING_NAME)); }
static uint16_t pedia_job_name(int16_t job) { return data_word((uint16_t)(JOBS + job * JOB_SIZE + JOB_NAME)); }
static uint16_t pedia_expert_name(int16_t job) { return data_word((uint16_t)(JOBS + job * JOB_SIZE + JOB_EXPERT_NAME)); }

/* A building's picture (BUILDING.SS sprite building + 1) with its top left at (x, y). */
static void draw_building(int16_t building, int16_t x, int16_t y)
{
    draw_sprite_on(SCREEN_SURFACE, BUILDING_SPRITES, (int16_t)(building + 1), x, y);
}

/* What the job makes as a cargo (the carpenter's hammers, the statesman's bells, the preacher's
 * crosses are the entries 16 to 18 of the goods' names) and its icon. */
static int16_t made_cargo(int16_t job)
{
    if (job == MASTER_CARPENTER)
        return 0x10;
    if (job == FIREBRAND_PREACHER)
        return 0x11;
    if (job == ELDER_STATESMAN)
        return 0x12;
    return job;
}

LIFTED_FAR_UNCHECKED(pedia_show_job) /* void (int job) */
{
    pedia_frame_enter(0x6a);
    PUSH(SI);
    int16_t job = (int16_t)RW(SS, (uint16_t)(BP + 6));
    uint16_t text = (uint16_t)(BP - 0x54);
    int16_t y = pedia_draw_title();
    pedia_heading_open(text, pedia_job_name(job));
    y = (int16_t)(y + pedia_heading_close(text, 3, y) + 2 + 1);
    int16_t building = (int16_t)call_far_function(job_building, 1, (uint16_t)job);
    if (building < 0)
        y = (int16_t)(y + 0xb);
    int16_t x = 10, offset = 0, in_building = 0;
    if (building >= 0) {
        in_building = 1;
        offset = (int16_t)((building_height(building) >> 1) - 7);
    }
    int16_t icon = (int16_t)(job + 0x52);
    if (job == INDIAN_CONVERT)
        icon = 0x43;
    draw_icon_sprite(icon, x, (int16_t)(offset + y));
    text_clear(text);
    text_table_string(text, pedia_expert_name(job));
    x = (int16_t)(x + 0xe);
    x = (int16_t)tiny_text_colored(text, x, (int16_t)(offset + y + 6), highlight_colour());
    x = (int16_t)(x + 0x18);
    int16_t buildings_x = x, first_y = y, goods_x = x;
    if (building >= 0)
        goods_x = -1;
    while (building >= 0) {
        int16_t height = building_height(building);
        offset = (int16_t)((height >> 1) - 7);
        draw_building(building, buildings_x, y);
        x = (int16_t)(building_width(building) + buildings_x + 3);
        text_clear(text);
        text_table_string(text, building_name(building));
        x = (int16_t)tiny_text_colored(text, x, (int16_t)(offset + y + 6), highlight_colour());
        if (goods_x < 0)
            goods_x = (int16_t)(x + 0x18);
        y = (int16_t)(y + height + 4);
        building = (int8_t)data_byte((uint16_t)(BUILDINGS + building * BUILDING_SIZE + BUILDING_NEXT_LEVEL));
    }
    if (job < FREE_COLONIST) {
        icon = (int16_t)(job + 0x17);
        if (job == EXPERT_FISHERMAN)
            icon = 0x3a;
        if (job == MASTER_CARPENTER)
            icon = 0x37;
        if (job == FIREBRAND_PREACHER)
            icon = 0x39;
        if (job == ELDER_STATESMAN)
            icon = 0x3f;
        draw_icon_sprite(icon, goods_x, (int16_t)(offset + first_y + 2));
        goods_x = (int16_t)(goods_x + 0x10);
        text_clear(text);
        uint16_t name = data_word((uint16_t)(CARGO_NAMES + 2 * made_cargo(job)));
        if (job == EXPERT_FISHERMAN)
            name = data_word(LABEL_FISH);
        text_table_string(text, name);
        tiny_text_colored(text, goods_x, (int16_t)(offset + first_y + 6), highlight_colour());
    }
    y = (int16_t)(y + (in_building ? 4 : 0x14));
    pedia_show_page(text, PEDIA_SECTION_JOB, (uint16_t)job, y, pedia_job_name(job));
    pedia_frame_leave();
}

LIFTED_FAR_UNCHECKED(pedia_show_building) /* void (int building) */
{
    pedia_frame_enter(0x6c);
    PUSH(SI);
    int16_t building = (int16_t)RW(SS, (uint16_t)(BP + 6));
    uint16_t text = (uint16_t)(BP - 0x54);
    int16_t y = pedia_draw_title();
    pedia_heading_open(text, building_name(building));
    y = (int16_t)(y + pedia_heading_close(text, 4, y) + 0xe);
    const int16_t x = 10;
    int16_t height, name_x;
    if (building == WAREHOUSE_EXPANSION || building == CAPITOL_EXPANSION) {
        height = 0x18;      /* (no picture of its own) */
        name_x = 0;
    } else {
        int16_t shown = building;
        if (building == STABLE)
            shown = 0x2e;
        int16_t width = building_width(shown);
        height = building_height(shown);
        draw_building(shown, x, y);
        name_x = (int16_t)(width + 3);
    }
    int16_t offset = (int16_t)((height >> 1) - 7);
    if (offset < 0)
        offset = 0;
    int16_t text_y = (int16_t)(offset + y);
    text_clear(text);
    text_table_string(text, building_name(building));
    int16_t right = (int16_t)(tiny_text_colored(text, (int16_t)(x + name_x), (int16_t)(text_y + 6), highlight_colour()) + 0x18);
    int16_t job = (int16_t)call_far_function(building_job, 1, (uint16_t)building);
    if (job == EXPERT_TEACHER || job == VETERAN_SOLDIER)
        job = -1;
    if (job >= 0) {
        draw_icon_sprite((int16_t)(job + 0x52), right, text_y);
        text_clear(text);
        text_table_string(text, pedia_expert_name(job));
        right = (int16_t)(right + 0xe);
        right = (int16_t)(tiny_text_colored(text, right, (int16_t)(text_y + 6), highlight_colour()) + 0x18);
        int16_t cargo = made_cargo(job), icon = (int16_t)(job + 0x17);
        if (job == MASTER_CARPENTER)
            icon = 0x37;
        if (job == FIREBRAND_PREACHER)
            icon = 0x39;
        if (job == ELDER_STATESMAN)
            icon = 0x3f;
        draw_icon_sprite(icon, right, (int16_t)(text_y + 2));
        text_clear(text);
        text_table_string(text, data_word((uint16_t)(CARGO_NAMES + 2 * cargo)));
        right = (int16_t)(right + 0xe);
        tiny_text_colored(text, right, (int16_t)(text_y + 6), highlight_colour());
    }
    y = (int16_t)(y + height + 0xc);
    int8_t previous = (int8_t)data_byte((uint16_t)(BUILDINGS + building * BUILDING_SIZE + BUILDING_PREVIOUS_LEVEL));
    if (previous >= 0) {
        text_clear(text);
        text_table_string(text, data_word(LABEL_PREREQUISITE));
        text_call(text_append_colon, text);
        text_table_string(text, building_name(previous));
        tiny_text_colored(text, x, y, text_colour());
        y = (int16_t)(y + 0x14);
    }
    pedia_show_page(text, PEDIA_SECTION_BUILDING, (uint16_t)building, y, building_name(building));
    pedia_frame_leave();
}
