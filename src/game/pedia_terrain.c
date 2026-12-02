/* The Colonizopedia (overlay 22): a terrain type's page.
 *
 * At the left a 3x3 tile picture in a double frame (x 7, below the heading, 0x34 pixels square):
 * the terrain's tiles (TERRAIN.SS) with its forest, hills or mountains (PHYS0.SS sprites per
 * place: PEDIA_FOREST_SPRITES), and for the open land a road along the left column, a river along
 * the right one, a plowed tile and the special resource in the middle. At its right a line per
 * outdoor job the terrain yields something for (the job's icon, "Farmer: 3", what plowing, a road
 * or a river add, the special resource's bonus, the expert's), then the move cost and the defence
 * bonus. Waits for a key or a click: not checked. */
#include "pedia.h"
#include "helpers.h"

/* The text of a job's line: "Farmer: 3" in the highlight colour, then "    Plow/River: +1". */
static int16_t draw_yield(uint16_t text, int16_t job, uint8_t yield, int16_t x, int16_t y)
{
    text_clear(text);
    text_table_string(text, data_word((uint16_t)(JOBS + job * JOB_SIZE + JOB_NAME)));
    text_call(text_append_colon, text);
    uint16_t amount = yield;
    if (job == 0 || job == 8)
        amount++;
    if (job == 5)
        amount = (uint16_t)(amount << 1);
    append_number(text, amount);
    x = (int16_t)tiny_text_colored(text, x, (int16_t)(y + 6), highlight_colour());
    text_clear(text);
    text_spaces(text, 4);
    text_table_string(text, data_word(job <= 3 ? LABEL_PLOW : job < 8 ? LABEL_ROAD : LABEL_COAST));
    call_far_function(crt_strcat, 2, text, PEDIA_SLASH);
    text_table_string(text, data_word(LABEL_RIVER));
    text_call(text_append_colon, text);
    text_call(text_append_plus, text);
    append_number(text, (uint16_t)((job == 5) + (job == 4) + 1));
    return (int16_t)tiny_text_colored(text, x, (int16_t)(y + 6), text_colour());
}

/* The special resource's bonus for the job (resource_production_bonus: negative a doubling). */
static int16_t draw_resource_bonus(uint16_t text, int16_t resource, int16_t job, int16_t x, int16_t y)
{
    int16_t bonus = (int16_t)call_far_function(resource_production_bonus, 2, (uint16_t)resource, (uint16_t)job);
    if (bonus == 0)
        return x;
    text_clear(text);
    text_spaces(text, 1);
    x = (int16_t)tiny_text_colored(text, x, (int16_t)(y + 6), text_colour());
    draw_sprite_on(SCREEN_SURFACE, PHYS0_SPRITES, (int16_t)(resource + 0x5a), x, y);
    x = (int16_t)(x + 0x12);
    text_clear(text);
    text_table_string(text, resource == 4 ? data_word(LABEL_PRIME) : data_word((uint16_t)(RESOURCE_NAMES + 2 * resource)));
    text_call(text_append_colon, text);
    if (bonus < 0) {
        text_call(text_append_times, text);
        append_number(text, 2);
    } else {
        if (job == 5)
            bonus = (int16_t)(bonus << 1);
        text_call(text_append_plus, text);
        append_number(text, (uint16_t)bonus);
        if (job == 8 || job == 0) {
            call_far_function(crt_strcat, 2, text, PEDIA_SLASH_2);
            append_number(text, (uint16_t)(bonus << 1));
        }
    }
    return (int16_t)tiny_text_colored(text, x, (int16_t)(y + 6), highlight_colour());
}

/* "    Expert: +3" (fishermen, farmers) or "x2". */
static int16_t draw_expert_bonus(uint16_t text, int16_t job, int16_t x, int16_t y)
{
    text_clear(text);
    text_spaces(text, 4);
    text_table_string(text, data_word(LABEL_EXPERT));
    text_call(text_append_colon, text);
    if (job == 0 || job == 8) {
        text_call(text_append_plus, text);
        append_number(text, 3);
    } else {
        text_call(text_append_times, text);
        append_number(text, 2);
    }
    return (int16_t)tiny_text_colored(text, x, (int16_t)(y + 6), text_colour());
}

static void draw_phys0(int16_t sprite, int16_t x, int16_t y) { draw_sprite_on(SCREEN_SURFACE, PHYS0_SPRITES, sprite, x, y); }
static void draw_tile(int16_t tile, int16_t x, int16_t y)
{
    FarPointer sheet = data_far_pointer(TERRAIN_SPRITES);
    call_far_function(terrain_tile_draw, 6, sheet.offset, sheet.segment, (uint16_t)tile, SCREEN_SURFACE, (uint16_t)x,
                      (uint16_t)y);
}

LIFTED_FAR_UNCHECKED(pedia_show_terrain) /* void (int terrain) */
{
    pedia_frame_enter(0xa8);
    PUSH(DI);
    PUSH(SI);
    int16_t terrain = (int16_t)RW(SS, (uint16_t)(BP + 6));
    uint16_t text = (uint16_t)(BP - 0x7c), name = (uint16_t)(BP - 0x2c);
    int16_t y = pedia_draw_title();
    text_clear(text);
    text_call(text_append_open_parenthesis, text);
    text_clear(name);
    text_table_string(name, data_word((uint16_t)(TERRAIN_TYPES + terrain * 16)));
    int forest = terrain >= TERRAIN_FIRST_FORESTED && terrain < 0x10;
    if (forest) {
        text_call(text_append_space, name);
        text_table_string(name, data_word(OTHER_NAMES));
    }
    call_far_function(crt_strcat, 2, text, name);
    y = (int16_t)(y + pedia_heading_close(text, 2, y) + 2);

    int16_t x = 7;
    int raised = terrain == TERRAIN_MOUNTAINS || terrain == TERRAIN_HILLS;
    int water = terrain == TERRAIN_OCEAN || terrain == TERRAIN_SEA_LANE;
    int arctic = terrain == TERRAIN_ARCTIC;
    int16_t tile = raised ? 3 : terrain >= TERRAIN_ARCTIC ? terrain : (int16_t)(terrain & 7);
    int forest_tile = 0;
    forest = terrain >= TERRAIN_FIRST_FORESTED && terrain < TERRAIN_ARCTIC;
    if (forest && tile == 1) {
        forest_tile = 1;    /* (a forested tile of its own) */
        tile = 0x11;
    }
    int16_t resource = (int16_t)data_word((uint16_t)(TERRAIN_RESOURCES + 2 * terrain));
    AX = (uint16_t)x;
    DX = (uint16_t)y;
    BX = (uint16_t)(x + 0x33);
    call_far_function_popping(draw_rectangle_outline, 6, data_byte(FRAME_COLOR_OUTER), (uint16_t)(y + 0x33),
                              SURFACE_ARGS(SCREEN_SURFACE));
    AX = (uint16_t)(x + 1);
    DX = (uint16_t)(y + 1);
    BX = (uint16_t)(x + 0x32);
    call_far_function_popping(draw_rectangle_outline, 6, data_byte(FRAME_COLOR_INNER), (uint16_t)(y + 0x32),
                              SURFACE_ARGS(SCREEN_SURFACE));
    for (int16_t row = 0; row < 3; row++) {
        int16_t ty = (int16_t)(row * 16 + y + 2);
        for (int16_t column = 0; column < 3; column++) {
            int16_t tx = (int16_t)(column * 16 + x + 2);
            int16_t place = data_byte((uint16_t)(PEDIA_FOREST_SPRITES + row * 3 + column));
            draw_tile(tile, tx, ty);
            if (forest && !forest_tile)
                draw_phys0((int16_t)(place + 0x41), tx, ty);
            if (terrain == TERRAIN_HILLS)
                draw_phys0((int16_t)(place + 0x31), tx, ty);
            if (terrain == TERRAIN_MOUNTAINS)
                draw_phys0((int16_t)(place + 0x21), tx, ty);
            if (!raised && !water && !forest && !arctic) {
                /* the open land: forest around the middle column and row */
                if (column != 1 && row != 1) {
                    if (terrain == 1)
                        draw_tile(0x11, tx, ty);
                    else
                        draw_phys0(0x41, tx, ty);
                }
                if (column == 1 && row == 2)
                    draw_phys0(0x96, tx, ty);       /* plowed */
            }
            if (!raised && !water && !arctic && column == 0) {
                if (row == 1)
                    draw_phys0(0x17, tx, ty);       /* a road */
                else if (row == 2)
                    draw_phys0(0x1b, tx, ty);
            }
            if (!water && column == 2) {
                if (row == 0) {                     /* a river */
                    draw_phys0(0x53, tx, ty);
                    draw_phys0(0x56, tx, ty);
                } else if (row == 1) {
                    draw_phys0(0x52, tx, ty);
                    draw_phys0(0x55, tx, ty);
                }
            }
            if (column == 1 && row == 1 && resource != -1)
                draw_phys0((int16_t)(resource + 0x5a), tx, ty);
        }
    }

    int16_t picture_bottom = (int16_t)(y + 0x40);
    x = (int16_t)(x + 0x38);
    int16_t line_y = y;
    for (int16_t job = 0; job < 9; job++) {
        uint8_t yield = data_byte((uint16_t)(TERRAIN_TYPES + terrain * 16 + TERRAIN_TYPE_YIELDS + job));
        if (!yield)
            continue;
        draw_icon_sprite((int16_t)(job + 0x52), x, line_y);
        int16_t tx = draw_yield(text, job, yield, (int16_t)(x + 0xc), line_y);
        tx = draw_resource_bonus(text, resource, job, tx, line_y);
        draw_expert_bonus(text, job, tx, line_y);
        line_y = (int16_t)(line_y + 0x10);
    }
    /* "Move Cost: 1    Defense or Ambush Bonus: +50%" */
    text_clear(text);
    text_table_string(text, data_word(LABEL_MOVE_COST));
    text_call(text_append_colon, text);
    append_number(text, data_byte((uint16_t)(TERRAIN_TYPES + terrain * 16 + TERRAIN_TYPE_MOVE_COST)));
    text_spaces(text, 4);
    text_table_string(text, data_word(LABEL_DEFENCE_BONUS));
    text_call(text_append_colon, text);
    text_call(text_append_plus, text);
    append_number(text, (uint16_t)(0x19 * data_byte((uint16_t)(TERRAIN_TYPES + terrain * 16 + TERRAIN_TYPE_DEFENCE))));
    text_call(text_append_percent, text);
    tiny_text_colored(text, x, (int16_t)(line_y + 6), text_colour());
    line_y = (int16_t)(line_y + 0x17);
    y = line_y < picture_bottom ? picture_bottom : line_y;

    call_far_function(crt_strcpy, 2, text, PEDIA_SECTION_TERRAIN);
    append_number(text, (uint16_t)terrain);
    set_data_word(MESSAGE_NEXT_Y, (uint16_t)y);
    call_far_function(message_set_string, 3, 0, name, SS);
    pedia_show_page_text(text);
    frame_leave();
}
