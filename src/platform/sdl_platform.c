/* SDL2 implementation of the platform: the VGA screen, input, time and the game's files. */
#include "platform.h"

#include <SDL.h>
#include <ctype.h>
#include <dirent.h>
#include <stdlib.h>
#include <string.h>
#include <strings.h>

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
    char custom_dir[1100];   /* custom files, used before the game's own: see plat_open_game_file */
    char freecol_dir[1100];  /* FreeCol's music and sounds (make freecol-assets), between the game's
                                folder and the pack ("" none): docs/ASSETS.md */
    char pack_dir[1100];     /* the free asset pack, used after them ("" none): src/platform/custom.c */
    int keys[KEYBUF];
    int key_head, key_tail;
    int scancodes[KEYBUF];
    int sc_head, sc_tail;
    int mouse_x, mouse_y, mouse_buttons;
    int pointer_hidden;             /* the system's pointer (hidden over the picture) */
    int mouse_outside;              /* the mouse has left the window: the game's pointer isn't shown */
    int quit;
    /* the resizable screen */
    int resizable, scale, forced_width, forced_height;
    SDL_Texture *picture_texture;
    int texture_width, texture_height;
    uint32_t *picture_pixels;
    uint8_t *shown;                 /* the last picture shown (screenshots) */
    int shown_width, shown_height;
    SDL_Rect shown_rect;            /* where, in the renderer's output */
    int edges_extended;             /* its edges were drawn out to the window's sides (a 320x200
                                       screen in a wider window): the window is all picture */
    int stale;                      /* the palette or the window changed since the last one */
    int shown_out_w, shown_out_h;   /* the renderer's output size then */
    int picture_w, picture_h;       /* the size of the picture in shown_rect (game pixels) */
    int window_mouse_x, window_mouse_y;     /* the mouse in the window (screenshots) */
} P;

/* The game's pointer as the system's (plat_set_system_pointer): the image given, and the cursors
 * made of it, kept per shape and size. */
enum { SYSTEM_POINTER_CACHE = 8, SYSTEM_POINTER_IMAGE = 16 * 8 };
#ifdef __EMSCRIPTEN__
enum { SYSTEM_POINTER_LARGEST = 128 };   /* (the browsers' limit for a cursor's image) */
#else
enum { SYSTEM_POINTER_LARGEST = 256 };
#endif
typedef struct {
    SDL_Cursor *cursor;
    uint32_t image_hash, pixels_hash, *pixels;
    int width, height, hot_x, hot_y;
    unsigned used;
} SystemCursor;
static struct {
    int given;          /* the game gives its pointer (plat_set_system_pointer called) */
    int in_use;         /* and the system's shows it (it fits) */
    int visible, n, hot_x, hot_y;
    uint32_t image[SYSTEM_POINTER_IMAGE * SYSTEM_POINTER_IMAGE], image_hash;
    SystemCursor cache[SYSTEM_POINTER_CACHE];
    SystemCursor *current;
    unsigned clock;
} Sys;

/* RECOL_RESIZABLE=0 keeps the 320x200 screen at 4:3, as is the default while the replacements
 * are verified (RECOL_VERIFY: the checks compare the emulated memory only); RECOL_SCREEN=WxH
 * forces a size (and the resizable screen). */
/* RECOL_SIDES: what fills the window beside a 320x200 screen: "colour" (the default: the screen's
 * dominant colour, the same on both sides), "blur" (the screen itself, blurred and darkened),
 * "edges" (its edges carried outwards) or "black". */
enum { SIDES_COLOUR, SIDES_BLUR, SIDES_EDGES, SIDES_BLACK };
static int sides_style = SIDES_COLOUR;

/* What the window shows the picture from: the 8-bit picture's texture (scale 1) or the HD layer's
 * (src/game/hd.c: `scale` texture pixels per game pixel), and its pixels (0xAARRGGBB, rows of
 * width * scale) for the blurred sides. */
static struct {
    SDL_Texture *texture;
    int scale;
    const uint32_t *pixels;
} Source;

/* The HD layer's frames (plat_present_hd). */
static struct {
    SDL_Texture *texture;
    int texture_w, texture_h;
    const uint32_t *rgba;       /* the last frame (the HD layer's own buffer) */
    int n, width, height;
    uint8_t *shown;             /* the 8-bit frame it stands for (screenshots) */
    size_t shown_size;
    int last;                   /* the last frame shown was an HD one */
    /* the HD pixels under the game's pointer (plat_set_hd_pointer_cover), and what the texture has
     * over the frame: the pointer taken out while the mouse is outside the 320x200 picture */
    const uint32_t *cover_rgba;
    int cover_n, cover_x, cover_y, cover_w, cover_h;
    uint32_t patch[16 * 8 * 16 * 8], patch_shown[16 * 8 * 16 * 8];
    SDL_Rect patched;           /* (game pixels; w 0: none) */
    int picture;                /* a picture of its own shown (plat_present_hd_picture): no pointer in it */
} Hd;

static void read_screen_settings(void)
{
    const char *sides = getenv("RECOL_SIDES");
    if (sides)
        sides_style = !strcmp(sides, "edges") ? SIDES_EDGES : !strcmp(sides, "black") ? SIDES_BLACK
                    : !strcmp(sides, "blur") ? SIDES_BLUR : SIDES_COLOUR;
    const char *resizable = getenv("RECOL_RESIZABLE"), *screen = getenv("RECOL_SCREEN");
    P.resizable = resizable ? atoi(resizable) != 0 : getenv("RECOL_VERIFY") == NULL;
    if (screen && sscanf(screen, "%dx%d", &P.forced_width, &P.forced_height) == 2 && !(resizable && !P.resizable)) {
        P.resizable = 1;
        if (P.forced_width < SCREEN_W) P.forced_width = SCREEN_W;
        if (P.forced_height < SCREEN_H) P.forced_height = SCREEN_H;
    } else {
        P.forced_width = P.forced_height = 0;
    }
}

int plat_resizable(void) { return P.resizable; }

enum { MAXIMUM_SCREEN_WIDTH = 2048, MAXIMUM_SCREEN_HEIGHT = 1536 };

void plat_screen_size(int *width, int *height)
{
    if (P.forced_width) {
        *width = P.forced_width;
        *height = P.forced_height;
        return;
    }
    int w = SCREEN_W * P.scale, h = SCREEN_H * P.scale;
    if (P.renderer)
        SDL_GetRendererOutputSize(P.renderer, &w, &h);
    w /= P.scale;
    h /= P.scale;
    *width = w < SCREEN_W ? SCREEN_W : w > MAXIMUM_SCREEN_WIDTH ? MAXIMUM_SCREEN_WIDTH : w;
    *height = h < SCREEN_H ? SCREEN_H : h > MAXIMUM_SCREEN_HEIGHT ? MAXIMUM_SCREEN_HEIGHT : h;
}

void plat_set_screen_size(int width, int height)
{
    if (!P.resizable)
        return;
    if (P.forced_width) {
        P.forced_width = width < SCREEN_W ? SCREEN_W : width;
        P.forced_height = height < SCREEN_H ? SCREEN_H : height;
    }
    if (P.window)
        SDL_SetWindowSize(P.window, width * P.scale, height * P.scale);
}

void plat_present_indexed(const uint8_t *pixels, int width, int height)
{
    plat_present_indexed_rows(pixels, width, height, 0, height - 1);
}

/* A 320x200 screen fitted in a window of another shape: its background carries on to the window's
 * edges instead of black bars. The strip of the picture at each edge is repeated outwards,
 * mirrored and plain in turn, so wood, parchment, borders and landscapes continue without a seam.
 * Only one side pair has room: the fit fills the window's width or its height. */
enum { EDGE_STRIP = 16 };   /* the picture's pixels repeated at each edge */

/* The mouse pointer drawn into the picture (plat_set_pointer_cover), and a copy of the picture
 * with what is under it put back, used for the edges while the pointer is near one. */
static struct {
    int x, y, w, h, stride;
    const uint8_t *under;
    SDL_Texture *texture;
    uint32_t *pixels;
    int width, height;
} cover;

void plat_set_pointer_cover(int x, int y, int w, int h, const uint8_t *under, int stride)
{
    cover.x = x;
    cover.y = y;
    cover.w = under ? w : 0;
    cover.h = under ? h : 0;
    cover.under = under;
    cover.stride = stride;
}

/* The texture the edges are taken from: the picture's own, or (with the pointer inside an edge
 * strip) the picture with the pointer taken out. */
static SDL_Texture *edge_source(int width, int height)
{
    if (Source.scale != 1)
        return Source.texture;
    if (cover.w <= 0 || cover.h <= 0 || !P.picture_pixels)
        return P.picture_texture;
    int near_edge = cover.x < EDGE_STRIP || cover.y < EDGE_STRIP || cover.x + cover.w > width - EDGE_STRIP ||
                    cover.y + cover.h > height - EDGE_STRIP;
    if (!near_edge)
        return P.picture_texture;
    if (!cover.texture || cover.width != width || cover.height != height) {
        if (cover.texture)
            SDL_DestroyTexture(cover.texture);
        free(cover.pixels);
        cover.texture = SDL_CreateTexture(P.renderer, SDL_PIXELFORMAT_ARGB8888, SDL_TEXTUREACCESS_STREAMING,
                                          width, height);
        cover.pixels = malloc((size_t)width * (size_t)height * 4);
        cover.width = width;
        cover.height = height;
        if (!cover.texture || !cover.pixels)
            return P.picture_texture;
    }
    memcpy(cover.pixels, P.picture_pixels, (size_t)width * (size_t)height * 4);
    for (int row = 0; row < cover.h; row++) {
        int y = cover.y + row;
        if (y < 0 || y >= height)
            continue;
        for (int column = 0; column < cover.w; column++) {
            int x = cover.x + column;
            if (x >= 0 && x < width)
                cover.pixels[(size_t)y * width + x] = P.palette[cover.under[row * cover.stride + column]];
        }
    }
    SDL_UpdateTexture(cover.texture, NULL, cover.pixels, width * 4);
    return cover.texture;
}

static void extend_picture_edges(SDL_Rect fitted, int out_w, int out_h, int width, int height)
{
    SDL_Texture *source = edge_source(width, height);
    if (fitted.x > 0) {
        double step = (double)EDGE_STRIP * fitted.w / width;
        for (int k = 0; fitted.x - k * step > 0; k++) {
            SDL_RendererFlip flip = k % 2 == 0 ? SDL_FLIP_HORIZONTAL : SDL_FLIP_NONE;
            int near = (int)(k * step + 0.5), far = (int)((k + 1) * step + 0.5);
            int n = Source.scale;
            SDL_Rect left_source = {0, 0, EDGE_STRIP * n, height * n};
            SDL_Rect right_source = {(width - EDGE_STRIP) * n, 0, EDGE_STRIP * n, height * n};
            SDL_Rect left = {fitted.x - far, fitted.y, far - near, fitted.h};
            SDL_Rect right = {fitted.x + fitted.w + near, fitted.y, far - near, fitted.h};
            SDL_RenderCopyEx(P.renderer, source, &left_source, &left, 0, NULL, flip);
            if (right.x < out_w)
                SDL_RenderCopyEx(P.renderer, source, &right_source, &right, 0, NULL, flip);
        }
    }
    if (fitted.y > 0) {
        double step = (double)EDGE_STRIP * fitted.h / height;
        for (int k = 0; fitted.y - k * step > 0; k++) {
            SDL_RendererFlip flip = k % 2 == 0 ? SDL_FLIP_VERTICAL : SDL_FLIP_NONE;
            int near = (int)(k * step + 0.5), far = (int)((k + 1) * step + 0.5);
            int n = Source.scale;
            SDL_Rect top_source = {0, 0, width * n, EDGE_STRIP * n};
            SDL_Rect bottom_source = {0, (height - EDGE_STRIP) * n, width * n, EDGE_STRIP * n};
            SDL_Rect top = {fitted.x, fitted.y - far, fitted.w, far - near};
            SDL_Rect bottom = {fitted.x, fitted.y + fitted.h + near, fitted.w, far - near};
            SDL_RenderCopyEx(P.renderer, source, &top_source, &top, 0, NULL, flip);
            if (bottom.y < out_h)
                SDL_RenderCopyEx(P.renderer, source, &bottom_source, &bottom, 0, NULL, flip);
        }
    }
}

/* ---- beside a 320x200 screen ----
 * The window beside the screen is filled, in order of preference, with the side art made for that
 * screen (custom/sidebar/NAME.png, NAME the full-screen picture the game loaded last: drawn to
 * cover the window, the screen over its middle), else with the screen's dominant colour, the same
 * on both sides (RECOL_SIDES=colour, the default), the screen itself blurred and darkened (blur),
 * its edges carried outwards (edges) or black (black). */
enum { BLUR_W = 24, BLUR_H = 18, BLUR_PASSES = 2, BLUR_DARKEN = 64 };

static struct {
    SDL_Texture *blur;
    uint32_t blurred[BLUR_W * BLUR_H];
    char screen_name[64];
    char art_name[64];          /* the screen name the art below was looked for (found or not) */
    SDL_Texture *art;
    int art_w, art_h;
} Sides;

void plat_set_screen_name(const char *name)
{
    snprintf(Sides.screen_name, sizeof Sides.screen_name, "%s", name ? name : "");
    if (getenv("RECOL_SCREEN_NAMES"))   /* (for making side art: which name each screen has) */
        fprintf(stderr, "recol: screen %s\n", Sides.screen_name);
}

/* The side art for the screen shown, loaded the first time it is asked for. */
static SDL_Texture *side_art(void)
{
    if (!Sides.screen_name[0])
        return NULL;
    if (strcmp(Sides.art_name, Sides.screen_name) != 0) {
        snprintf(Sides.art_name, sizeof Sides.art_name, "%s", Sides.screen_name);
        if (Sides.art)
            SDL_DestroyTexture(Sides.art);
        Sides.art = NULL;
        char name[96];
        snprintf(name, sizeof name, "sidebar/%s.png", Sides.screen_name);
        int w, h;
        uint8_t *rgba = plat_load_custom_rgba(name, &w, &h);
        if (rgba) {
            SDL_SetHint(SDL_HINT_RENDER_SCALE_QUALITY, "linear");
            Sides.art = SDL_CreateTexture(P.renderer, SDL_PIXELFORMAT_ABGR8888, SDL_TEXTUREACCESS_STATIC, w, h);
            SDL_SetHint(SDL_HINT_RENDER_SCALE_QUALITY, "nearest");
            if (Sides.art)
                SDL_UpdateTexture(Sides.art, NULL, rgba, w * 4);
            Sides.art_w = w;
            Sides.art_h = h;
            free(rgba);
        }
    }
    return Sides.art;
}

/* Where a texture of the given shape covers the whole window (centred, the overflow cut off). */
static SDL_Rect cover_rect(int w, int h, int out_w, int out_h)
{
    double scale = (double)out_w / w > (double)out_h / h ? (double)out_w / w : (double)out_h / h;
    SDL_Rect r = {0, 0, (int)(w * scale + 0.999), (int)(h * scale + 0.999)};
    r.x = (out_w - r.w) / 2;
    r.y = (out_h - r.h) / 2;
    return r;
}

/* The screen reduced to BLUR_W x BLUR_H (each cell the average of its pixels; the picture's 320x200
 * is shown at 4:3, as the cells are), blurred, then stretched smoothly over the window and darkened:
 * whatever is at the screen's edges, the sides carry its colours on, with no seams. */
static void draw_blurred_sides(int out_w, int out_h, int width, int height)
{
    if (!Sides.blur) {
        SDL_SetHint(SDL_HINT_RENDER_SCALE_QUALITY, "linear");
        Sides.blur = SDL_CreateTexture(P.renderer, SDL_PIXELFORMAT_ARGB8888, SDL_TEXTUREACCESS_STREAMING, BLUR_W,
                                       BLUR_H);
        SDL_SetHint(SDL_HINT_RENDER_SCALE_QUALITY, "nearest");
        if (!Sides.blur)
            return;
    }
    static uint32_t sums[BLUR_W * BLUR_H][3];
    for (int cy = 0; cy < BLUR_H; cy++)
        for (int cx = 0; cx < BLUR_W; cx++) {
            /* (an HD picture: one of its pixels per game pixel) */
            int x0 = cx * width / BLUR_W, x1 = (cx + 1) * width / BLUR_W;
            int y0 = cy * height / BLUR_H, y1 = (cy + 1) * height / BLUR_H;
            uint32_t r = 0, g = 0, b = 0, n = 0;
            int k = Source.scale;
            for (int y = y0; y < y1; y++)
                for (int x = x0; x < x1; x++) {
                    uint32_t c = Source.pixels[((size_t)y * k + k / 2) * width * k + (size_t)x * k + k / 2];
                    r += (c >> 16) & 0xff, g += (c >> 8) & 0xff, b += c & 0xff, n++;
                }
            if (!n)
                n = 1;
            sums[cy * BLUR_W + cx][0] = r / n, sums[cy * BLUR_W + cx][1] = g / n, sums[cy * BLUR_W + cx][2] = b / n;
        }
    for (int pass = 0; pass < BLUR_PASSES; pass++) {
        static uint32_t next[BLUR_W * BLUR_H][3];
        for (int cy = 0; cy < BLUR_H; cy++)
            for (int cx = 0; cx < BLUR_W; cx++) {
                uint32_t total[3] = {0, 0, 0}, n = 0;
                for (int dy = -1; dy <= 1; dy++)
                    for (int dx = -1; dx <= 1; dx++) {
                        int x = cx + dx, y = cy + dy;
                        if (x < 0 || y < 0 || x >= BLUR_W || y >= BLUR_H)
                            continue;
                        for (int k = 0; k < 3; k++)
                            total[k] += sums[y * BLUR_W + x][k];
                        n++;
                    }
                for (int k = 0; k < 3; k++)
                    next[cy * BLUR_W + cx][k] = total[k] / n;
            }
        memcpy(sums, next, sizeof sums);
    }
    for (int i = 0; i < BLUR_W * BLUR_H; i++)
        Sides.blurred[i] = 0xff000000u | sums[i][0] << 16 | sums[i][1] << 8 | sums[i][2];
    SDL_UpdateTexture(Sides.blur, NULL, Sides.blurred, BLUR_W * 4);
    SDL_Rect r = cover_rect(BLUR_W, BLUR_H, out_w, out_h);
    SDL_RenderCopy(P.renderer, Sides.blur, NULL, &r);
    SDL_SetRenderDrawBlendMode(P.renderer, SDL_BLENDMODE_BLEND);
    SDL_SetRenderDrawColor(P.renderer, 0, 0, 0, BLUR_DARKEN);
    SDL_RenderFillRect(P.renderer, NULL);
    SDL_SetRenderDrawBlendMode(P.renderer, SDL_BLENDMODE_NONE);
}

/* The screen's dominant colour: the commonest of its colours (each channel to 5 bits), as the
 * average of the screen's pixels of that colour, over the whole window (the picture goes on top). */
static void draw_dominant_sides(int width, int height)
{
    static uint16_t count[1 << 15];
    memset(count, 0, sizeof count);
    int k = Source.scale, best = 0;
    for (int y = 0; y < height; y++)
        for (int x = 0; x < width; x++) {
            uint32_t c = Source.pixels[((size_t)y * k + k / 2) * width * k + (size_t)x * k + k / 2];
            int key = (int)((c >> 9) & 0x7c00) | (int)((c >> 6) & 0x3e0) | (int)((c >> 3) & 0x1f);
            if (count[key] < 0xffff && ++count[key] > count[best])
                best = key;
        }
    uint32_t r = 0, g = 0, b = 0, n = 0;
    for (int y = 0; y < height; y++)
        for (int x = 0; x < width; x++) {
            uint32_t c = Source.pixels[((size_t)y * k + k / 2) * width * k + (size_t)x * k + k / 2];
            int key = (int)((c >> 9) & 0x7c00) | (int)((c >> 6) & 0x3e0) | (int)((c >> 3) & 0x1f);
            if (key == best)
                r += (c >> 16) & 0xff, g += (c >> 8) & 0xff, b += c & 0xff, n++;
        }
    if (!n)
        n = 1;
    SDL_SetRenderDrawColor(P.renderer, (uint8_t)(r / n), (uint8_t)(g / n), (uint8_t)(b / n), 255);
    SDL_RenderClear(P.renderer);
}

static void draw_sides(SDL_Rect fitted, int out_w, int out_h, int width, int height)
{
    SDL_Texture *art = side_art();
    if (art) {
        SDL_Rect r = cover_rect(Sides.art_w, Sides.art_h, out_w, out_h);
        SDL_RenderCopy(P.renderer, art, NULL, &r);
    } else if (sides_style == SIDES_COLOUR) {
        draw_dominant_sides(width, height);
    } else if (sides_style == SIDES_BLUR) {
        draw_blurred_sides(out_w, out_h, width, height);
    } else if (sides_style == SIDES_EDGES) {
        extend_picture_edges(fitted, out_w, out_h, width, height);
    }
}

/* RECOL_WINDOW_SHOTS=1: the script's screenshots are of the whole window as drawn (the sides too),
 * not of the game's picture. */
static struct {
    uint32_t *pixels;
    int w, h;
} WindowShot;

static void keep_window_shot(int out_w, int out_h)
{
    static int wanted = -1;
    if (wanted < 0)
        wanted = getenv("RECOL_WINDOW_SHOTS") != NULL;
    if (!wanted)
        return;
    if (WindowShot.w != out_w || WindowShot.h != out_h) {
        free(WindowShot.pixels);
        WindowShot.pixels = malloc((size_t)out_w * (size_t)out_h * 4);
        WindowShot.w = out_w;
        WindowShot.h = out_h;
    }
    if (WindowShot.pixels)
        SDL_RenderReadPixels(P.renderer, NULL, SDL_PIXELFORMAT_ARGB8888, WindowShot.pixels, out_w * 4);
}

static void show_picture(int width, int height, int out_w, int out_h);

void plat_present_indexed_rows(const uint8_t *pixels, int width, int height, int top, int bottom)
{
    size_t size = (size_t)width * (size_t)height;
    if (Hd.last)
        P.stale = 1;    /* (after HD frames: the 8-bit picture shown whole) */
    Hd.last = 0;
    /* The mouse outside the window: the game's own pointer, drawn into the 320x200 picture, is
     * shown without it (what is under it, plat_set_pointer_cover), so there aren't two pointers,
     * the system's outside and the game's left at the window's edge. (In the map mode the game's
     * pointer isn't drawn then: wide_draw_pointer.) */
    static uint8_t without_pointer[SCREEN_W * SCREEN_H];
    if (P.mouse_outside && !Sys.in_use && cover.under && cover.w > 0 && cover.h > 0 && width == SCREEN_W &&
        height == SCREEN_H) {
        memcpy(without_pointer, pixels, sizeof without_pointer);
        for (int row = 0; row < cover.h; row++)
            for (int column = 0; column < cover.w; column++) {
                int x = cover.x + column, y = cover.y + row;
                if (x >= 0 && y >= 0 && x < width && y < height)
                    without_pointer[(size_t)y * width + x] = cover.under[row * cover.stride + column];
            }
        pixels = without_pointer;
        top = 0;
        bottom = height - 1;
    }
    if (!P.picture_texture || width != P.texture_width || height != P.texture_height) {
        if (P.picture_texture)
            SDL_DestroyTexture(P.picture_texture);
        P.picture_texture = SDL_CreateTexture(P.renderer, SDL_PIXELFORMAT_ARGB8888, SDL_TEXTUREACCESS_STREAMING,
                                              width, height);
        free(P.picture_pixels);
        free(P.shown);
        P.picture_pixels = malloc(size * 4);
        P.shown = malloc(size);
        P.texture_width = width;
        P.texture_height = height;
        P.stale = 1;
        if (!P.picture_texture || !P.picture_pixels || !P.shown)
            return;
    }
    int out_w, out_h;
    SDL_GetRendererOutputSize(P.renderer, &out_w, &out_h);
    uint64_t profile = plat_profile_start();
    /* Only the pixels that differ from the picture shown last are converted and uploaded
     * (converting and uploading a large picture takes a while): in each changed row, from its first
     * changed pixel to its last; the changed rows near each other make one rectangle, uploaded on
     * its own (a moving unit and the status panel are two small ones, not the band of rows between
     * them). The same picture on the same window is not shown again. After a change of size,
     * palette or window, all of it. */
    enum { MAX_CHANGES = 32, ROWS_APART = 16 };
    SDL_Rect changes[MAX_CHANGES];
    int change_count = 0;
    if (P.stale || width != P.shown_width || height != P.shown_height || out_w != P.shown_out_w ||
        out_h != P.shown_out_h) {
        memcpy(P.shown, pixels, size);
        for (size_t i = 0; i < size; i++)
            P.picture_pixels[i] = P.palette[pixels[i]];
        changes[change_count++] = (SDL_Rect){0, 0, width, height};
    } else {
        if (top < 0)
            top = 0;
        if (bottom > height - 1)
            bottom = height - 1;
        for (int row = top; row <= bottom; row++) {
            size_t at = (size_t)row * (size_t)width;
            const uint8_t *from = pixels + at;
            uint8_t *shown = P.shown + at;
            if (memcmp(shown, from, (size_t)width) == 0)
                continue;
            int left = 0, right = width - 1;
            while (shown[left] == from[left])
                left++;
            while (shown[right] == from[right])
                right--;
            memcpy(shown + left, from + left, (size_t)(right - left + 1));
            uint32_t *to = P.picture_pixels + at;
            for (int i = left; i <= right; i++)
                to[i] = P.palette[from[i]];
            SDL_Rect *last = change_count ? &changes[change_count - 1] : NULL;
            if (!last || (row - (last->y + last->h - 1) > ROWS_APART && change_count < MAX_CHANGES)) {
                changes[change_count++] = (SDL_Rect){left, row, right - left + 1, 1};
                continue;
            }
            int last_right = last->x + last->w - 1;
            if (left < last->x)
                last->x = left;
            last->w = (right > last_right ? right : last_right) - last->x + 1;
            last->h = row - last->y + 1;
        }
    }
    if (!change_count) {
        plat_profile_stop("present: unchanged", profile);
        return;
    }
    P.stale = 0;
    P.shown_out_w = out_w;
    P.shown_out_h = out_h;
    P.shown_width = width;
    P.shown_height = height;
    plat_profile_stop("present: convert", profile);
    profile = plat_profile_start();
    for (int i = 0; i < change_count; i++)
        SDL_UpdateTexture(P.picture_texture, &changes[i],
                          P.picture_pixels + (size_t)changes[i].y * width + changes[i].x, width * 4);
    plat_profile_stop("present: upload", profile);
    Source.texture = P.picture_texture;
    Source.scale = 1;
    Source.pixels = P.picture_pixels;
    show_picture(width, height, out_w, out_h);
}

/* The picture (Source) drawn in the window: a 320x200 one fitted at 4:3 with the sides filled,
 * another centred at the scale. */
static void show_picture(int width, int height, int out_w, int out_h)
{
    uint64_t profile = plat_profile_start();
    /* A picture smaller than the screen (the 320x200 screens: the title, the menus, a colony,
     * Europe, the reports) fills the window's height or width at mode 13h's 4:3, so it is not a
     * small box in a large window. */
    int screen_w, screen_h;
    plat_screen_size(&screen_w, &screen_h);
    if (P.resizable && !P.forced_width && width == SCREEN_W && height == SCREEN_H &&
        (screen_w > width || screen_h > height)) {
        int shape_h = height * 6 / 5;   /* 320x240 */
        double fit = (double)out_w / width < (double)out_h / shape_h ? (double)out_w / width : (double)out_h / shape_h;
        SDL_Rect fitted = {0, 0, (int)(width * fit), (int)(shape_h * fit)};
        fitted.x = (out_w - fitted.w) / 2;
        fitted.y = (out_h - fitted.h) / 2;
        P.shown_rect = fitted;
        P.picture_w = width;
        P.picture_h = height;
        /* only edges drawn out to the sides make the window all picture (the pointer held at its
         * edge); beside blurred, black or drawn sides the system's pointer shows outside it */
        P.edges_extended = sides_style == SIDES_EDGES && !side_art();
        SDL_SetRenderDrawColor(P.renderer, 0, 0, 0, 255);
        SDL_RenderClear(P.renderer);
        draw_sides(fitted, out_w, out_h, width, height);
        SDL_RenderCopy(P.renderer, Source.texture, NULL, &fitted);
        plat_profile_stop("present: draw (320x200)", profile);
        profile = plat_profile_start();
        keep_window_shot(out_w, out_h);
        SDL_RenderPresent(P.renderer);
        plat_profile_stop("present: swap", profile);
        return;
    }
    /* the scale, or less when the picture would not fit */
    int scale = P.scale;
    while (scale > 1 && (width * scale > out_w || height * scale > out_h))
        scale--;
    SDL_Rect rect = {(out_w - width * scale) / 2, (out_h - height * scale) / 2, width * scale, height * scale};
    if (rect.w > out_w || rect.h > out_h) {     /* larger than the window even at 1: fitted */
        double fit = (double)out_w / width < (double)out_h / height ? (double)out_w / width : (double)out_h / height;
        rect.w = (int)(width * fit);
        rect.h = (int)(height * fit);
        rect.x = (out_w - rect.w) / 2;
        rect.y = (out_h - rect.h) / 2;
    }
    P.shown_rect = rect;
    P.picture_w = width;
    P.picture_h = height;
    P.edges_extended = 0;
    /* black around it: only the borders are filled (clearing all of a large window first doubles
     * what is drawn) */
    SDL_SetRenderDrawColor(P.renderer, 0, 0, 0, 255);
    SDL_Rect borders[4] = {{0, 0, out_w, rect.y},
                           {0, rect.y + rect.h, out_w, out_h - rect.y - rect.h},
                           {0, rect.y, rect.x, rect.h},
                           {rect.x + rect.w, rect.y, out_w - rect.x - rect.w, rect.h}};
    for (int i = 0; i < 4; i++)
        if (borders[i].w > 0 && borders[i].h > 0)
            SDL_RenderFillRect(P.renderer, &borders[i]);
    SDL_RenderCopy(P.renderer, Source.texture, NULL, &rect);
    plat_profile_stop("present: draw", profile);
    profile = plat_profile_start();
    keep_window_shot(out_w, out_h);
    SDL_RenderPresent(P.renderer);
    plat_profile_stop("present: swap", profile);
}

/* ---- the HD layer's frames ---- */

void plat_set_hd_pointer_cover(const uint32_t *rgba, int n, int x, int y, int w, int h)
{
    Hd.cover_rgba = rgba && w > 0 && h > 0 ? rgba : NULL;
    Hd.cover_n = n;
    Hd.cover_x = x;
    Hd.cover_y = y;
    Hd.cover_w = w;
    Hd.cover_h = h;
}

/* ---- the game's pointer as the system's ---- */

static uint32_t hash_words(const uint32_t *words, size_t n, uint32_t hash)
{
    for (size_t i = 0; i < n; i++)
        hash = (hash ^ words[i]) * 16777619u;
    return hash;
}

/* The size of the 16 x 16 pointer in the system's pixels: as the picture's pixels are shown. */
static void system_pointer_size(int *width, int *height)
{
    int window_w, window_h, out_w, out_h;
    SDL_GetWindowSize(P.window, &window_w, &window_h);
    SDL_GetRendererOutputSize(P.renderer, &out_w, &out_h);
    double kx = out_w > 0 ? (double)window_w / out_w : 1, ky = out_h > 0 ? (double)window_h / out_h : 1, sx, sy;
    if (P.resizable && P.picture_w > 0 && P.picture_h > 0 && P.shown_rect.w > 0) {
        sx = (double)P.shown_rect.w / P.picture_w;
        sy = (double)P.shown_rect.h / P.picture_h;
    } else {    /* (the 320x200 screen at 4:3: SDL_RenderSetLogicalSize's 1600x1200) */
        double fx = (double)out_w / (SCREEN_W * 5), fy = (double)out_h / (SCREEN_H * 6), fit = fx < fy ? fx : fy;
        sx = 5 * fit;
        sy = 6 * fit;
    }
    *width = (int)(16 * sx * kx + 0.5);
    *height = (int)(16 * sy * ky + 0.5);
    if (*width < 1)
        *width = 1;
    if (*height < 1)
        *height = 1;
}

int plat_system_pointer_fits(void)
{
    if (!P.window || !P.renderer)
        return 0;
    int width, height;
    system_pointer_size(&width, &height);
    return width <= SYSTEM_POINTER_LARGEST && height <= SYSTEM_POINTER_LARGEST;
}

/* The image (16 n square) at width x height: each pixel the average of the image's pixels it
 * covers (their colours weighted by their alpha), so it is as sharp as the picture enlarged and as
 * smooth as the art reduced. */
static void system_pointer_scale(uint32_t *out, int width, int height)
{
    int size = 16 * Sys.n;
    for (int y = 0; y < height; y++) {
        int y0 = y * size / height, y1 = (y + 1) * size / height;
        if (y1 <= y0)
            y1 = y0 + 1;
        for (int x = 0; x < width; x++) {
            int x0 = x * size / width, x1 = (x + 1) * size / width;
            if (x1 <= x0)
                x1 = x0 + 1;
            uint32_t a = 0, r = 0, g = 0, b = 0, count = 0;
            for (int j = y0; j < y1; j++)
                for (int i = x0; i < x1; i++) {
                    uint32_t c = Sys.image[j * size + i], alpha = c >> 24;
                    a += alpha;
                    r += (c >> 16 & 255) * alpha;
                    g += (c >> 8 & 255) * alpha;
                    b += (c & 255) * alpha;
                    count++;
                }
            out[y * width + x] = a == 0 ? 0
                                        : (a + count / 2) / count << 24 | (r + a / 2) / a << 16 |
                                              (g + a / 2) / a << 8 | (b + a / 2) / a;
        }
    }
}

/* The cursor for the image as given at width x height (made, or found made). */
static SystemCursor *system_cursor(int width, int height, int hot_x, int hot_y)
{
    SystemCursor *slot = NULL;
    for (int i = 0; i < SYSTEM_POINTER_CACHE; i++) {
        SystemCursor *c = &Sys.cache[i];
        if (c->pixels && c->image_hash == Sys.image_hash && c->width == width && c->height == height &&
            c->hot_x == hot_x && c->hot_y == hot_y) {
            c->used = ++Sys.clock;
            return c;
        }
        /* (the slot for a new one: a free one, else the one used longest ago, never the one shown) */
        if (c != Sys.current && (!slot || (slot->pixels && (!c->pixels || c->used < slot->used))))
            slot = c;
    }
    uint32_t *pixels = malloc((size_t)width * height * 4);
    if (!pixels)
        return NULL;
    system_pointer_scale(pixels, width, height);
    SDL_Surface *surface = SDL_CreateRGBSurfaceWithFormatFrom(pixels, width, height, 32, width * 4,
                                                              SDL_PIXELFORMAT_ARGB8888);
    /* (none where the system has no cursors, as SDL's offscreen driver for the tests: what it would
     * show is kept all the same) */
    SDL_Cursor *cursor = surface ? SDL_CreateColorCursor(surface, hot_x, hot_y) : NULL;
    if (surface)
        SDL_FreeSurface(surface);
    if (slot->cursor)
        SDL_FreeCursor(slot->cursor);
    free(slot->pixels);
    *slot = (SystemCursor){cursor, Sys.image_hash, hash_words(pixels, (size_t)width * height, 2166136261u), pixels,
                           width, height, hot_x, hot_y, ++Sys.clock};
    return slot;
}

/* The system's pointer made to show the game's as given, at the window's scale now. */
static void system_pointer_update(void)
{
    if (!Sys.given || !P.window)
        return;
    int width, height;
    system_pointer_size(&width, &height);
    SystemCursor *c = NULL;
    if (width <= SYSTEM_POINTER_LARGEST && height <= SYSTEM_POINTER_LARGEST) {
        int hot_x = Sys.hot_x * width / 16, hot_y = Sys.hot_y * height / 16;
        c = system_cursor(width, height, hot_x < width ? hot_x : width - 1, hot_y < height ? hot_y : height - 1);
    }
    if (!c) {   /* (too large, or none made: the game's drawn pointer, the system's beside the picture) */
        if (Sys.in_use) {
            Sys.in_use = 0;
            Sys.current = NULL;
            SDL_SetCursor(SDL_GetDefaultCursor());
            SDL_ShowCursor(P.pointer_hidden ? SDL_DISABLE : SDL_ENABLE);
        }
        return;
    }
    Sys.in_use = 1;
    if (c != Sys.current) {
        Sys.current = c;
        if (c->cursor)
            SDL_SetCursor(c->cursor);
    }
    int shown = SDL_ShowCursor(SDL_QUERY) == SDL_ENABLE;
    if (shown != Sys.visible)
        SDL_ShowCursor(Sys.visible ? SDL_ENABLE : SDL_DISABLE);
}

void plat_set_system_pointer(const uint32_t *argb, int n, int hot_x, int hot_y, int visible)
{
    if (n < 1 || n > 8)
        return;
    int size = 16 * n;
    uint32_t hash = hash_words(argb, (size_t)size * size, 2166136261u ^ (uint32_t)n);
    if (!Sys.given || hash != Sys.image_hash || n != Sys.n) {
        memcpy(Sys.image, argb, (size_t)size * size * 4);
        Sys.image_hash = hash;
        Sys.n = n;
    }
    Sys.given = 1;
    Sys.hot_x = hot_x;
    Sys.hot_y = hot_y;
    Sys.visible = visible != 0;
    system_pointer_update();
}

void plat_system_pointer_state(PlatPointerState *state)
{
    memset(state, 0, sizeof *state);
    state->active = Sys.in_use;
    state->visible = Sys.in_use ? SDL_ShowCursor(SDL_QUERY) == SDL_ENABLE : Sys.visible;
    state->game_hot_x = Sys.hot_x;
    state->game_hot_y = Sys.hot_y;
    state->n = Sys.n;
    state->image_hash = Sys.image_hash;
    if (Sys.in_use && Sys.current) {
        state->width = Sys.current->width;
        state->height = Sys.current->height;
        state->hot_x = Sys.current->hot_x;
        state->hot_y = Sys.current->hot_y;
        state->pixels_hash = Sys.current->pixels_hash;
    }
}

int plat_save_system_pointer(const char *path)
{
    if (!Sys.given)
        return -1;
    int size = 16 * Sys.n;
    SDL_Surface *s = SDL_CreateRGBSurfaceWithFormatFrom(Sys.image, size, size, 32, size * 4, SDL_PIXELFORMAT_ARGB8888);
    if (!s)
        return -1;
    int r = SDL_SaveBMP(s, path);
    SDL_FreeSurface(s);
    return r;
}

/* RECOL_SHOT_POINTER=1 (tests, pictures of it): the system's pointer, which no screenshot of the
 * window has, drawn over the window's screenshot where the mouse is. */
static void shot_with_pointer(uint32_t *pixels, int out_w, int out_h)
{
    if (!getenv("RECOL_SHOT_POINTER") || !Sys.in_use || !Sys.current || SDL_ShowCursor(SDL_QUERY) != SDL_ENABLE)
        return;
    int window_w, window_h;
    SDL_GetWindowSize(P.window, &window_w, &window_h);
    double kx = window_w > 0 ? (double)out_w / window_w : 1, ky = window_h > 0 ? (double)out_h / window_h : 1;
    const SystemCursor *c = Sys.current;
    int left = (int)((P.window_mouse_x - c->hot_x) * kx), top = (int)((P.window_mouse_y - c->hot_y) * ky);
    for (int y = 0; y < (int)(c->height * ky); y++)
        for (int x = 0; x < (int)(c->width * kx); x++) {
            int wx = left + x, wy = top + y;
            if (wx < 0 || wy < 0 || wx >= out_w || wy >= out_h)
                continue;
            uint32_t p = c->pixels[(int)(y / ky) * c->width + (int)(x / kx)], a = p >> 24;
            uint32_t q = pixels[wy * out_w + wx], result = 0xff000000u;
            for (int shift = 0; shift < 24; shift += 8)
                result |= (((p >> shift & 255) * a + (q >> shift & 255) * (255 - a) + 127) / 255) << shift;
            pixels[wy * out_w + wx] = result;
        }
}

/* The HD pixels to put over the frame where the game's pointer is, while the mouse is outside the
 * 320x200 picture (as plat_present_indexed_rows does with the 8-bit one): the HD layer's (the
 * save-under's shadows), else the save-under's colour numbers enlarged; into Hd.patch, its place
 * in `rect` (game pixels). 0: none. */
static int pointer_patch(int n, int width, int height, SDL_Rect *rect)
{
    if (Hd.picture || !P.mouse_outside || Sys.in_use || !cover.under || cover.w <= 0 || cover.h <= 0 ||
        cover.w > 16 || cover.h > 16 || width != SCREEN_W || height != SCREEN_H || n > 8)
        return 0;
    int hd = Hd.cover_rgba && Hd.cover_n == n && Hd.cover_x == cover.x && Hd.cover_y == cover.y &&
             Hd.cover_w == cover.w && Hd.cover_h == cover.h;
    int row = cover.w * n;
    for (int j = 0; j < cover.h * n; j++)
        for (int i = 0; i < row; i++)
            Hd.patch[j * row + i] = hd ? Hd.cover_rgba[j * row + i]
                                       : P.palette[cover.under[(j / n) * cover.stride + i / n]];
    *rect = (SDL_Rect){cover.x, cover.y, cover.w, cover.h};
    return 1;
}

/* A picture of its own (a video's frame): the game's pointer is not in it, so nothing is put over
 * it where the pointer was (the pixels under the pointer are the game's screen's, not the
 * picture's), whether the mouse is in the 320x200 picture or not. */
void plat_present_hd_picture(const uint32_t *rgba, int n, const uint8_t *indexed)
{
    Hd.picture = 1;
    plat_present_hd(rgba, n, indexed, SCREEN_W, SCREEN_H, 0, SCREEN_H - 1);
    Hd.picture = 0;
}

void plat_present_hd(const uint32_t *rgba, int n, const uint8_t *indexed, int width, int height, int top, int bottom)
{
    /* The mouse outside the 320x200 picture: the HD frame has the game's pointer drawn in, so the
     * HD pixels under it are put over it on the texture (the frame itself is the HD layer's), and
     * taken off again (those rows uploaded from the frame) when the mouse is back or the pointer
     * moves */
    SDL_Rect patch = {0, 0, 0, 0};
    int patching = pointer_patch(n, width, height, &patch);
    int patch_moved = patch.x != Hd.patched.x || patch.y != Hd.patched.y || patch.w != Hd.patched.w ||
                      patch.h != Hd.patched.h;
    size_t size = (size_t)width * (size_t)height;
    if (size > Hd.shown_size) {
        free(Hd.shown);
        Hd.shown = malloc(size);
        Hd.shown_size = Hd.shown ? size : 0;
        if (!Hd.shown)
            return;
    }
    memcpy(Hd.shown, indexed, size);
    if (patching)   /* (the screenshots: the 8-bit frame without the pointer too) */
        for (int row = 0; row < cover.h; row++)
            for (int column = 0; column < cover.w; column++) {
                int x = cover.x + column, y = cover.y + row;
                if (x >= 0 && y >= 0 && x < width && y < height)
                    Hd.shown[(size_t)y * width + x] = cover.under[row * cover.stride + column];
            }
    int out_w, out_h;
    SDL_GetRendererOutputSize(P.renderer, &out_w, &out_h);
    /* nothing new, in the same window: nothing to show again */
    int same = Hd.last && Hd.texture && Hd.texture_w == width * n && Hd.texture_h == height * n && !P.stale &&
               out_w == P.shown_out_w && out_h == P.shown_out_h;
    size_t patch_bytes = (size_t)patch.w * patch.h * n * n * 4;
    int patch_changed = patch_moved || (patching && memcmp(Hd.patch, Hd.patch_shown, patch_bytes));
    if (same && top > bottom && !patch_changed)
        return;
    if (!same) {
        top = 0;
        bottom = height - 1;
    } else if (Hd.patched.w > 0 && patch_moved) {
        /* the frame's own pixels back where the pointer was taken out */
        if (Hd.patched.y < top)
            top = Hd.patched.y;
        if (Hd.patched.y + Hd.patched.h - 1 > bottom)
            bottom = Hd.patched.y + Hd.patched.h - 1;
    }
    Hd.rgba = rgba;
    Hd.n = n;
    Hd.width = width;
    Hd.height = height;
    Hd.last = 1;
    P.stale = 0;
    P.shown_out_w = out_w;
    P.shown_out_h = out_h;
    if (!Hd.texture || Hd.texture_w != width * n || Hd.texture_h != height * n) {
        if (Hd.texture)
            SDL_DestroyTexture(Hd.texture);
        SDL_SetHint(SDL_HINT_RENDER_SCALE_QUALITY, "linear");
        Hd.texture = SDL_CreateTexture(P.renderer, SDL_PIXELFORMAT_ARGB8888, SDL_TEXTUREACCESS_STREAMING, width * n,
                                       height * n);
        SDL_SetHint(SDL_HINT_RENDER_SCALE_QUALITY, "nearest");
        Hd.texture_w = width * n;
        Hd.texture_h = height * n;
        if (!Hd.texture)
            return;
    }
    uint64_t profile = plat_profile_start();
    if (top <= bottom) {
        SDL_Rect rows = {0, top * n, width * n, (bottom - top + 1) * n};
        SDL_UpdateTexture(Hd.texture, &rows, rgba + (size_t)top * n * width * n, width * n * 4);
    }
    if (patching) {
        SDL_Rect at = {patch.x * n, patch.y * n, patch.w * n, patch.h * n};
        SDL_UpdateTexture(Hd.texture, &at, Hd.patch, patch.w * n * 4);
        memcpy(Hd.patch_shown, Hd.patch, patch_bytes);
    }
    Hd.patched = patch;
    plat_profile_stop("present: HD upload", profile);
    Source.texture = Hd.texture;
    Source.scale = n;
    Source.pixels = rgba;
    if (!P.resizable) {     /* (the 320x200 screen at 4:3, as plat_present) */
        SDL_SetRenderDrawColor(P.renderer, 0, 0, 0, 255);
        SDL_RenderClear(P.renderer);
        SDL_RenderCopy(P.renderer, Hd.texture, NULL, NULL);
        keep_window_shot(out_w, out_h);
        SDL_RenderPresent(P.renderer);
        return;
    }
    show_picture(width, height, out_w, out_h);
}

/* RECOL_HD_SHOTS: the screenshots' HD frames too, as NAME.hd.bmp. */
static void save_hd_screenshot(const char *path)
{
    if (!Hd.last || !Hd.rgba || !getenv("RECOL_HD_SHOTS"))
        return;
    char hd_path[2048];
    size_t length = strlen(path);
    snprintf(hd_path, sizeof hd_path, "%.*s.hd.bmp", (int)(length > 4 ? length - 4 : length), path);
    SDL_Surface *s = SDL_CreateRGBSurfaceWithFormatFrom((void *)Hd.rgba, Hd.width * Hd.n, Hd.height * Hd.n, 32,
                                                        Hd.width * Hd.n * 4, SDL_PIXELFORMAT_ARGB8888);
    if (s) {
        SDL_SaveBMP(s, hd_path);
        SDL_FreeSurface(s);
    }
}

static int is_pack(const char *dir)
{
    char path[1200];
    snprintf(path, sizeof path, "%s/layout.txt", dir);
    FILE *f = fopen(path, "rb");
    if (f)
        fclose(f);
    return f != NULL;
}

/* The free asset pack (docs/ASSETS.md): $RECOL_ASSETS, else "assets" next to the program (in a
 * macOS app its Resources), one folder up (build/ in the repository), or in the current folder;
 * RECOL_ASSETS=none: no pack. */
static void find_pack(void)
{
    const char *env = getenv("RECOL_ASSETS");
    P.pack_dir[0] = 0;
    if (env) {
        if (strcmp(env, "none") != 0)
            snprintf(P.pack_dir, sizeof P.pack_dir, "%s", env);
        return;
    }
    const char *base = plat_base_path();
    const char *candidates[] = {"assets", "../assets", "../Resources/assets", NULL};
    for (int i = 0; candidates[i]; i++) {
        char dir[1100];
        snprintf(dir, sizeof dir, "%s%s", base, candidates[i]);
        if (is_pack(dir)) {
            snprintf(P.pack_dir, sizeof P.pack_dir, "%s", dir);
            return;
        }
    }
    if (is_pack("assets"))
        snprintf(P.pack_dir, sizeof P.pack_dir, "assets");
}

/* FreeCol's files (`make freecol-assets`: build/freecol, docs/ASSETS.md), a layer of their own
 * between the game's folder and the pack: $RECOL_FREECOL, else "freecol" next to the program (in a
 * macOS app its Resources), one folder up, or in the current folder; RECOL_FREECOL=none: none. A
 * folder is one if it has CREDITS.txt (the attributions the files' licences ask for). */
static int is_freecol(const char *dir)
{
    char path[1200];
    snprintf(path, sizeof path, "%s/CREDITS.txt", dir);
    FILE *f = fopen(path, "rb");
    if (f)
        fclose(f);
    return f != NULL;
}

static void find_freecol(void)
{
    const char *env = getenv("RECOL_FREECOL");
    P.freecol_dir[0] = 0;
    if (env) {
        if (strcmp(env, "none") != 0)
            snprintf(P.freecol_dir, sizeof P.freecol_dir, "%s", env);
        return;
    }
    const char *base = plat_base_path();
    const char *candidates[] = {"freecol", "../freecol", "../Resources/freecol", NULL};
    for (int i = 0; candidates[i]; i++) {
        char dir[1100];
        snprintf(dir, sizeof dir, "%s%s", base, candidates[i]);
        if (is_freecol(dir)) {
            snprintf(P.freecol_dir, sizeof P.freecol_dir, "%s", dir);
            return;
        }
    }
    if (is_freecol("freecol"))
        snprintf(P.freecol_dir, sizeof P.freecol_dir, "freecol");
}

static void set_dirs(const char *game_dir)
{
    snprintf(P.game_dir, sizeof P.game_dir, "%s", game_dir);
    const char *custom = getenv("RECOL_CUSTOM");
    if (custom)
        snprintf(P.custom_dir, sizeof P.custom_dir, "%s", custom);
    else
        snprintf(P.custom_dir, sizeof P.custom_dir, "%s/custom", game_dir);
    find_pack();
    find_freecol();
}

const char *plat_pack_dir(void) { return P.pack_dir; }
const char *plat_freecol_dir(void) { return P.freecol_dir; }

static int classic_files(void);

int plat_layer_dirs(const char *dirs[4])
{
    int n = 0;
    const char *all[4] = {P.custom_dir, classic_files() ? P.game_dir : "", P.freecol_dir, P.pack_dir};
    for (int i = 0; i < 4; i++)
        if (all[i][0])
            dirs[n++] = all[i];
    return n;
}

#ifdef __EMSCRIPTEN__
/* The fetch's state (1 there, 0 under way, -1 failed): the first call starts it (fetch(): the
 * browser's HTTP cache keeps the file for the next visit) and writes the file into the files when
 * it has arrived; the game goes on meanwhile. */
EM_JS(int, web_fetch, (const char *path), {
    const file = UTF8ToString(path);
    const all = Module.recolFetches || (Module.recolFetches = {});
    if (file in all)
        return all[file];
    all[file] = 0;
    /* (no regular expressions or single quotes in EM_JS: the C preprocessor reads it) */
    let url = file;
    while (url.startsWith("/") || url.startsWith("./"))
        url = url.substring(url.startsWith("/") ? 1 : 2);
    fetch(url)
        .then((r) => {
            if (!r.ok)
                throw new Error("HTTP " + r.status);
            return r.arrayBuffer();
        })
        .then((data) => {
            FS.writeFile(file, new Uint8Array(data));
            all[file] = 1;
            console.log("recol: fetched " + url + " (" + data.byteLength + " bytes)");
        })
        .catch((e) => {
            all[file] = -1;
            console.warn("recol: cannot fetch " + url + ": " + e);
        });
    return 0;
});
#endif

/* Whether the file's folder's remote.txt lists it. */
static int listed_remote(const char *path)
{
    const char *slash = strrchr(path, '/');
    if (!slash)
        return 0;
    char list[1200];
    snprintf(list, sizeof list, "%.*s/remote.txt", (int)(slash - path), path);
    FILE *f = fopen(list, "r");
    if (!f)
        return 0;
    char line[512], name[300];
    int found = 0;
    while (!found && fgets(line, sizeof line, f))
        found = line[0] != '#' && sscanf(line, "%299s", name) == 1 && strcmp(name, slash + 1) == 0;
    fclose(f);
    return found;
}

int plat_file_fetch(const char *path)
{
    FILE *f = fopen(path, "rb");
    if (f) {
        fclose(f);
        return 1;
    }
    if (!listed_remote(path))
        return -1;
#ifdef __EMSCRIPTEN__
    return web_fetch(path) == 0 ? 0 : -1;   /* (1 with the file not there: removed since) */
#else
    return -1;
#endif
}

int plat_init(const char *game_dir, int scale)
{
    set_dirs(game_dir);
    read_screen_settings();
#ifdef __EMSCRIPTEN__
    /* SDL would give the browser its turn after every picture shown (emscripten_sleep(0): 4 ms
     * at least, often a whole frame); plat_poll gives it one at every poll already, which shows
     * the picture. */
    SDL_SetHint(SDL_HINT_EMSCRIPTEN_ASYNCIFY, "0");
#endif
    if (SDL_Init(SDL_INIT_VIDEO | SDL_INIT_TIMER) != 0) {
        fprintf(stderr, "SDL_Init: %s\n", SDL_GetError());
        return -1;
    }
    if (scale < 1)
        scale = 3;
    P.scale = scale;
    /* the resizable screen: at first 320x240 (the window of the 4:3 screen) */
    int window_w = SCREEN_W * scale, window_h = SCREEN_H * scale * 6 / 5;
    if (P.forced_width) {
        window_w = P.forced_width * scale;
        window_h = P.forced_height * scale;
    }
    /* RECOL_WINDOW=WxH: the window's first size (trying a large window where nothing resizes it) */
    const char *first_size = getenv("RECOL_WINDOW");
    if (first_size && !P.forced_width)
        sscanf(first_size, "%dx%d", &window_w, &window_h);
    P.window = SDL_CreateWindow("reCol", SDL_WINDOWPOS_CENTERED, SDL_WINDOWPOS_CENTERED,
                                window_w, window_h, SDL_WINDOW_RESIZABLE);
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
    /* Mode 13h has non-square pixels: 320x200 shown at 4:3 (the resizable screen: square). */
    if (!P.resizable)
        SDL_RenderSetLogicalSize(P.renderer, SCREEN_W * 5, SCREEN_H * 6);
    P.texture = SDL_CreateTexture(P.renderer, SDL_PIXELFORMAT_ARGB8888, SDL_TEXTUREACCESS_STREAMING,
                                  SCREEN_W, SCREEN_H);
    SDL_ShowCursor(SDL_DISABLE);
    P.pointer_hidden = 1;
    return 0;
}

const char *plat_base_path(void)
{
    static char *base;
    if (!base) {
        base = SDL_GetBasePath();
        if (!base)
            base = SDL_strdup("");
    }
    return base;
}

const char *plat_data_path(void)
{
    static char *data;
    if (!data) {
        data = SDL_GetPrefPath("reCol", "reCol");
        if (data) {
            size_t n = strlen(data);
            if (n > 1 && (data[n - 1] == '/' || data[n - 1] == '\\'))
                data[n - 1] = 0;
        }
    }
    return data;
}

void plat_message(const char *title, const char *text)
{
    fprintf(stderr, "%s: %s\n", title, text);
    SDL_ShowSimpleMessageBox(SDL_MESSAGEBOX_INFORMATION, title, text, P.window);
}

int plat_init_files_only(const char *game_dir)
{
    set_dirs(game_dir);
    P.scale = 1;
    return 0;
}

/* ---- development timing ---- */

enum { PROFILE_SLOTS = 48 };
static struct {
    int enabled;    /* 0 unknown, 1 on, -1 off */
    struct {
        const char *name;
        uint64_t ticks, count;
    } slots[PROFILE_SLOTS];
} Profile;

uint64_t plat_profile_start(void)
{
    if (!Profile.enabled)
        Profile.enabled = getenv("RECOL_PROFILE") ? 1 : -1;
    return Profile.enabled > 0 ? SDL_GetPerformanceCounter() : 0;
}

void plat_profile_stop(const char *name, uint64_t start)
{
    if (Profile.enabled <= 0)
        return;
    uint64_t ticks = SDL_GetPerformanceCounter() - start;
    for (int i = 0; i < PROFILE_SLOTS; i++)
        if (!Profile.slots[i].name || Profile.slots[i].name == name) {
            Profile.slots[i].name = name;
            Profile.slots[i].ticks += ticks;
            Profile.slots[i].count++;
            return;
        }
}

static void profile_report(void)
{
    if (Profile.enabled <= 0)
        return;
    double frequency = (double)SDL_GetPerformanceFrequency();
    fprintf(stderr, "profile: %-28s %10s %8s %10s\n", "", "total ms", "count", "each ms");
    for (int i = 0; i < PROFILE_SLOTS && Profile.slots[i].name; i++)
        fprintf(stderr, "profile: %-28s %10.1f %8llu %10.3f\n", Profile.slots[i].name,
                Profile.slots[i].ticks * 1000.0 / frequency, (unsigned long long)Profile.slots[i].count,
                Profile.slots[i].ticks * 1000.0 / frequency / (double)Profile.slots[i].count);
}

void plat_shutdown(void)
{
    profile_report();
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
    P.stale = 1;
}

void plat_present(void)
{
    for (int i = 0; i < SCREEN_W * SCREEN_H; i++)
        P.pixels[i] = P.palette[P.screen[i]];
    if (P.mouse_outside && !Sys.in_use && cover.under && cover.w > 0 && cover.h > 0)   /* (as plat_present_indexed_rows) */
        for (int row = 0; row < cover.h; row++)
            for (int column = 0; column < cover.w; column++) {
                int x = cover.x + column, y = cover.y + row;
                if (x >= 0 && y >= 0 && x < SCREEN_W && y < SCREEN_H)
                    P.pixels[y * SCREEN_W + x] = P.palette[cover.under[row * cover.stride + column]];
            }
    SDL_UpdateTexture(P.texture, NULL, P.pixels, SCREEN_W * 4);
    SDL_SetRenderDrawColor(P.renderer, 0, 0, 0, 255);
    SDL_RenderClear(P.renderer);
    SDL_RenderCopy(P.renderer, P.texture, NULL, NULL);
    SDL_RenderPresent(P.renderer);
}

static int pc_scancode(SDL_Scancode s);
static void push_scancode(int sc, int down);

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

#ifdef __EMSCRIPTEN__
/* The browser's turn (its events, the canvas shown), coming back at once: a message posted to
 * ourselves. (emscripten_sleep(0) is a setTimeout, which browsers stretch to 4 ms once timeouts
 * nest: 4 ms lost at every poll.) In a hidden tab, a timeout: the browser slows those down, and
 * the game with them, as before. */
EM_ASYNC_JS(void, yield_to_browser, (void), {
    await new Promise((resolve) => {
        if (document.hidden) {
            setTimeout(resolve, 0);
            return;
        }
        const channel = new MessageChannel();
        channel.port1.onmessage = () => resolve();
        channel.port2.postMessage(0);
    });
});
#endif

static void poll_events(void);

void plat_window_mouse(int x, int y)
{
    if (!P.window)
        return;
    int window_w, window_h, out_w, out_h;
    SDL_GetWindowSize(P.window, &window_w, &window_h);
    SDL_GetRendererOutputSize(P.renderer, &out_w, &out_h);
    SDL_Event e;
    memset(&e, 0, sizeof e);
    e.type = SDL_MOUSEMOTION;
    e.motion.windowID = SDL_GetWindowID(P.window);
    e.motion.x = out_w > 0 ? x * window_w / out_w : x;
    e.motion.y = out_h > 0 ? y * window_h / out_h : y;
    SDL_PushEvent(&e);
    poll_events();      /* (now: the script's next shot sees it) */
}

void plat_poll(void)
{
#ifdef __EMSCRIPTEN__
    yield_to_browser();
#endif
    poll_events();
}

static void poll_events(void)
{
    SDL_Event e;
    int was_outside = P.mouse_outside;
    while (SDL_PollEvent(&e)) {
        switch (e.type) {
        case SDL_QUIT:
            P.quit = 1;
            push_key(KEY_QUIT);
            break;
        case SDL_KEYDOWN: {
            /* F11 or Alt+Enter: fullscreen on/off (not passed to the game) */
            if (e.key.keysym.sym == SDLK_F11 ||
                (e.key.keysym.sym == SDLK_RETURN && (e.key.keysym.mod & KMOD_ALT))) {
                if (!e.key.repeat) {
                    int full = (SDL_GetWindowFlags(P.window) & SDL_WINDOW_FULLSCREEN_DESKTOP) != 0;
                    SDL_SetWindowFullscreen(P.window, full ? 0 : SDL_WINDOW_FULLSCREEN_DESKTOP);
                }
                break;
            }
            int k = translate_key(&e.key);
            if (k)
                push_key(k);
            push_scancode(pc_scancode(e.key.keysym.scancode), 1);
            break;
        }
        case SDL_KEYUP:
            if (e.key.keysym.sym == SDLK_F11 || (e.key.keysym.sym == SDLK_RETURN && (e.key.keysym.mod & KMOD_ALT)))
                break;
            push_scancode(pc_scancode(e.key.keysym.scancode), 0);
            break;
        case SDL_WINDOWEVENT:   /* (exposed, resized, restored: the picture is shown again) */
            if (e.window.event == SDL_WINDOWEVENT_LEAVE)
                P.mouse_outside = 1;
            else if (e.window.event == SDL_WINDOWEVENT_ENTER)
                P.mouse_outside = 0;
            P.stale = 1;
            break;
        case SDL_MOUSEMOTION:
            was_outside = P.mouse_outside;
            P.mouse_outside = 0;
            /* fall through */
        case SDL_MOUSEBUTTONDOWN:
        case SDL_MOUSEBUTTONUP: {
            /* SDL maps window coordinates to the logical size (1600x1200); scale to the screen. */
            int x = e.type == SDL_MOUSEMOTION ? e.motion.x : e.button.x;
            int y = e.type == SDL_MOUSEMOTION ? e.motion.y : e.button.y;
            P.window_mouse_x = x;
            P.window_mouse_y = y;
            int limit_w = SCREEN_W, limit_h = SCREEN_H;
            if (P.resizable) {
                /* to the last picture shown's pixels */
                int window_w, window_h, out_w, out_h;
                SDL_GetWindowSize(P.window, &window_w, &window_h);
                SDL_GetRendererOutputSize(P.renderer, &out_w, &out_h);
                if (window_w > 0 && window_h > 0) {
                    x = x * out_w / window_w;
                    y = y * out_h / window_h;
                }
                limit_w = P.shown_width ? P.shown_width : SCREEN_W;
                limit_h = P.shown_height ? P.shown_height : SCREEN_H;
                if (P.shown_rect.w > 0 && P.shown_rect.h > 0) {
                    /* the system's pointer outside the picture (the game's own is drawn in it); where
                     * the picture's edges are drawn out to the window's sides, the window is all
                     * picture: the game's pointer stays, held at the picture's edge (as the
                     * original's is at the screen's) */
                    int inside = P.edges_extended ||
                                 (x >= P.shown_rect.x && x < P.shown_rect.x + P.shown_rect.w &&
                                  y >= P.shown_rect.y && y < P.shown_rect.y + P.shown_rect.h);
                    if (inside != P.pointer_hidden) {
                        if (!Sys.in_use)    /* (else the system's is the game's, everywhere) */
                            SDL_ShowCursor(inside ? SDL_DISABLE : SDL_ENABLE);
                        P.pointer_hidden = inside;
                    }
                    /* beside the picture is outside for the game's pointer too: it is shown
                     * without it, as when the mouse leaves the window (one pointer at a time) */
                    if (e.type == SDL_MOUSEMOTION) {
                        P.mouse_outside = !inside;
                        if (P.mouse_outside != was_outside)
                            P.stale = 1;
                    }
                    x = (x - P.shown_rect.x) * limit_w / P.shown_rect.w;
                    y = (y - P.shown_rect.y) * limit_h / P.shown_rect.h;
                }
                P.mouse_x = x;
                P.mouse_y = y;
            } else {
                P.mouse_x = x / 5;
                P.mouse_y = y / 6;
            }
            if (P.mouse_x >= limit_w) P.mouse_x = limit_w - 1;
            if (P.mouse_y >= limit_h) P.mouse_y = limit_h - 1;
            if (P.mouse_x < 0) P.mouse_x = 0;
            if (P.mouse_y < 0) P.mouse_y = 0;
            if (e.type != SDL_MOUSEMOTION) {
                int bit = e.button.button == SDL_BUTTON_LEFT ? 1 : e.button.button == SDL_BUTTON_RIGHT ? 2 : 0;
                if (e.type == SDL_MOUSEBUTTONDOWN && !P.mouse_outside)  /* (a click beside the picture: none) */
                    P.mouse_buttons |= bit;
                else
                    P.mouse_buttons &= ~bit;
            }
            break;
        }
        }
    }
}

/* SDL scan code -> PC scan code set 1 */
static int pc_scancode(SDL_Scancode s)
{
    if (s >= SDL_SCANCODE_A && s <= SDL_SCANCODE_Z) {
        static const unsigned char letters[26] = {0x1E, 0x30, 0x2E, 0x20, 0x12, 0x21, 0x22, 0x23, 0x17, 0x24, 0x25,
                                                  0x26, 0x32, 0x31, 0x18, 0x19, 0x10, 0x13, 0x1F, 0x14, 0x16, 0x2F,
                                                  0x11, 0x2D, 0x15, 0x2C};
        return letters[s - SDL_SCANCODE_A];
    }
    if (s >= SDL_SCANCODE_1 && s <= SDL_SCANCODE_0)
        return 0x02 + (s - SDL_SCANCODE_1);
    if (s >= SDL_SCANCODE_F1 && s <= SDL_SCANCODE_F10)
        return 0x3B + (s - SDL_SCANCODE_F1);
    switch (s) {
    case SDL_SCANCODE_RETURN: case SDL_SCANCODE_KP_ENTER: return 0x1C;
    case SDL_SCANCODE_ESCAPE: return 0x01;
    case SDL_SCANCODE_BACKSPACE: return 0x0E;
    case SDL_SCANCODE_TAB: return 0x0F;
    case SDL_SCANCODE_SPACE: return 0x39;
    case SDL_SCANCODE_MINUS: return 0x0C;
    case SDL_SCANCODE_EQUALS: return 0x0D;
    case SDL_SCANCODE_LEFTBRACKET: return 0x1A;
    case SDL_SCANCODE_RIGHTBRACKET: return 0x1B;
    case SDL_SCANCODE_BACKSLASH: return 0x2B;
    case SDL_SCANCODE_SEMICOLON: return 0x27;
    case SDL_SCANCODE_APOSTROPHE: return 0x28;
    case SDL_SCANCODE_GRAVE: return 0x29;
    case SDL_SCANCODE_COMMA: return 0x33;
    case SDL_SCANCODE_PERIOD: return 0x34;
    case SDL_SCANCODE_SLASH: return 0x35;
    case SDL_SCANCODE_LSHIFT: return 0x2A;
    case SDL_SCANCODE_RSHIFT: return 0x36;
    case SDL_SCANCODE_LCTRL: case SDL_SCANCODE_RCTRL: return 0x1D;
    case SDL_SCANCODE_LALT: case SDL_SCANCODE_RALT: return 0x38;
    case SDL_SCANCODE_CAPSLOCK: return 0x3A;
    case SDL_SCANCODE_F11: return 0x57;
    case SDL_SCANCODE_F12: return 0x58;
    case SDL_SCANCODE_UP: case SDL_SCANCODE_KP_8: return 0x48;
    case SDL_SCANCODE_DOWN: case SDL_SCANCODE_KP_2: return 0x50;
    case SDL_SCANCODE_LEFT: case SDL_SCANCODE_KP_4: return 0x4B;
    case SDL_SCANCODE_RIGHT: case SDL_SCANCODE_KP_6: return 0x4D;
    case SDL_SCANCODE_HOME: case SDL_SCANCODE_KP_7: return 0x47;
    case SDL_SCANCODE_END: case SDL_SCANCODE_KP_1: return 0x4F;
    case SDL_SCANCODE_PAGEUP: case SDL_SCANCODE_KP_9: return 0x49;
    case SDL_SCANCODE_PAGEDOWN: case SDL_SCANCODE_KP_3: return 0x51;
    case SDL_SCANCODE_KP_5: return 0x4C;
    case SDL_SCANCODE_INSERT: case SDL_SCANCODE_KP_0: return 0x52;
    case SDL_SCANCODE_DELETE: case SDL_SCANCODE_KP_PERIOD: return 0x53;
    case SDL_SCANCODE_KP_MINUS: return 0x4A;
    case SDL_SCANCODE_KP_PLUS: return 0x4E;
    case SDL_SCANCODE_KP_MULTIPLY: return 0x37;
    default: return -1;
    }
}

static void push_scancode(int sc, int down)
{
    int next = (P.sc_tail + 1) % KEYBUF;
    if (sc >= 0 && next != P.sc_head) {
        P.scancodes[P.sc_tail] = sc | (down ? 0x100 : 0);
        P.sc_tail = next;
    }
}

int plat_pc_scancode(int *down)
{
    if (P.sc_head == P.sc_tail)
        return -1;
    int v = P.scancodes[P.sc_head];
    P.sc_head = (P.sc_head + 1) % KEYBUF;
    *down = (v & 0x100) != 0;
    return v & 0xFF;
}

int plat_key(void)
{
    if (P.key_head == P.key_tail)
        return KEY_NONE;
    int k = P.keys[P.key_head];
    P.key_head = (P.key_head + 1) % KEYBUF;
    return k;
}

int plat_pointer_in_window(void)
{
    return !P.mouse_outside;
}

void plat_mouse(int *x, int *y, int *buttons)
{
    *x = P.mouse_x;
    *y = P.mouse_y;
    *buttons = P.mouse_buttons;
}

int plat_quit_requested(void) { return P.quit; }

static SDL_AudioDeviceID audio_dev;

int plat_audio_open(int rate)
{
    if (SDL_InitSubSystem(SDL_INIT_AUDIO) != 0)
        return -1;
    SDL_AudioSpec want, have;
    memset(&want, 0, sizeof want);
    want.freq = rate;
    want.format = AUDIO_S16SYS;
    want.channels = 1;
    want.samples = 1024;
    audio_dev = SDL_OpenAudioDevice(NULL, 0, &want, &have, 0);
    if (!audio_dev)
        return -1;
    SDL_PauseAudioDevice(audio_dev, 0);
    return 0;
}

void plat_audio_queue(const int16_t *samples, int n)
{
    if (audio_dev && n > 0 && SDL_GetQueuedAudioSize(audio_dev) < (Uint32)(2 * 22050 * 2))
        SDL_QueueAudio(audio_dev, samples, (Uint32)n * 2);
}

int plat_audio_queued(void) { return audio_dev ? (int)(SDL_GetQueuedAudioSize(audio_dev) / 2) : 0; }

uint32_t plat_ticks(void) { return SDL_GetTicks(); }

void plat_delay(uint32_t ms)
{
    uint32_t end = SDL_GetTicks() + ms;
    do {
#ifdef __EMSCRIPTEN__
        /* (a real wait: plat_poll's yield comes back at once) */
        int32_t left = (int32_t)(end - SDL_GetTicks());
        emscripten_sleep(left > 1 ? (unsigned)left : 1);
        poll_events();
#else
        plat_poll();
        SDL_Delay(1);
#endif
    } while ((int32_t)(end - SDL_GetTicks()) > 0 && !P.quit);
}

/* Find name in a folder ignoring case (DOS names are upper case; hosts differ). */
static int find_file(const char *dir, const char *name, char *path, size_t size)
{
    snprintf(path, size, "%s/%s", dir, name);
    FILE *f = fopen(path, "rb");
    if (f) {
        fclose(f);
        return 1;
    }
    DIR *d = opendir(dir);
    if (!d)
        return 0;
    struct dirent *de;
    int found = 0;
    while ((de = readdir(d))) {
        const char *a = de->d_name, *b = name;
        while (*a && *b && tolower((unsigned char)*a) == tolower((unsigned char)*b))
            a++, b++;
        if (!*a && !*b) {
            snprintf(path, size, "%s/%s", dir, de->d_name);
            found = 1;
            break;
        }
    }
    closedir(d);
    return found;
}

/* RECOL_CLASSIC=0: the game's folder's own files of Colonization (its pictures, texts, sounds ...)
 * are not used, only the files the game writes there (the saved games, the hall of fame): the
 * game plays on the free pack (and FreeCol's files) though the player's Colonization is there. */
static int written_by_game(const char *name)
{
    const char *base = strrchr(name, '/');
    base = base ? base + 1 : name;
    size_t n = strlen(base);
    return (n > 4 && strcasecmp(base + n - 4, ".SAV") == 0) || strcasecmp(base, "HALLFAME.DAT") == 0;
}

static int classic_files(void)
{
    static int classic = -1;
    if (classic < 0) {
        const char *v = getenv("RECOL_CLASSIC");
        classic = !(v && strcmp(v, "0") == 0);
    }
    return classic;
}

static int find_game_file(const char *name, char *path, size_t size)
{
    if (!classic_files() && !written_by_game(name))
        return 0;
    return find_file(P.game_dir, name, path, size);
}

int plat_find_custom_file(const char *name, char *path, size_t size)
{
    return find_file(P.custom_dir, name, path, size);
}

int plat_game_folder_has(const char *name)
{
    char path[2048];
    return P.game_dir[0] && find_game_file(name, path, sizeof path);
}

/* The layers under the game's folder: FreeCol's files, then the pack. */
int plat_find_pack_file(const char *name, char *path, size_t size)
{
    return (P.freecol_dir[0] && find_file(P.freecol_dir, name, path, size)) ||
           (P.pack_dir[0] && find_file(P.pack_dir, name, path, size));
}

/* The file under the custom folder's: the game's folder's, else the pack's. */
FILE *plat_open_original_file(const char *name)
{
    char path[2048];
    return find_game_file(name, path, sizeof path) ? fopen(path, "rb") : pack_open(name);
}

/* Files read come from the custom folder when it has them (as they are, or made from PNG
 * pictures: custom_open), else from the game's folder (the player's Colonization, or only the
 * saved games when there is none), else from FreeCol's files or the free asset pack (pack_open,
 * plat_find_pack_file); files written
 * (saved games, the settings) are in the game's folder. */
FILE *plat_open_game_file(const char *name, const char *mode)
{
    char path[2048];
    if (strcmp(mode, "rb") == 0) {
        FILE *f = custom_open(name);
        if (f)
            return f;
    }
    if (find_game_file(name, path, sizeof path))
        return fopen(path, mode);
    if (strchr(mode, 'w') || strchr(mode, 'a')) {
        snprintf(path, sizeof path, "%s/%s", P.game_dir, name);
        return fopen(path, mode);
    }
    if (strcmp(mode, "rb") == 0)
        return pack_open(name);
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

int plat_remove_game_file(const char *name)
{
    char path[2048];
    if (!find_game_file(name, path, sizeof path))
        return -1;
    return remove(path);
}

int plat_rename_game_file(const char *from, const char *to)
{
    char a[2048], b[2048];
    if (!find_game_file(from, a, sizeof a))
        return -1;
    snprintf(b, sizeof b, "%s/%s", P.game_dir, to);
    return rename(a, b);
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
        if (strcmp(up + l - el, ext) == 0 && (classic_files() || written_by_game(up)))
            memcpy(names[n++], up, l + 1);
    }
    closedir(d);
    qsort(names, (size_t)n, 16, cmp_names);
    return n;
}

int plat_save_screenshot(const char *path)
{
    save_hd_screenshot(path);
    if (WindowShot.pixels) {
        shot_with_pointer(WindowShot.pixels, WindowShot.w, WindowShot.h);
        SDL_Surface *w = SDL_CreateRGBSurfaceWithFormatFrom(WindowShot.pixels, WindowShot.w, WindowShot.h, 32,
                                                            WindowShot.w * 4, SDL_PIXELFORMAT_ARGB8888);
        if (!w)
            return -1;
        int r = SDL_SaveBMP(w, path);
        SDL_FreeSurface(w);
        return r;
    }
    int width = SCREEN_W, height = SCREEN_H;
    const uint8_t *pixels = P.screen;
    if (Hd.last && Hd.shown && P.resizable) {
        width = Hd.width;
        height = Hd.height;
        pixels = Hd.shown;
    } else if (P.resizable && P.shown) {
        width = P.shown_width;
        height = P.shown_height;
        pixels = P.shown;
    }
    SDL_Surface *s = SDL_CreateRGBSurfaceWithFormat(0, width, height, 8, SDL_PIXELFORMAT_INDEX8);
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
    for (int y = 0; y < height; y++)
        memcpy((uint8_t *)s->pixels + y * s->pitch, pixels + y * width, (size_t)width);
    int r = SDL_SaveBMP(s, path);
    SDL_FreeSurface(s);
    return r;
}
