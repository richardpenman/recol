/* The woodcuts (overlay 22's second segment): the full-screen pictures of the game's "firsts"
 * (WDCUT00.SS ...), in a wooden frame (WOODFRAM.SS), with a name plate below (NAMEPLAT.SS: its
 * left end, middle pieces and right end) giving the year and the event's line of WOODCUT.TXT.
 *
 * woodcut_show waits for a key or a click (unless the event is negative: then shown on a faded
 * palette and left on the screen, not waited for, used at the game's start); it is lifted in
 * widescreen.c (the map mode left first), which calls woodcut_show_body here. */
#include "pedia.h"

/* Clears the screen surface and shows it. */
LIFTED_FAR(screen_clear_and_show) /* void (void) */
{
    AX &= 0xff00;
    call_far_function_popping(surface_fill, 4, SURFACE_ARGS(SCREEN_SURFACE));
    show_rectangle(0, 0, 0x140, 0xc8);
}

/* Sprite 1 of the sheet, placed by sprite 0's +8 and +10 words (its centre's x, its bottom). */
LIFTED_NEAR(woodcut_draw_centred) /* void (SpriteSheet far *sheet) */
{
    pedia_frame_enter(8);
    FarPointer sheet = far_pointer(RW(SS, (uint16_t)(BP + 6)), RW(SS, (uint16_t)(BP + 4)));
    int16_t x = (int16_t)-(int16_t)((int16_t)((int16_t)far_word(sheet, 0x4a) >> 1) - (int16_t)far_word(sheet, 0x46));
    uint16_t y = (uint16_t)(far_word(sheet, 0x48) - far_word(sheet, 0x4c) + 1);
    AX = 1;
    DX = (uint16_t)x;
    BX = SCREEN_SURFACE;
    call_far_function_popping(sprite_draw, 3, y, sheet.offset, sheet.segment);
    pedia_frame_leave();
}

/* Frame offsets of woodcut_show's locals. */
enum {
    W_RESULT = 0xa4,        /* word: 1 until shown */
    W_NAME = 0xa2,          /* chars: the picture's name, then the event's line */
    W_TEXT = 0x50,          /* chars: "1600: ..." built, then the line alone (the original copies it back over) */
    W_PALETTE = 0x3a4,      /* 768 bytes */
};

static void draw_plate(int16_t sprite, int16_t x, FarPointer plate)
{
    AX = (uint16_t)sprite;
    DX = (uint16_t)x;
    BX = SCREEN_SURFACE;
    call_far_function_popping(sprite_draw, 3, 0xa2, plate.offset, plate.segment);
}

static FarPointer load_sheet(uint16_t name)
{
    AX = 0;
    BX = name;
    call_far_function(sprite_arena_load_sheet, 0);
    return far_pointer_result();
}

void woodcut_show_body(void)
{
    pedia_frame_enter(0x3c8);
    PUSH(SI);
    uint16_t name = (uint16_t)(BP - W_NAME), text = (uint16_t)(BP - W_TEXT), palette = (uint16_t)(BP - W_PALETTE);
    uint16_t event_arg = (uint16_t)(BP + 6);
    WW(SS, (uint16_t)(BP - W_RESULT), 1);
    int no_wait = 0;
    FarPointer font = far_pointer(0, 0);
    if ((int16_t)RW(SS, event_arg) < 0) {
        WW(SS, event_arg, (uint16_t)-(int16_t)RW(SS, event_arg));
        no_wait = 1;
    }
    call_far_function(crt_strcpy, 2, name, WOODCUT_PICTURE_PREFIX);
    AX = RW(SS, event_arg);
    DX = 2;
    call_far_function_popping(text_append_zero_padded_number, 2, name, SS);
    call_far_function_popping(file_name_add_default_extension, 4, WOODCUT_PICTURE_EXTENSION, DS, name, SS);
    BX = name;
    if (!call_far_function(game_file_exists, 0))
        goto end;
    BX = WOODCUT_FONT_NAME;
    call_far_function(font_load, 0);
    font = far_pointer_result();
    if (far_pointer_is_null(font))
        goto end;
    call_far_function(sprite_arena_reset, 0);
    FarPointer frame = load_sheet(WOODCUT_FRAME_NAME);
    if (far_pointer_is_null(frame))
        goto cleanup;
    FarPointer plate = load_sheet(WOODCUT_PLATE_NAME);
    if (far_pointer_is_null(plate))
        goto cleanup;
    if (no_wait) {
        call_far_function_popping(palette_read_vga, 2, palette, SS);
        AX = 1;
        call_far_function_popping(palette_fade_out, 2, palette, SS);
    }
    set_data_word(SPRITE_PALETTE_DESTINATION, palette);
    set_data_word(SPRITE_PALETTE_DESTINATION + 2, SS);
    FarPointer picture = load_sheet(name);
    if (far_pointer_is_null(picture))
        goto cleanup;
    call_far_function(screen_clear_and_show, 0);
    if (!no_wait)
        set_data_word(PALETTE_CYCLING, 0);
    call_far_function_popping(palette_set, 2, palette, SS);
    call_near_function(woodcut_draw_centred, 2, frame.offset, frame.segment);
    int16_t left = (int16_t)far_word(plate, 0x4a), middle = (int16_t)far_word(plate, 0x56),
            right = (int16_t)far_word(plate, 0x62);
    if (no_wait && RW(SS, event_arg) == 1)
        WW(SS, event_arg, 0);

    /* the event's line: line `event` of WOODCUT.TXT's section */
    call_far_function(text_file_open_section, 2, WOODCUT_TEXT_FILE, WOODCUT_TEXT_SECTION);
    uint16_t line = 0;
    for (int16_t i = 0; (int16_t)RW(SS, event_arg) >= i; i++)
        line = call_far_function(text_file_read_line, 0);
    call_far_function(text_file_close, 0);
    call_far_function(crt_strcpy, 2, name, line);
    text_clear(text);
    call_far_function(crt_itoa, 3, data_word(YEAR), text, 10);
    call_far_function(crt_strcat, 2, text, WOODCUT_YEAR_SEPARATOR);
    call_far_function(crt_strcat, 2, text, name);
    call_far_function(crt_strcpy, 2, text, name);
    AX = 0;
    int16_t width = (int16_t)call_far_function_popping(font_text_width, 4, text, SS, font.offset, font.segment);

    /* the name plate: wide enough for the text in middle pieces */
    int16_t pieces_width = 0, pieces = 0;
    while (pieces_width < width) {
        pieces_width = (int16_t)(pieces_width + middle);
        pieces++;
    }
    int16_t x = (int16_t)(0xa0 - ((int16_t)(pieces_width + right + left) >> 1));
    draw_plate(1, x, plate);
    x = (int16_t)(x + left);
    for (int16_t i = 0; pieces > i; i++) {
        draw_plate(2, x, plate);
        x = (int16_t)(x + middle);
    }
    draw_plate(3, x, plate);
    AX = 0xffff;
    DX = 0x5c;
    BX = 0x5e;
    call_far_function_popping(font_set_colors, 1, 0x5d);
    AX = (uint16_t)-(int16_t)((int16_t)(width >> 1) - 0xa0);
    DX = 0xa5;
    BX = SCREEN_SURFACE;
    call_far_function_popping(font_draw_text, 5, 0, text, SS, font.offset, font.segment);
    AX = 0x3f;
    DX = 0x28;
    BX = 0xc0;
    call_far_function_popping(fill_rectangle, 6, 0xa, 0x70, SURFACE_ARGS(SCREEN_SURFACE));
    show_rectangle(0, 0, 0x140, 0xc8);
    call_near_function(woodcut_draw_centred, 2, picture.offset, picture.segment);
    call_far_function(screen_show_bytes, 1, 8);
    if (!no_wait) {
        call_far_function(keys_discard, 0);
        call_far_function(wait_for_key_or_click, 0);
        call_far_function(screen_clear_and_show, 0);
    }
    WW(SS, (uint16_t)(BP - W_RESULT), 0);

cleanup:
    if (!no_wait) {
        call_far_function_popping(palette_set, 2, 0xfc00, 0xa000);
        set_data_word(PALETTE_CYCLING, (data_byte(HEADER_FLAGS_HIGH) & 1) == 0);
    }
    set_data_word(SPRITE_PALETTE_DESTINATION + 2, 0);
    set_data_word(SPRITE_PALETTE_DESTINATION, 0);
    if (!far_pointer_is_null(font))
        call_far_function_popping(memory_free, 2, font.offset, font.segment);
    call_far_function(sprite_arena_reload, 0);
    if (!no_wait)
        call_far_function(screen_redraw_all, 0);
end:
    AX = RW(SS, (uint16_t)(BP - W_RESULT));
    pedia_frame_leave();
}
