/* The screen: the game draws on a surface in memory (SCREEN_SURFACE) and copies the parts that
 * changed to the VGA memory, with the mouse pointer hidden meanwhile. */
#include "game.h"
#include "lift.h"

/* Copies a rectangle of the screen surface to the VGA (to the same place, or another). */
LIFTED_FAR_POPPING(screen_show_rectangle, 6) /* void (int x in AX, int y in DX, int to_x in BX,
                                                int to_y, int width, int height) */
{
    uint16_t x = AX, y = DX, to_x = BX;
    uint16_t to_y = arg_far(2), width = arg_far(1), height = arg_far(0);    /* pushed first to last */
    call_far_function(mouse_pointer_hold, 0);
    int hidden = call_far_function(mouse_pointer_hide_if_in_area, 0) != 0;
    call_far_function(surface_copy_to_vga, 8, SCREEN_SURFACE, DS, x, y, to_x, to_y, width, height);
    if (hidden)
        call_far_function(mouse_pointer_show, 0);
    call_far_function(mouse_pointer_release, 0);
    return_nothing();
}

/* A surface record: its width (the bytes per row) at +2, a far pointer to its pixels at +4. */
enum { SURFACE_WIDTH = 2, SURFACE_PIXELS = 4 };

static FarPointer pixel_address(uint16_t surface_segment, uint16_t surface, int16_t x, int16_t y)
{
    uint16_t width = RW(surface_segment, (uint16_t)(surface + SURFACE_WIDTH));
    uint16_t offset = RW(surface_segment, (uint16_t)(surface + SURFACE_PIXELS));
    uint16_t segment = RW(surface_segment, (uint16_t)(surface + SURFACE_PIXELS + 2));
    return far_pointer(segment, (uint16_t)(y * (int16_t)width + offset + x));
}

/* The address of a pixel of the surface (a near pointer in BX). */
LIFTED_FAR(surface_pixel_address) /* char far *(int x in AX, int y in DX, Surface *surface in BX) */
{
    FarPointer pixel = pixel_address(DS, BX, (int16_t)AX, (int16_t)DX);
    CX = AX;
    return_long((uint32_t)pixel.segment << 16 | pixel.offset);
}

/* The surface record is passed by value, on the stack. */
LIFTED_FAR_POPPING(surface_set_pixel, 8) /* void (int x in AX, int y in DX, int colour in BX, Surface) */
{
    FarPointer pixel = pixel_address(SS, (uint16_t)(SP + 4), (int16_t)AX, (int16_t)DX);
    set_far_byte(pixel, 0, (uint8_t)BX);
    AX = BX;
}

LIFTED_FAR_POPPING(surface_get_pixel, 8) /* char (int x in AX, int y in DX, Surface) */
{
    FarPointer pixel = pixel_address(SS, (uint16_t)(SP + 4), (int16_t)AX, (int16_t)DX);
    return_byte(far_byte(pixel, 0));
}

/* A far pointer with its offset below 16 (segment + offset / 16). */
LIFTED_FAR_POPPING(far_pointer_normalize, 4) /* char far *(char far *pointer) */
{
    uint16_t offset = arg_far(0), segment = arg_far(1);
    BX = (uint16_t)(offset >> 4);
    return_long((uint32_t)(uint16_t)(segment + BX) << 16 | (offset & 0x0f));
}

static uint32_t linear_pixel_address(uint16_t surface, int16_t x, int16_t y)
{
    FarPointer pixel = pixel_address(SS, surface, x, y);
    return (uint32_t)pixel.segment * 16 + pixel.offset;
}

/* Copies a rectangle from one surface to the same place in another (records passed by value:
 * the destination, then the source). Returns 0, copying nothing, when either has no pixels. */
LIFTED_FAR_POPPING(surface_copy_rectangle, 18) /* int (int x in AX, int y in DX, int width in BX,
                                                  int height, Surface destination, Surface source) */
{
    int16_t x = (int16_t)AX, y = (int16_t)DX;
    uint16_t width = BX, height = arg_far(0);
    uint16_t destination = (uint16_t)(SP + 4 + 2), source = (uint16_t)(SP + 4 + 10);
    int both = (RW(SS, (uint16_t)(source + SURFACE_PIXELS)) | RW(SS, (uint16_t)(source + SURFACE_PIXELS + 2))) &&
               (RW(SS, (uint16_t)(destination + SURFACE_PIXELS)) |
                RW(SS, (uint16_t)(destination + SURFACE_PIXELS + 2)));
    if (both) {
        uint32_t from = linear_pixel_address(source, x, y), to = linear_pixel_address(destination, x, y);
        uint16_t from_skip = (uint16_t)(RW(SS, (uint16_t)(source + SURFACE_WIDTH)) - width);
        uint16_t to_skip = (uint16_t)(RW(SS, (uint16_t)(destination + SURFACE_WIDTH)) - width);
        for (; height; height--) {
            for (uint16_t i = 0; i < width; i++)
                WB((uint16_t)((to + i) >> 4), (uint16_t)((to + i) & 15), RB((uint16_t)((from + i) >> 4), (uint16_t)((from + i) & 15)));
            from += width + (int16_t)from_skip;
            to += width + (int16_t)to_skip;
        }
    }
    AX = (uint16_t)both;
}
