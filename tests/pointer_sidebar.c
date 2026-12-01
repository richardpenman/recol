/* pointer_sidebar: the system's mouse pointer over the window (src/platform/sdl_platform.c).
 *
 * A 320x200 screen (the colony, Europe, the reports, the menus) in a wider window is drawn with
 * its edges carried out to the window's sides: the window is all picture there, so moving the mouse
 * into those side bars keeps the system's pointer hidden and the game's own pointer held at the
 * picture's edge (it used to turn into the system's pointer as soon as the mouse left the 320
 * columns). A picture shown with black borders around it (the map screen in a window it doesn't
 * fill) still shows the system's pointer over the borders.
 *
 * Runs without a display (SDL's offscreen driver); exits 0 when all checks pass. */
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <SDL.h>

#include "platform/platform.h"

enum { WINDOW_W = 1280, WINDOW_H = 600 };

static int failures;

static void move_to(int x, int y)
{
    SDL_Event e;
    memset(&e, 0, sizeof e);
    e.type = SDL_MOUSEMOTION;
    e.motion.windowID = SDL_GetWindowID(SDL_GetMouseFocus());
    e.motion.x = x;
    e.motion.y = y;
    SDL_PushEvent(&e);
    plat_poll();
}

static void check(const char *what, int x, int y, int want_hidden, int want_game_x)
{
    move_to(x, y);
    int hidden = SDL_ShowCursor(SDL_QUERY) == SDL_DISABLE;
    int game_x, game_y, buttons;
    plat_mouse(&game_x, &game_y, &buttons);
    int ok = hidden == want_hidden && (want_game_x < 0 || game_x == want_game_x);
    printf("%s %s: window %d,%d -> system pointer %s, game pointer x %d\n", ok ? "ok  " : "FAIL", what, x, y,
           hidden ? "hidden" : "shown", game_x);
    if (!ok)
        failures++;
}

int main(void)
{
    setenv("SDL_VIDEODRIVER", "offscreen", 1);
    setenv("RECOL_RESIZABLE", "1", 1);
    static char window[32];
    snprintf(window, sizeof window, "%dx%d", WINDOW_W, WINDOW_H);
    setenv("RECOL_WINDOW", window, 1);
    if (plat_init(".", 1) != 0)
        return 2;
    uint8_t palette[768];
    for (int i = 0; i < 768; i++)
        palette[i] = (uint8_t)(i & 63);
    plat_set_palette(palette);

    /* a 320x200 screen: fitted at 4:3 in the middle (600 high: 800 wide, from x 240), its edges
     * carried out to the sides */
    static uint8_t screen[320 * 200];
    for (int i = 0; i < 320 * 200; i++)
        screen[i] = (uint8_t)(i % 251);
    plat_present_indexed(screen, 320, 200);
    check("320x200, the middle", WINDOW_W / 2, WINDOW_H / 2, 1, 160);
    check("320x200, the left side bar", 20, WINDOW_H / 2, 1, 0);
    check("320x200, the right side bar", WINDOW_W - 20, WINDOW_H / 2, 1, 319);
    check("320x200, back in the middle", WINDOW_W / 2, WINDOW_H / 2, 1, 160);

    /* a picture smaller than the window that isn't 320x200 (the map screen before the window is
     * resized to it): centred with black borders, where the system's pointer shows */
    static uint8_t map[640 * 400];
    for (int i = 0; i < 640 * 400; i++)
        map[i] = (uint8_t)(i % 241);
    plat_present_indexed(map, 640, 400);
    check("640x400, the middle", WINDOW_W / 2, WINDOW_H / 2, 1, -1);
    check("640x400, the black border", 20, WINDOW_H / 2, 0, -1);
    check("640x400, back in the middle", WINDOW_W / 2, WINDOW_H / 2, 1, -1);

    plat_shutdown();
    printf(failures ? "pointer_sidebar: %d failed\n" : "pointer_sidebar: all passed\n", failures);
    return failures ? 1 : 0;
}
