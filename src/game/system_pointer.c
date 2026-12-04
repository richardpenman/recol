/* The game's mouse pointer shown as the system's (system_pointer.h). */
#include "system_pointer.h"

#include <stdlib.h>
#include <string.h>

#include "dos/cpu.h"
#include "dos/machine.h"
#include "game.h"
#include "hd.h"
#include "platform/platform.h"
#include "renderer.h"

static uint16_t data_segment;

void system_pointer_data_segment(uint16_t ds) { data_segment = ds; }

/* Whether this run wants it at all: not when the replacements are checked against the original,
 * nor with RECOL_POINTER=drawn. */
static int wanted(void)
{
    static int known = -1;
    if (known < 0) {
        const char *setting = getenv("RECOL_POINTER");
        known = !(setting && !strcmp(setting, "drawn")) && !getenv("RECOL_VERIFY") && !getenv("RECOL_ORIGINAL") &&
                !getenv("RECOL_DOS_PROGRAM");
    }
    return known;
}

int system_pointer_on(void) { return wanted() && plat_system_pointer_fits(); }

void system_pointer_present(int shown)
{
    if (!wanted() || !data_segment)
        return;
    enum {
        POINTER_IMAGE_SIZE = 16,
        POINTER_SURFACE_MODE = MOUSE_POINTER_SURFACE + 8,   /* the video mode its procedures are for */
        HOT_SPOT_Y = MOUSE_HOT_SPOT_X + 2,
    };
    static int visible;
    uint8_t level = RB(data_segment, MOUSE_POINTER_LEVEL);
    if (!shown || RW(data_segment, POINTER_SURFACE_MODE) != 0x13)
        visible = 0;
    else if (level != 0x80)     /* (0x80: mouse_pointer_release's moment, as it was) */
        visible = (int8_t)level >= 0;
    /* the image as the renderer drew it: in full colour from the HD layer's, else the palette's */
    static uint32_t image[POINTER_IMAGE_SIZE * 8 * POINTER_IMAGE_SIZE * 8];
    const uint8_t *pixels = render_pixels_of(&mem[LIN(data_segment, MOUSE_POINTER_IMAGE)]);
    int n = hd_n >= 2 ? hd_pointer_image(pixels, vga_dac, image) : 0;
    if (!n) {
        n = 1;
        for (int i = 0; i < POINTER_IMAGE_SIZE * POINTER_IMAGE_SIZE; i++) {
            const uint8_t *rgb = vga_dac + 3 * pixels[i];
            uint32_t r = rgb[0] & 63, g = rgb[1] & 63, b = rgb[2] & 63;
            image[i] = pixels[i] == 0xff ? 0
                                         : 0xff000000u | (r << 2 | r >> 4) << 16 | (g << 2 | g >> 4) << 8 | (b << 2 | b >> 4);
        }
    }
    plat_set_system_pointer(image, n, RW(data_segment, MOUSE_HOT_SPOT_X) & 15, RW(data_segment, HOT_SPOT_Y) & 15,
                            visible);
}
