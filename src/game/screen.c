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
