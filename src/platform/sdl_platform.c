/* SDL2 implementation of the platform: the VGA screen, input, time and the game's files. */
#include "platform.h"

#include <SDL.h>
#include <ctype.h>
#include <dirent.h>
#include <stdlib.h>
#include <string.h>

#ifdef __EMSCRIPTEN__
#include <emscripten.h>
#endif

#define KEYBUF 32

static struct {
    SDL_Window *window;
    SDL_Renderer *renderer;
    SDL_Texture *texture;
    uint8_t screen[SCREEN_W * SCREEN_H];
    uint32_t palette[256];
    uint32_t pixels[SCREEN_W * SCREEN_H];
    char game_dir[1024];
    int keys[KEYBUF];
    int key_head, key_tail;
    int mouse_x, mouse_y, mouse_buttons;
    int quit;
} P;

int plat_init(const char *game_dir, int scale)
{
    snprintf(P.game_dir, sizeof P.game_dir, "%s", game_dir);
    if (SDL_Init(SDL_INIT_VIDEO | SDL_INIT_TIMER) != 0) {
        fprintf(stderr, "SDL_Init: %s\n", SDL_GetError());
        return -1;
    }
    if (scale < 1)
        scale = 3;
    P.window = SDL_CreateWindow("reCol", SDL_WINDOWPOS_CENTERED, SDL_WINDOWPOS_CENTERED,
                                SCREEN_W * scale, SCREEN_H * scale * 6 / 5, SDL_WINDOW_RESIZABLE);
    if (!P.window) {
        fprintf(stderr, "SDL_CreateWindow: %s\n", SDL_GetError());
        return -1;
    }
    P.renderer = SDL_CreateRenderer(P.window, -1, SDL_RENDERER_PRESENTVSYNC);
    if (!P.renderer)
        P.renderer = SDL_CreateRenderer(P.window, -1, 0);
    if (!P.renderer) {
        fprintf(stderr, "SDL_CreateRenderer: %s\n", SDL_GetError());
        return -1;
    }
    /* Mode 13h has non-square pixels: 320x200 shown at 4:3. */
    SDL_RenderSetLogicalSize(P.renderer, SCREEN_W * 5, SCREEN_H * 6);
    P.texture = SDL_CreateTexture(P.renderer, SDL_PIXELFORMAT_ARGB8888, SDL_TEXTUREACCESS_STREAMING,
                                  SCREEN_W, SCREEN_H);
    SDL_ShowCursor(SDL_DISABLE);
    return 0;
}

int plat_init_files_only(const char *game_dir)
{
    snprintf(P.game_dir, sizeof P.game_dir, "%s", game_dir);
    return 0;
}

void plat_shutdown(void)
{
    if (P.texture)
        SDL_DestroyTexture(P.texture);
    if (P.renderer)
        SDL_DestroyRenderer(P.renderer);
    if (P.window)
        SDL_DestroyWindow(P.window);
    SDL_Quit();
}

uint8_t *plat_screen(void) { return P.screen; }

void plat_set_palette(const uint8_t rgb[768])
{
    for (int i = 0; i < 256; i++)
        P.palette[i] = 0xFF000000u | (uint32_t)rgb[i * 3] << 16 | (uint32_t)rgb[i * 3 + 1] << 8 | rgb[i * 3 + 2];
}

void plat_present(void)
{
    for (int i = 0; i < SCREEN_W * SCREEN_H; i++)
        P.pixels[i] = P.palette[P.screen[i]];
    SDL_UpdateTexture(P.texture, NULL, P.pixels, SCREEN_W * 4);
    SDL_SetRenderDrawColor(P.renderer, 0, 0, 0, 255);
    SDL_RenderClear(P.renderer);
    SDL_RenderCopy(P.renderer, P.texture, NULL, NULL);
    SDL_RenderPresent(P.renderer);
}

static void push_key(int k)
{
    int next = (P.key_tail + 1) % KEYBUF;
    if (next != P.key_head) {
        P.keys[P.key_tail] = k;
        P.key_tail = next;
    }
}

static int translate_key(const SDL_KeyboardEvent *e)
{
    switch (e->keysym.sym) {
    case SDLK_ESCAPE: return KEY_ESCAPE;
    case SDLK_RETURN: case SDLK_KP_ENTER: return KEY_ENTER;
    case SDLK_LEFT: return KEY_LEFT;
    case SDLK_RIGHT: return KEY_RIGHT;
    case SDLK_UP: return KEY_UP;
    case SDLK_DOWN: return KEY_DOWN;
    default:
        if (e->keysym.sym >= 32 && e->keysym.sym < 127)
            return e->keysym.sym;
        return KEY_NONE;
    }
}

void plat_poll(void)
{
    SDL_Event e;
#ifdef __EMSCRIPTEN__
    emscripten_sleep(0); /* ASYNCIFY: let the browser run */
#endif
    while (SDL_PollEvent(&e)) {
        switch (e.type) {
        case SDL_QUIT:
            P.quit = 1;
            push_key(KEY_QUIT);
            break;
        case SDL_KEYDOWN: {
            int k = translate_key(&e.key);
            if (k)
                push_key(k);
            break;
        }
        case SDL_MOUSEMOTION:
        case SDL_MOUSEBUTTONDOWN:
        case SDL_MOUSEBUTTONUP: {
            /* SDL maps window coordinates to the logical size (1600x1200); scale to the screen. */
            int x = e.type == SDL_MOUSEMOTION ? e.motion.x : e.button.x;
            int y = e.type == SDL_MOUSEMOTION ? e.motion.y : e.button.y;
            P.mouse_x = x / 5;
            P.mouse_y = y / 6;
            if (P.mouse_x >= SCREEN_W) P.mouse_x = SCREEN_W - 1;
            if (P.mouse_y >= SCREEN_H) P.mouse_y = SCREEN_H - 1;
            if (P.mouse_x < 0) P.mouse_x = 0;
            if (P.mouse_y < 0) P.mouse_y = 0;
            if (e.type != SDL_MOUSEMOTION) {
                int bit = e.button.button == SDL_BUTTON_LEFT ? 1 : e.button.button == SDL_BUTTON_RIGHT ? 2 : 0;
                if (e.type == SDL_MOUSEBUTTONDOWN)
                    P.mouse_buttons |= bit;
                else
                    P.mouse_buttons &= ~bit;
            }
            break;
        }
        }
    }
}

int plat_key(void)
{
    if (P.key_head == P.key_tail)
        return KEY_NONE;
    int k = P.keys[P.key_head];
    P.key_head = (P.key_head + 1) % KEYBUF;
    return k;
}

void plat_mouse(int *x, int *y, int *buttons)
{
    *x = P.mouse_x;
    *y = P.mouse_y;
    *buttons = P.mouse_buttons;
}

int plat_quit_requested(void) { return P.quit; }

uint32_t plat_ticks(void) { return SDL_GetTicks(); }

void plat_delay(uint32_t ms)
{
    uint32_t end = SDL_GetTicks() + ms;
    do {
        plat_poll();
#ifndef __EMSCRIPTEN__
        SDL_Delay(1);
#endif
    } while ((int32_t)(end - SDL_GetTicks()) > 0 && !P.quit);
}

/* Find name in the game folder ignoring case (DOS names are upper case; hosts differ). */
static int find_game_file(const char *name, char *path, size_t size)
{
    snprintf(path, size, "%s/%s", P.game_dir, name);
    FILE *f = fopen(path, "rb");
    if (f) {
        fclose(f);
        return 1;
    }
    DIR *d = opendir(P.game_dir);
    if (!d)
        return 0;
    struct dirent *de;
    int found = 0;
    while ((de = readdir(d))) {
        const char *a = de->d_name, *b = name;
        while (*a && *b && tolower((unsigned char)*a) == tolower((unsigned char)*b))
            a++, b++;
        if (!*a && !*b) {
            snprintf(path, size, "%s/%s", P.game_dir, de->d_name);
            found = 1;
            break;
        }
    }
    closedir(d);
    return found;
}

FILE *plat_open_game_file(const char *name, const char *mode)
{
    char path[2048];
    if (find_game_file(name, path, sizeof path))
        return fopen(path, mode);
    if (strchr(mode, 'w') || strchr(mode, 'a')) {
        snprintf(path, sizeof path, "%s/%s", P.game_dir, name);
        return fopen(path, mode);
    }
    return NULL;
}

uint8_t *plat_load_game_file(const char *name, size_t *size)
{
    FILE *f = plat_open_game_file(name, "rb");
    if (!f)
        return NULL;
    fseek(f, 0, SEEK_END);
    long n = ftell(f);
    fseek(f, 0, SEEK_SET);
    uint8_t *buf = malloc(n > 0 ? (size_t)n : 1);
    if (buf && fread(buf, 1, (size_t)n, f) != (size_t)n) {
        free(buf);
        buf = NULL;
    }
    fclose(f);
    if (buf && size)
        *size = (size_t)n;
    return buf;
}

static int cmp_names(const void *a, const void *b) { return strcmp((const char *)a, (const char *)b); }

int plat_list_game_files(const char *ext, char (*names)[16], int max)
{
    DIR *d = opendir(P.game_dir);
    if (!d)
        return 0;
    size_t el = strlen(ext);
    int n = 0;
    struct dirent *de;
    while ((de = readdir(d)) && n < max) {
        size_t l = strlen(de->d_name);
        if (l >= 16 || l < el)
            continue;
        char up[16];
        for (size_t i = 0; i <= l; i++)
            up[i] = (char)toupper((unsigned char)de->d_name[i]);
        if (strcmp(up + l - el, ext) == 0)
            memcpy(names[n++], up, l + 1);
    }
    closedir(d);
    qsort(names, (size_t)n, 16, cmp_names);
    return n;
}

int plat_save_screenshot(const char *path)
{
    SDL_Surface *s = SDL_CreateRGBSurfaceWithFormat(0, SCREEN_W, SCREEN_H, 8, SDL_PIXELFORMAT_INDEX8);
    if (!s)
        return -1;
    SDL_Color colors[256];
    for (int i = 0; i < 256; i++) {
        colors[i].r = (uint8_t)(P.palette[i] >> 16);
        colors[i].g = (uint8_t)(P.palette[i] >> 8);
        colors[i].b = (uint8_t)P.palette[i];
        colors[i].a = 255;
    }
    SDL_SetPaletteColors(s->format->palette, colors, 0, 256);
    for (int y = 0; y < SCREEN_H; y++)
        memcpy((uint8_t *)s->pixels + y * s->pitch, P.screen + y * SCREEN_W, SCREEN_W);
    int r = SDL_SaveBMP(s, path);
    SDL_FreeSurface(s);
    return r;
}
