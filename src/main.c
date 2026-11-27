/* reCol: for now an asset viewer, the first piece of the reconstruction to run.
 * It shows the title screen, then every picture and sprite set of the game
 * (left/right or click to page, Escape to quit).
 *
 *   recol [GAME_DIR] [--screenshot N FILE.bmp]
 *
 * GAME_DIR is the folder with VICEROY.EXE (default: $RECOL_GAME, else "game").
 * --screenshot N FILE writes page N to FILE and exits (no window needed with
 * SDL_VIDEODRIVER=offscreen).
 */
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

#include "engine/mads.h"
#include "platform/platform.h"

#define MAX_ASSETS 512

static char g_names[MAX_ASSETS][16];
static int g_count;
static uint8_t g_palette[768];
static Font g_font;

static Surface screen_surface(void)
{
    Surface s = {plat_screen(), SCREEN_W, SCREEN_H, SCREEN_W};
    return s;
}

static void draw_label(Surface *s, const char *text)
{
    static const uint8_t colors[3] = {15, 7, 8};
    int w = font_text_width(&g_font, text, 1);
    surface_fill_rect(s, 0, 0, w + 4, g_font.height + 2, 0);
    surface_draw_text(s, &g_font, text, 2, 1, colors, 1);
}

static void show_title(void)
{
    Surface s = screen_surface();
    Picture pic;
    surface_fill_rect(&s, 0, 0, SCREEN_W, SCREEN_H, 0);
    if (picture_load("OPENMENU.PIK", &pic) == 0) {
        surface_draw_picture(&s, &pic, 0, 0);
        plat_set_palette(pic.has_palette ? pic.palette : g_palette);
        picture_free(&pic);
    } else {
        plat_set_palette(g_palette);
    }
    draw_label(&s, "reCol: arrows or click to view the game's pictures, Esc quits");
}

/* Page 0 is the title screen; pages 1.. are the pictures and sprite sets. */
static void show_page(int page)
{
    Surface s = screen_surface();
    char label[64];
    if (page == 0) {
        show_title();
        return;
    }
    const char *name = g_names[page - 1];
    surface_fill_rect(&s, 0, 0, SCREEN_W, SCREEN_H, 0);
    if (strstr(name, ".PIK")) {
        Picture pic;
        if (picture_load(name, &pic) == 0) {
            surface_draw_picture(&s, &pic, 0, 0);
            plat_set_palette(pic.has_palette ? pic.palette : g_palette);
            snprintf(label, sizeof label, "%s  %dx%d", name, pic.width, pic.height);
            picture_free(&pic);
        } else {
            snprintf(label, sizeof label, "%s: cannot read", name);
        }
    } else {
        SpriteSet set;
        plat_set_palette(g_palette);
        if (spriteset_load(name, &set) == 0) {
            int x = 2, y = g_font.height + 4, row_h = 0, shown = 0;
            surface_fill_rect(&s, 0, 0, SCREEN_W, SCREEN_H, 1); /* dark blue: transparency shows */
            for (int i = 0; i < set.count; i++) {
                SpriteFrame *f = &set.frames[i];
                if (x + f->width > SCREEN_W && x > 2) {
                    x = 2;
                    y += row_h + 2;
                    row_h = 0;
                }
                if (y + f->height > SCREEN_H && shown)
                    break;
                surface_draw_sprite(&s, f, x, y);
                x += f->width + 2;
                if (f->height > row_h)
                    row_h = f->height;
                shown++;
            }
            snprintf(label, sizeof label, "%s  %d of %d frames", name, shown, set.count);
            spriteset_free(&set);
        } else {
            snprintf(label, sizeof label, "%s: cannot read", name);
        }
    }
    draw_label(&s, label);
}

int main(int argc, char **argv)
{
    const char *game = getenv("RECOL_GAME");
    const char *shot_file = NULL;
    int shot_page = -1;
    for (int i = 1; i < argc; i++) {
        if (strcmp(argv[i], "--screenshot") == 0 && i + 2 < argc) {
            shot_page = atoi(argv[++i]);
            shot_file = argv[++i];
        } else {
            game = argv[i];
        }
    }
    if (!game)
        game = "game";

    if (plat_init(game, 3) != 0)
        return 1;
    if (mads_load_palette("VICEROY.PAL", g_palette) != 0 || font_load("FONTTINY.FF", &g_font) != 0) {
        fprintf(stderr, "Colonization's files were not found in '%s' (the folder with VICEROY.EXE).\n", game);
        plat_shutdown();
        return 1;
    }
    g_count = plat_list_game_files(".PIK", g_names, MAX_ASSETS);
    g_count += plat_list_game_files(".SS", g_names + g_count, MAX_ASSETS - g_count);

    int page = shot_page >= 0 ? shot_page : 0;
    if (page > g_count)
        page = g_count;
    show_page(page);
    plat_present();
    if (shot_file) {
        int r = plat_save_screenshot(shot_file);
        font_free(&g_font);
        plat_shutdown();
        return r == 0 ? 0 : 1;
    }

    int last_buttons = 0;
    while (!plat_quit_requested()) {
        int key, mx, my, buttons, turn = 0;
        plat_poll();
        while ((key = plat_key()) != KEY_NONE) {
            if (key == KEY_ESCAPE || key == KEY_QUIT)
                goto done;
            if (key == KEY_RIGHT || key == KEY_DOWN || key == ' ' || key == KEY_ENTER)
                turn = 1;
            if (key == KEY_LEFT || key == KEY_UP)
                turn = -1;
        }
        plat_mouse(&mx, &my, &buttons);
        if ((buttons & 1) && !(last_buttons & 1))
            turn = 1;
        if ((buttons & 2) && !(last_buttons & 2))
            turn = -1;
        last_buttons = buttons;
        if (turn) {
            page = (page + turn + g_count + 1) % (g_count + 1);
            show_page(page);
            plat_present();
        }
        plat_delay(15);
    }
done:
    font_free(&g_font);
    plat_shutdown();
    return 0;
}
