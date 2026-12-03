/* The screen: the game draws on a surface in memory (SCREEN_SURFACE) and copies the parts that
 * changed to the VGA memory, with the mouse pointer hidden meanwhile. The drawing primitives are
 * in draw.c. */
#include "game.h"
#include "lift.h"
#include "native.h"

/* Copies a rectangle of the screen surface to the VGA (to the same place, or another). */
LIFTED_FAR_POPPING(screen_show_rectangle, 6) /* void (int x in AX, int y in DX, int to_x in BX,
                                                int to_y, int width, int height) */
{
    uint16_t x = AX, y = DX, to_x = BX;
    uint16_t to_y = arg_far(2), width = arg_far(1), height = arg_far(0);    /* pushed first to last */
    /* the resizable screen's map mode: what is shown to the 320x200 screen's right or bottom
     * edge is shown to the real one's */
    if (wide_map_mode() && x == to_x && y == to_y) {
        if (x + width == 320)
            width = (uint16_t)(wide_width() - x);
        if (y + height == 200)
            height = (uint16_t)(wide_height() - y);
    }
    call_far_function(mouse_pointer_hold, 0);
    int hidden = call_far_function(mouse_pointer_hide_if_in_area, 0) != 0;
    c_surface_copy_to_vga(far_pointer(DS, SCREEN_SURFACE), x, y, to_x, to_y, width, height);
    if (hidden)
        call_far_function(mouse_pointer_show, 0);
    call_far_function(mouse_pointer_release, 0);
    return_nothing();
}

/* A far pointer with its offset below 16 (segment + offset / 16). */
LIFTED_FAR_POPPING(far_pointer_normalize, 4) /* char far *(char far *pointer) */
{
    uint16_t offset = arg_far(0), segment = arg_far(1);
    BX = (uint16_t)(offset >> 4);
    return_long((uint32_t)(uint16_t)(segment + BX) << 16 | (offset & 0x0f));
}
