/* pointer_sidebar: the system's mouse pointer over the window (src/platform/sdl_platform.c).
 *
 * A 320x200 screen (the title, the colony, Europe, the reports, the menus) in a wider window is
 * drawn with the sides filled (the screen's dominant colour, by default): the mouse moves freely into those side bars,
 * where the system's pointer shows and the game's own pointer goes (it is held at the picture's
 * edge only with RECOL_SIDES=edges, where the window is all picture). A picture shown with black
 * borders around it (the map screen in a window it doesn't fill) shows the system's pointer over
 * the borders too.
 *
 * When the mouse leaves the window, the game's own pointer goes too (it used to stay at the window's
 * edge beside the system's: two pointers), and comes back when the mouse comes back.
 *
 * The same with the HD layer's frames: the HD frame is still shown, with the HD pixels under the
 * game's pointer put back (not the 8-bit picture enlarged).
 *
 * The game's pointer shown as the system's (normal play, plat_set_system_pointer): one pointer over
 * the picture and its sides, at the picture's scale, hidden everywhere while the game hides it.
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

static void leave_or_enter(int event)
{
    SDL_Event e;
    memset(&e, 0, sizeof e);
    e.type = SDL_WINDOWEVENT;
    e.window.event = (uint8_t)event;
    SDL_PushEvent(&e);
    plat_poll();
}

/* A pixel of the window as last drawn (RECOL_WINDOW_SHOTS keeps it), as 0xRRGGBB. */
static uint32_t window_pixel(int x, int y)
{
    const char *path = "build/tmp_pointer_sidebar.bmp";
    if (plat_save_screenshot(path) != 0)
        return 0xffffffff;
    SDL_Surface *s = SDL_LoadBMP(path);
    remove(path);
    if (!s)
        return 0xffffffff;
    SDL_Surface *rgb = SDL_ConvertSurfaceFormat(s, SDL_PIXELFORMAT_ARGB8888, 0);
    SDL_FreeSurface(s);
    if (!rgb)
        return 0xffffffff;
    uint32_t pixel = ((uint32_t *)((uint8_t *)rgb->pixels + y * rgb->pitch))[x] & 0xffffff;
    SDL_FreeSurface(rgb);
    return pixel;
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
    setenv("RECOL_WINDOW_SHOTS", "1", 1);
    static char window[32];
    snprintf(window, sizeof window, "%dx%d", WINDOW_W, WINDOW_H);
    setenv("RECOL_WINDOW", window, 1);
    if (plat_init(".", 1) != 0)
        return 2;
    uint8_t palette[768];
    for (int i = 0; i < 768; i++)
        palette[i] = (uint8_t)(i & 63);
    plat_set_palette(palette);

    /* a 320x200 screen: fitted at 4:3 in the middle (600 high: 800 wide, from x 240), the sides
     * filled with its dominant colour */
    static uint8_t screen[320 * 200];
    for (int i = 0; i < 320 * 200; i++)
        screen[i] = (uint8_t)(i % 251);
    plat_present_indexed(screen, 320, 200);
    check("320x200, the middle", WINDOW_W / 2, WINDOW_H / 2, 1, 160);
    check("320x200, the left side bar", 20, WINDOW_H / 2, 0, 0);
    check("320x200, the right side bar", WINDOW_W - 20, WINDOW_H / 2, 0, 319);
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

    /* the mouse leaving the window: a pointer drawn at 100,100 (colour 200) over what is under it
     * (colour 7), as the game draws its own into the 320x200 screen */
    static uint8_t under[16 * 16];
    memset(under, 7, sizeof under);
    for (int y = 0; y < 200; y++)
        for (int x = 0; x < 320; x++)
            screen[y * 320 + x] = (uint8_t)((x >= 100 && x < 116 && y >= 100 && y < 116) ? 200
                                            : (x >= 150 && x < 166 && y >= 100 && y < 116) ? 7 : 30);
    plat_set_pointer_cover(100, 100, 16, 16, under, 16);
    move_to(WINDOW_W / 2, WINDOW_H / 2);
    plat_present_indexed(screen, 320, 200);
    /* the 320x200 screen is 800x600 from x 240: game pixel 108,108 is at 510,324; 158,108 at 635,324 */
    uint32_t pointer = window_pixel(511, 325), reference = window_pixel(636, 325);
    leave_or_enter(SDL_WINDOWEVENT_LEAVE);
    plat_present_indexed(screen, 320, 200);
    uint32_t left = window_pixel(511, 325);
    leave_or_enter(SDL_WINDOWEVENT_ENTER);
    plat_present_indexed(screen, 320, 200);
    uint32_t back = window_pixel(511, 325);
    int ok = pointer != reference && left == reference && back == pointer;
    printf("%s the mouse leaving the window: the game's pointer %s, then %s on coming back\n", ok ? "ok  " : "FAIL",
           left == reference ? "gone" : "still shown", back == pointer ? "shown again" : "not shown");
    if (!ok)
        failures++;

    /* the mouse beside the picture, in a side bar: the game's pointer goes as when it leaves the
     * window, and comes back with the mouse */
    move_to(20, WINDOW_H / 2);
    plat_present_indexed(screen, 320, 200);
    uint32_t beside = window_pixel(511, 325);
    move_to(WINDOW_W / 2, WINDOW_H / 2);
    plat_present_indexed(screen, 320, 200);
    uint32_t again = window_pixel(511, 325);
    ok = beside == reference && again == pointer;
    printf("%s the mouse in a side bar: the game's pointer %s, then %s on coming back\n", ok ? "ok  " : "FAIL",
           beside == reference ? "gone" : "still shown", again == pointer ? "shown again" : "not shown");
    if (!ok)
        failures++;

    /* The same with the HD layer's frames (plat_present_hd, 4x): the HD frame has the game's pointer
     * composed in; in a side bar the HD frame is shown with the HD pixels under the pointer put
     * back (plat_set_hd_pointer_cover), not the 8-bit picture enlarged, and the pointer comes back
     * with the mouse. The HD colours differ from the 8-bit ones (as art does), so the two can be
     * told apart: the background 0x336699 (8-bit colour 30), under the pointer 0x22aa44 (8-bit 7),
     * the pointer 0xcc2222 (8-bit 200). */
    enum { N = 4 };
    static uint32_t frame[320 * N * 200 * N], hd_under[16 * N * 16 * N];
    for (int y = 0; y < 200 * N; y++)
        for (int x = 0; x < 320 * N; x++) {
            int gx = x / N, gy = y / N;
            frame[(size_t)y * 320 * N + x] = gx >= 100 && gx < 116 && gy >= 100 && gy < 116 ? 0xffcc2222u
                                           : gx >= 84 && gx < 132 && gy >= 84 && gy < 132 ? 0xff22aa44u : 0xff336699u;
        }
    for (int i = 0; i < 16 * N * 16 * N; i++)
        hd_under[i] = 0xff22aa44u;
    move_to(WINDOW_W / 2, WINDOW_H / 2);
    plat_set_hd_pointer_cover(hd_under, N, 100, 100, 16, 16);
    plat_present_hd(frame, N, screen, 320, 200, 0, 199);
    uint32_t hd_pointer = window_pixel(511, 325), hd_background = window_pixel(636, 325);
    uint32_t hd_around = window_pixel(480, 290);     /* (game 96,96: under-colour beside the pointer) */
    move_to(20, WINDOW_H / 2);
    plat_set_hd_pointer_cover(hd_under, N, 100, 100, 16, 16);
    plat_present_hd(frame, N, screen, 320, 200, 0, 199);
    uint32_t hd_beside = window_pixel(511, 325), hd_beside_background = window_pixel(636, 325);
    /* a frame with nothing new while the mouse stays there: still without the pointer */
    plat_set_hd_pointer_cover(hd_under, N, 100, 100, 16, 16);
    plat_present_hd(frame, N, screen, 320, 200, 0, -1);
    uint32_t hd_still = window_pixel(511, 325);
    move_to(WINDOW_W / 2, WINDOW_H / 2);
    plat_set_hd_pointer_cover(hd_under, N, 100, 100, 16, 16);
    plat_present_hd(frame, N, screen, 320, 200, 0, -1);
    uint32_t hd_again = window_pixel(511, 325);
    ok = hd_pointer == 0xcc2222 && hd_background == 0x336699 && hd_around == 0x22aa44 && hd_beside == 0x22aa44 &&
         hd_beside_background == 0x336699 && hd_still == 0x22aa44 && hd_again == 0xcc2222;
    printf("%s HD, the mouse in a side bar: under the pointer %06x (HD 22aa44; the 8-bit enlarged %06x), "
           "beside it %06x (HD 336699), then %06x with nothing new, %06x on coming back (cc2222)\n",
           ok ? "ok  " : "FAIL", hd_beside, reference, hd_beside_background, hd_still, hd_again);
    if (!ok)
        failures++;

    /* the mouse leaving the window, HD: the same */
    leave_or_enter(SDL_WINDOWEVENT_LEAVE);
    plat_set_hd_pointer_cover(hd_under, N, 100, 100, 16, 16);
    plat_present_hd(frame, N, screen, 320, 200, 0, -1);
    uint32_t hd_left = window_pixel(511, 325);
    leave_or_enter(SDL_WINDOWEVENT_ENTER);
    plat_set_hd_pointer_cover(hd_under, N, 100, 100, 16, 16);
    plat_present_hd(frame, N, screen, 320, 200, 0, -1);
    uint32_t hd_back = window_pixel(511, 325);
    ok = hd_left == 0x22aa44 && hd_back == 0xcc2222;
    printf("%s HD, the mouse leaving the window: under the pointer %06x, then %06x on coming back\n",
           ok ? "ok  " : "FAIL", hd_left, hd_back);
    if (!ok)
        failures++;

    /* without the HD layer's pixels under the pointer (none given): the save-under's colour numbers
     * enlarged stand in, still in the HD frame */
    move_to(20, WINDOW_H / 2);
    plat_set_hd_pointer_cover(NULL, N, 0, 0, 0, 0);
    plat_present_hd(frame, N, screen, 320, 200, 0, -1);
    uint32_t plain_beside = window_pixel(511, 325), plain_background = window_pixel(636, 325);
    move_to(WINDOW_W / 2, WINDOW_H / 2);
    ok = plain_beside == reference && plain_background == 0x336699;
    printf("%s HD without the HD pixels under the pointer: %06x (the 8-bit %06x), beside it %06x\n",
           ok ? "ok  " : "FAIL", plain_beside, reference, plain_background);
    if (!ok)
        failures++;

    /* The game's pointer as the system's (normal play: plat_set_system_pointer): one pointer, the
     * game's shape at the picture's scale, over the picture and beside it alike, hidden everywhere
     * while the game hides it. A 16 x 16 image, its hot spot at 3,5. */
    static uint32_t image[16 * 16], hd_image[64 * 64];
    for (int y = 0; y < 16; y++)
        for (int x = 0; x < 16; x++)
            image[y * 16 + x] = x <= y ? (x == 0 || x == y || y == 15 ? 0xff000000u : 0xffffffffu) : 0;
    for (int y = 0; y < 64; y++)
        for (int x = 0; x < 64; x++)
            hd_image[y * 64 + x] = image[(y / 4) * 16 + x / 4];
    move_to(WINDOW_W / 2, WINDOW_H / 2);
    plat_present_indexed(screen, 320, 200);
    plat_set_system_pointer(image, 1, 3, 5, 1);
    PlatPointerState in, side, hidden, hidden_side, wide, hd;
    plat_system_pointer_state(&in);
    move_to(20, WINDOW_H / 2);
    plat_present_indexed(screen, 320, 200);
    plat_set_system_pointer(image, 1, 3, 5, 1);
    plat_system_pointer_state(&side);
    /* (the 320x200 screen is 800 x 600: 2.5 x 3 the game's pixels) */
    ok = in.active && in.visible && in.width == 40 && in.height == 48 && in.hot_x == 7 && in.hot_y == 15 &&
         side.active && side.visible && side.pixels_hash == in.pixels_hash && side.width == 40 && side.hot_x == 7 &&
         plat_system_pointer_fits();
    printf("%s the system's pointer, the game's: over the picture %s %dx%d hot %d,%d; in the side bar %s %dx%d "
           "(the same pixels: %s)\n", ok ? "ok  " : "FAIL", in.visible ? "shown" : "hidden", in.width, in.height,
           in.hot_x, in.hot_y, side.visible ? "shown" : "hidden", side.width, side.height,
           side.pixels_hash == in.pixels_hash ? "yes" : "no");
    if (!ok)
        failures++;
    /* the game's drawn pointer is not covered beside the picture any more (it draws none) */
    plat_set_pointer_cover(100, 100, 16, 16, under, 16);
    plat_present_indexed(screen, 320, 200);
    uint32_t uncovered = window_pixel(511, 325);
    ok = uncovered == pointer;
    printf("%s the system's pointer: the picture shown as drawn with the mouse beside it (%06x)\n",
           ok ? "ok  " : "FAIL", uncovered);
    if (!ok)
        failures++;
    plat_set_pointer_cover(0, 0, 0, 0, NULL, 16);

    plat_set_system_pointer(image, 1, 3, 5, 0);
    plat_system_pointer_state(&hidden_side);
    move_to(WINDOW_W / 2, WINDOW_H / 2);
    plat_present_indexed(screen, 320, 200);
    plat_set_system_pointer(image, 1, 3, 5, 0);
    plat_system_pointer_state(&hidden);
    int shown_after = SDL_ShowCursor(SDL_QUERY) == SDL_ENABLE;
    ok = !hidden.visible && !hidden_side.visible && !shown_after;
    printf("%s the system's pointer hidden while the game hides its own: beside the picture %s, over it %s\n",
           ok ? "ok  " : "FAIL", hidden_side.visible ? "shown" : "hidden", hidden.visible ? "shown" : "hidden");
    if (!ok)
        failures++;

    /* a picture at the window's scale (1 here: the map mode's), and the HD image (4x) on the
     * 320x200 screen: 16 x 16, then reduced to 40 x 48 */
    plat_present_indexed(map, 640, 400);
    plat_set_system_pointer(image, 1, 3, 5, 1);
    plat_system_pointer_state(&wide);
    plat_present_hd(frame, N, screen, 320, 200, 0, 199);
    plat_set_system_pointer(hd_image, 4, 3, 5, 1);
    plat_system_pointer_state(&hd);
    ok = wide.visible && wide.width == 16 && wide.height == 16 && wide.hot_x == 3 && wide.hot_y == 5 && hd.visible &&
         hd.width == 40 && hd.height == 48 && hd.hot_x == 7 && hd.hot_y == 15 && hd.n == 4 &&
         hd.image_hash != in.image_hash;
    printf("%s the system's pointer at the picture's scale: 640x400 at 1x %dx%d hot %d,%d; HD 4x image on the "
           "320x200 screen %dx%d hot %d,%d\n", ok ? "ok  " : "FAIL", wide.width, wide.height, wide.hot_x, wide.hot_y,
           hd.width, hd.height, hd.hot_x, hd.hot_y);
    if (!ok)
        failures++;

    plat_shutdown();
    printf(failures ? "pointer_sidebar: %d failed\n" : "pointer_sidebar: all passed\n", failures);
    return failures ? 1 : 0;
}
