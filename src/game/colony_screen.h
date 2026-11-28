/* Helpers shared by the colony screen's files (colony_screen*.c). */
#ifndef RECOL_COLONY_SCREEN_H
#define RECOL_COLONY_SCREEN_H

#include "game.h"
#include "lift.h"

/* ---- helpers ---- */

static inline uint16_t colony_record(void) { return data_word(SELECTED_COLONY_RECORD); }
static inline uint8_t colony_byte(uint16_t field) { return data_byte((uint16_t)(colony_record() + field)); }

/* A surface record as 4 stack arguments (height, width, pixels offset, segment). */
#define SURFACE_ARGS(record) data_word(record), data_word((uint16_t)((record) + 2)), \
                             data_word((uint16_t)((record) + 4)), data_word((uint16_t)((record) + 6))

/* The ICONS.SS sprite's width and height (its header: 12 bytes per sprite from +0x3e). */
static inline int16_t icon_width(int16_t icon)
{
    FarPointer sheet = data_far_pointer(ICON_SPRITES);
    return (int16_t)RW(sheet.segment, (uint16_t)(sheet.offset + icon * 12 + 0x3e));
}
static inline int16_t icon_height(int16_t icon)
{
    FarPointer sheet = data_far_pointer(ICON_SPRITES);
    return (int16_t)RW(sheet.segment, (uint16_t)(sheet.offset + icon * 12 + 0x40));
}

/* Copies a rectangle of the screen surface to the VGA, to the same place. */
static inline void show_rectangle(int16_t x, int16_t y, int16_t width, int16_t height)
{
    AX = BX = (uint16_t)x;
    DX = (uint16_t)y;
    call_far_function_popping(screen_show_rectangle, 3, (uint16_t)height, (uint16_t)width, (uint16_t)y);
}

static inline void outline_rectangle(int16_t left, int16_t top, int16_t right, int16_t bottom, uint8_t colour)
{
    AX = (uint16_t)left;
    DX = (uint16_t)top;
    BX = (uint16_t)right;
    call_far_function_popping(draw_rectangle_outline, 6, colour, (uint16_t)bottom, SURFACE_ARGS(SCREEN_SURFACE));
}

static inline void draw_sprite_on(uint16_t surface, uint16_t sheet_pointer, int16_t sprite, int16_t x, int16_t y)
{
    FarPointer sheet = data_far_pointer(sheet_pointer);
    AX = (uint16_t)sprite;
    DX = (uint16_t)x;
    BX = surface;
    call_far_function_popping(sprite_draw, 3, (uint16_t)y, sheet.offset, sheet.segment);
}

static inline void draw_icon_row(int16_t icon, int16_t count, int16_t x, int16_t y, int16_t width, int16_t spacing,
                          int16_t crossed)
{
    AX = (uint16_t)icon;
    DX = BX = (uint16_t)count;
    call_far_function_popping(icon_row_draw, 6, 0, (uint16_t)crossed, (uint16_t)spacing, (uint16_t)width,
                              (uint16_t)y, (uint16_t)x);
}

static inline void draw_icon_with_shadow(int16_t icon, int16_t x, int16_t y, int16_t shadow)
{
    AX = (uint16_t)icon;
    DX = (uint16_t)x;
    BX = (uint16_t)y;
    call_far_function_popping(icon_draw_with_shadow, 1, (uint16_t)shadow);
}

/* The colonist shown selected: the one picked up while a button is held on the population. */
static inline uint16_t shown_selected_colonist(void)
{
    if (data_word(MOUSE_PREVIOUS_BUTTONS) && data_word(COLONY_SCREEN_MOUSE_AREA) == AREA_POPULATION)
        return data_word(COLONY_SCREEN_PRESSED_COLONIST);
    return data_word(COLONY_SCREEN_SELECTED_COLONIST);
}

static inline int has_building(int16_t building) { return call_far_function(current_colony_has_building, 1, (uint16_t)building) != 0; }

/* Space on the emulated stack for a function's local variables that callees get pointers to. */
static inline uint16_t stack_reserve(uint16_t bytes)
{
    SP = (uint16_t)(SP - bytes);
    return SP;
}

/* What is under a part of the screen: the picture. */
static inline void restore_background(int16_t x, int16_t y, int16_t width, int16_t height)
{
    call_far_function(colony_screen_restore_background, 4, (uint16_t)x, (uint16_t)y, (uint16_t)width, (uint16_t)height);
}

#endif
