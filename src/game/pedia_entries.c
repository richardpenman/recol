/* The Colonizopedia (overlay 22): the pages' common parts, the goods' page, the founding fathers'
 * and the other entries' pages.
 *
 * A page: the wood panel (WOODPANL.PIK, or plain colour 8) with "ENCYCLOPEDIA OF COLONIZATION"
 * at the top, the entry's name and its category ("(Horses: Trade Goods)", the category from
 * PEDIA.TXT's @PEDIA section) below it, the entry's pictures, then its text: the message of
 * PEDIA.TXT named after the kind and the number (CARGO8, UNIT11 ...), drawn on the panel without a
 * box. The pages wait for a key or a click: not checked against the originals. */
#include "pedia.h"

/* The wood panel on the screen, kept in the background surface too (what is under the texts). */
LIFTED_FAR(screen_draw_wood_panel) /* void (void) */
{
    if (call_far_function(picture_load_into_surface, 6, WOOD_PANEL_PICTURE, SURFACE_ARGS(SCREEN_SURFACE), 0)) {
        AX = (uint16_t)((AX & 0xff00) | 8);
        call_far_function_popping(surface_fill, 4, SURFACE_ARGS(SCREEN_SURFACE));
    }
    AX = 0;
    DX = 0;
    BX = 0x140;
    call_far_function_popping(surface_copy_rectangle, 9, 0xc8, SURFACE_ARGS(BACKGROUND_SURFACE),
                              SURFACE_ARGS(SCREEN_SURFACE));
}

/* Appends the category's name (line `kind` of PEDIA.TXT's @PEDIA section). */
LIFTED_FAR(pedia_append_text) /* char * (char *text, int kind) */
{
    pedia_frame_enter(0);
    call_far_function(text_file_read_section_line, 3, PEDIA_TEXT_FILE, PEDIA_TEXT_SECTION, RW(SS, (uint16_t)(BP + 8)));
    call_far_function(crt_strcat, 2, RW(SS, (uint16_t)(BP + 6)), TEXT_FILE_LINE);
    pedia_frame_leave();
}

/* The message of PEDIA.TXT named by the text, drawn on the panel (the screen kept in the background
 * surface, no box, in the tiny font) and left there: it does not wait. */
LIFTED_FAR(pedia_show_text) /* void (char *section) */
{
    pedia_frame_enter(0);
    AX = 0;
    DX = 0;
    BX = 0x140;
    call_far_function_popping(surface_copy_rectangle, 9, 0xc8, SURFACE_ARGS(BACKGROUND_SURFACE),
                              SURFACE_ARGS(SCREEN_SURFACE));
    call_far_function(message_next_without_box, 0);
    set_data_byte(MESSAGE_NEXT_FLAGS, (uint8_t)(data_byte(MESSAGE_NEXT_FLAGS) | 0x20));
    set_data_word(MESSAGE_FONT, data_word(TINY_FONT));
    set_data_word(MESSAGE_FONT + 2, data_word(TINY_FONT + 2));
    BX = PEDIA_MESSAGE_FILE;
    AX = RW(SS, (uint16_t)(BP + 6));
    DX = 0;
    call_far_function(message_show, 0);
    AX = data_word(LARGE_FONT);
    DX = data_word(LARGE_FONT + 2);
    set_data_word(MESSAGE_FONT, AX);
    set_data_word(MESSAGE_FONT + 2, DX);
    pedia_frame_leave();
}

/* ---- the pages' common parts ---- */

int16_t pedia_draw_title(void)
{
    call_far_function(screen_draw_wood_panel, 0);
    uint16_t colour = highlight_colour();
    call_far_function(string_table_entry_far, 1, data_word(LABEL_PEDIA_TITLE));
    call_far_function(tiny_text_draw_centered, 6, AX, DX, 0, 0x140, 5, colour);
    return (int16_t)(tiny_font_height() + 7);
}

void pedia_heading_open(uint16_t text, uint16_t name_index)
{
    text_clear(text);
    text_call(text_append_open_parenthesis, text);
    text_table_string(text, name_index);
}

uint16_t pedia_heading_close(uint16_t text, uint16_t kind, int16_t y)
{
    text_call(text_append_colon, text);
    call_far_function(pedia_append_text, 2, text, kind);
    text_call(text_append_close_parenthesis, text);
    call_far_function(tiny_text_draw_centered, 6, text, SS, 0, 0x140, (uint16_t)y, highlight_colour());
    return tiny_font_height();
}

void pedia_show_page_text(uint16_t text)
{
    call_far_function(pedia_show_text, 1, text);
    show_rectangle(0, 0, 0x140, 0xc8);
    call_far_function(wait_for_key_or_click, 0);
}

void pedia_show_page(uint16_t text, uint16_t section, uint16_t number, int16_t y, uint16_t name_index)
{
    call_far_function(crt_strcpy, 2, text, section);
    text_number(text, number);
    set_data_word(MESSAGE_NEXT_Y, (uint16_t)y);
    call_far_function(message_set_table_string, 2, 0, name_index);
    pedia_show_page_text(text);
}

/* ---- the goods ---- */

static uint16_t cargo_name(int16_t cargo) { return data_word((uint16_t)(CARGO_NAMES + 2 * cargo)); }
static uint16_t job_expert_name(int16_t job) { return data_word((uint16_t)(JOBS + job * JOB_SIZE + JOB_EXPERT_NAME)); }

/* A row of the goods' page at y: the expert who makes them (job, -1: none), the goods' icon and
 * six more behind it, the name and "(with Expert Farmers)". Cargo -1: fish (the fisherman's). */
LIFTED_FAR(pedia_draw_cargo_row) /* void (int cargo, int job, int y) */
{
    pedia_frame_enter(0x58);
    int16_t cargo = (int16_t)RW(SS, (uint16_t)(BP + 6)), y = (int16_t)RW(SS, (uint16_t)(BP + 10));
    uint16_t text = (uint16_t)(BP - 0x52);
    int16_t x = 10, icon = (int16_t)(cargo + 0x17);
    if (cargo == 0x10)
        icon = 0x37;
    uint16_t name = cargo_name(cargo);
    if (cargo < 0) {
        icon = 0x3a;
        WW(SS, (uint16_t)(BP + 8), 8);      /* (its argument changed in place) */
        name = data_word(LABEL_FISH);
    }
    int16_t job = (int16_t)RW(SS, (uint16_t)(BP + 8));
    if (job >= 0) {
        draw_icon_sprite((int16_t)(job + 0x52), x, (int16_t)(y - 2));
        x = (int16_t)(x + 0xe);
    }
    draw_icon_sprite(icon, x, y);
    x = (int16_t)(x + 0x10);
    for (int i = 0; i < 6; i++) {
        draw_icon_sprite(icon, x, y);
        x = (int16_t)(x + 4);
    }
    x = (int16_t)(x + 0xc);
    text_clear(text);
    text_table_string(text, name);
    if (job >= 0) {
        text_call(text_append_space, text);
        text_call(text_append_open_parenthesis, text);
        text_table_string(text, data_word(LABEL_WITH));
        text_call(text_append_space, text);
        text_table_string(text, job_expert_name(job));
        text_call(text_append_close_parenthesis, text);
    }
    tiny_text_colored(text, x, (int16_t)(y + 4), text_colour());
    pedia_frame_leave();
}

/* The goods' page: the rows of the raw goods and what is made from them (food: also fish; silver,
 * horses, trade goods: alone; ore, tools, muskets together). */
LIFTED_FAR_UNCHECKED(pedia_show_cargo) /* void (int cargo) */
{
    pedia_frame_enter(0x66);
    PUSH(SI);
    int16_t cargo = (int16_t)RW(SS, (uint16_t)(BP + 6));
    uint16_t text = (uint16_t)(BP - 0x52);
    int16_t y = pedia_draw_title();
    pedia_heading_open(text, cargo_name(cargo));
    y = (int16_t)(y + pedia_heading_close(text, 0, y) + 0xe);
    int16_t rows = 0, goods[3], jobs[3];
    if (cargo == FOOD) {
        goods[0] = jobs[0] = cargo;
        goods[1] = jobs[1] = -1;
        rows = 2;
    } else if (cargo == HORSES || cargo == TRADE_GOODS) {
        goods[0] = cargo;
        jobs[0] = -1;
        rows = 1;
    } else if (cargo == SILVER) {
        goods[0] = jobs[0] = cargo;
        rows = 1;
    } else if (cargo == ORE || cargo == TOOLS || cargo == MUSKETS) {
        goods[0] = jobs[0] = ORE;
        goods[1] = jobs[1] = TOOLS;
        goods[2] = jobs[2] = MUSKETS;
        rows = 3;
    } else if (cargo == LUMBER) {
        goods[0] = jobs[0] = cargo;
        goods[1] = 0x10;    /* hammers */
        jobs[1] = MASTER_CARPENTER;
        rows = 2;
    } else if (cargo < 8) {
        goods[0] = jobs[0] = cargo;
        goods[1] = jobs[1] = (int16_t)(cargo + 8);
        rows = 2;
    } else {
        goods[0] = jobs[0] = (int16_t)(cargo - 8);
        goods[1] = jobs[1] = cargo;
        rows = 2;
    }
    for (int16_t i = 0; i < rows; i++) {
        call_far_function(pedia_draw_cargo_row, 3, (uint16_t)goods[i], (uint16_t)jobs[i], (uint16_t)y);
        y = (int16_t)(y + 0x14);
    }
    pedia_show_page(text, PEDIA_SECTION_CARGO, (uint16_t)cargo, (int16_t)(y + 10), cargo_name(cargo));
    pedia_frame_leave();
}

/* ---- the founding fathers, the others (concepts) ---- */

/* A page with no pictures: the heading and the text. */
static void show_plain_page(uint16_t name_index, uint16_t kind, uint16_t section)
{
    pedia_frame_enter(0x58);
    PUSH(SI);
    uint16_t text = (uint16_t)(BP - 0x50);
    int16_t y = pedia_draw_title();
    pedia_heading_open(text, name_index);
    y = (int16_t)(y + pedia_heading_close(text, kind, y) + 0xe);
    pedia_show_page(text, section, RW(SS, (uint16_t)(BP + 6)), y, name_index);
    pedia_frame_leave();
}

LIFTED_FAR_UNCHECKED(pedia_show_father) /* void (int father) */
{
    show_plain_page(data_word((uint16_t)(FATHERS + (int16_t)arg_far(0) * FATHER_SIZE)), 5, PEDIA_SECTION_FATHER);
}

LIFTED_FAR_UNCHECKED(pedia_show_misc) /* void (int entry) */
{
    show_plain_page(data_word((uint16_t)(PEDIA_MISC_NAMES + 2 * (int16_t)arg_far(0))), 6, PEDIA_SECTION_MISC);
}
