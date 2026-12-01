/* sides_preview GAME_DIR OUT_DIR: each of the game's full-screen pictures (*.PIK) as the resizable
 * screen shows a 320x200 screen in a wider window (RECOL_WINDOW, default 1600x900), with the sides
 * RECOL_SIDES chooses (blur, edges or black; the side art in the custom folder,
 * custom/sidebar/NAME.png, where there is some): OUT_DIR/NAME.bmp. For comparing the styles and
 * for making side art. */
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

#include "engine/mads.h"
#include "platform/platform.h"

enum { MAX_PICTURES = 64 };

int main(int argc, char **argv)
{
    if (argc != 3) {
        fprintf(stderr, "usage: [RECOL_SIDES=blur|edges|black] sides_preview GAME_DIR OUT_DIR\n");
        return 2;
    }
    const char *game = argv[1], *out = argv[2];
    if (!getenv("SDL_VIDEODRIVER"))
        setenv("SDL_VIDEODRIVER", "offscreen", 1);
    setenv("RECOL_RESIZABLE", "1", 1);
    setenv("RECOL_WINDOW_SHOTS", "1", 1);
    if (!getenv("RECOL_WINDOW"))
        setenv("RECOL_WINDOW", "1600x900", 1);
    if (plat_init(game, 1) != 0)
        return 1;
    uint8_t game_palette[768];
    if (mads_load_palette("VICEROY.PAL", game_palette) != 0) {
        fprintf(stderr, "sides_preview: no VICEROY.PAL in %s\n", game);
        return 1;
    }
    static char names[MAX_PICTURES][16];
    int count = plat_list_game_files(".PIK", names, MAX_PICTURES), failures = 0;
    for (int i = 0; i < count; i++) {
        Picture pic;
        if (picture_load(names[i], &pic) != 0) {
            failures++;
            continue;
        }
        /* (a smaller picture, e.g. the colony's, at the screen's top left, as the game draws it) */
        static uint8_t screen[320 * 200];
        memset(screen, 0, sizeof screen);
        for (int y = 0; y < pic.height && y < 200; y++)
            memcpy(screen + y * 320, pic.pixels + (size_t)y * pic.width, (size_t)(pic.width < 320 ? pic.width : 320));
        if (pic.width != 320 || pic.height != 200)
            printf("sides_preview: %s is %dx%d\n", names[i], pic.width, pic.height);
        char name[16];
        memcpy(name, names[i], sizeof name);
        name[sizeof name - 1] = 0;
        char *dot = strrchr(name, '.');
        if (dot)
            *dot = 0;
        plat_set_screen_name(name);
        plat_set_palette(pic.has_palette ? pic.palette : game_palette);
        plat_present_indexed(screen, 320, 200);
        char path[1200];
        snprintf(path, sizeof path, "%s/%s.bmp", out, name);
        if (plat_save_screenshot(path) != 0)
            failures++;
        picture_free(&pic);
    }
    plat_shutdown();
    printf("sides_preview: %d pictures, %d failed\n", count, failures);
    return failures ? 1 : 0;
}
