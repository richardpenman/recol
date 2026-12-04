/* OPENING.EXE, the opening animation, in C: reconstructed from the program (its module
 * opening.obj, 6 KB of Microsoft C; the names are its own, from its debugging information), on the
 * MADS library of src/game/cinematics.c.
 *
 * The game starts it ("opening -g", COLONIZE.BAT; "opening -d:0" for the demonstration,
 * COLDEMO.BAT), and VICEROY.EXE goes back to it at the end of a demonstration ("opening -o[l][d]
 * [-p:path]", program_run_opening). It plays:
 *
 *   1. the MicroProse logo (MPSLOGO.SS turning, MPSNAME.SS written under it), faded in and out
 *      (its own palette), 228 steps of 6 ticks of the 60 Hz clock;
 *   2. the voyage: OPENING.PIK (960 x 132, the New World's coast) panned from its right end to its
 *      left behind the border OPENBORD.PIK, a pixel every 8 ticks, with the ship (OPENSHIP.SS)
 *      following PATH.DAT, the animations of OPENING.TXT's @OPENING (the wind, the sun, the sea
 *      monsters, the fish, the ship running aground, the colonist stepping out, the game's logo)
 *      at their frames, and the credits (@CREDITS: OPENCRD1-3.SS) in the panel under it, until
 *      the animations' end (frame 891); the music (the driver's command 0x34) all along.
 *
 * Enter, Escape, the space bar or a mouse button skip the logo, then the voyage: with -g the logo
 * of the game is shown at once with "Loading Game..." (@MESSAGES) and VICEROY.EXE started
 * ("viceroy -o", d for a demonstration, l, -p:path as given; without -o when the opening failed:
 * see opening()); a key in a demonstration ends it
 * (back to DOS), Alt-X and Alt-Q too. + and - make it faster and slower.
 *
 * play_opening runs it on the emulated PC (src/dos/programs.c) and gives the command it chains to.
 * Not done: -m (the free memory: there is no DOS memory to report), the memory check before it
 * starts (there is enough), the exact pace of the original's fade-in from the retrace's timing
 * (cinematics.c: cine_dissolve).
 *
 * In the standalone build a video (video.h: video/OPENING.MPG) may take the place of the logo and
 * the voyage (opening_video). */
#include <stdio.h>
#include <string.h>

#include "cinematics.h"
#include "dos/cpu.h"
#include "dos/machine.h"
#include "programs.h"
#include "video.h"

enum {
    MAX_PATH_POINTS = 1024, MAX_CREDITS = 45, MAX_ANIMS = 15,
    SERIES_SUN = 1, SERIES_GUY = 7, SERIES_LOGO = 8, SERIES_BONK = 9,
    UPDATE_PALETTE = 1, UPDATE_CREDITS = 2, UPDATE_MAP = 4, UPDATE_FADE_IN = 8,
    MAP_TOP = 24, MAP_HEIGHT = 132, CREDITS_TOP = 167, CREDITS_HEIGHT = 33,
    PANORAMA_WIDTH = 960, PAN_START = 640,
    LOGO_NAME_FROM = 0x5c, LOGO_FADE_OUT = 0xc4, LOGO_END = 0xe4,
    ANIM_FRAME_SHIP_FIRST = 0x1fb,  /* before it the ship is drawn under the animations, after over */
    CREDIT_MUSIC_FRAME = 25,
    MUSIC_OPENING = 0x34, MUSIC_CREDITS = 0x8026, SOUND_GUY = 0x25,
    KEY_ALT_Q = 0x110, KEY_ALT_X = 0x12d,
};

typedef struct {
    int16_t start, end, series, sprite;
} Credit;
typedef struct {
    int16_t series, frame, repeats, base_x, active, sprite;
} Anim;

static struct {
    /* the options */
    int demo, to_game, from_game, show_frame, sound_local, special_path;
    char path[80];
    char sound_card;
    CineSoundConfig sound;
    int exit_value;
    /* the data */
    int16_t ship_path_count, credits_count, anims_count;
    int16_t ship_x[MAX_PATH_POINTS], ship_y[MAX_PATH_POINTS];
    Credit credit[MAX_CREDITS + 1];
    Anim anim[MAX_ANIMS + 1];
    int16_t pan_timing, logo_timing;
    uint32_t game_clock, pan_clock, ship_clock, credit_clock, anim_clock, logo_clock, fade_clock;
    int16_t pan_x, ship_at, ship_wave, ship_off, credit_at, credit_frame, anim_frame;
    int16_t fade_count, fade_up_start, logo_going, opening_going, stop_early, update;
    int16_t logo_frame, logo_sprite, name_sprite;
    /* the pictures */
    CineBuffer scr_work, scr_orig, scr_orig2, scr_map;
    CineSeries logo, logo_name, shipsprite, creditsprite[3], animsprite[10];
    CineFont font_inter;
    uint8_t palette[768];       /* the palette at A000:FC00, past the screen's pixels */
    uint8_t pal[768], increments[768];
} o;

/* ---- the files ---- */

static int load_ship_path(void)
{
    o.ship_path_count = 0;
    if (cine_text_open("PATH.DAT", NULL)) {
        o.exit_value = 700;
        return 0;
    }
    int16_t x;
    do {
        cine_text_get();
        x = (int16_t)cine_text_item_number();
        int16_t y = (int16_t)cine_text_item_number();
        if (x && o.ship_path_count < MAX_PATH_POINTS) {
            o.ship_x[o.ship_path_count] = x;
            o.ship_y[o.ship_path_count++] = y;
        }
    } while (x);
    cine_text_close();
    return o.ship_path_count;
}

static int load_credits(void)
{
    o.credits_count = 0;
    if (cine_text_open("OPENING", "CREDITS")) {
        o.exit_value = 701;
        return 0;
    }
    Credit c;
    do {
        cine_text_get();
        c.start = (int16_t)cine_text_item_number();
        c.end = (int16_t)cine_text_item_number();
        c.series = (int16_t)cine_text_item_number();
        c.sprite = (int16_t)cine_text_item_number();
        if (c.start && o.credits_count < MAX_CREDITS)
            o.credit[o.credits_count++] = c;
    } while (c.start);
    cine_text_close();
    return o.credits_count;
}

static int load_anims(void)
{
    o.credits_count = 0;    /* (as the original does: the credits' count is not used again) */
    if (cine_text_open("OPENING", "OPENING")) {
        o.exit_value = 702;
        return 0;
    }
    Anim a;
    do {
        cine_text_get();
        a.series = (int16_t)cine_text_item_number();
        a.frame = (int16_t)cine_text_item_number();
        a.repeats = (int16_t)cine_text_item_number();
        a.base_x = (int16_t)cine_text_item_number();
        a.active = a.sprite = 0;
        if (a.frame && o.anims_count < MAX_ANIMS)
            o.anim[o.anims_count++] = a;
    } while (a.frame);
    cine_text_close();
    return o.anims_count;
}

/* ---- the voyage ---- */

/* update_to_map_area: the panorama's part under the window (from its pan) to the map's rows. */
static void update_to_map_area(int x, int y, int width, int height)
{
    cine_rect_copy(&o.scr_map, x, y, &o.scr_orig, o.pan_x + x, y, width, height);
}

static void get_map(void) { update_to_map_area(0, 0, 320, MAP_HEIGHT); }

/* The work buffer's changed parts to the screen. */
static void perform_update(void)
{
    if (o.update & UPDATE_FADE_IN) {
        cine_dissolve(&o.scr_work, 8);
    } else if (o.update & UPDATE_PALETTE) {
        cine_set_palette(o.palette);
        cine_screen_update(&o.scr_work, 0, 0, 0, 0, 320, 200);
    } else if (o.update & UPDATE_CREDITS) {
        if (o.update & UPDATE_MAP)
            cine_screen_update(&o.scr_work, 0, MAP_TOP, 0, MAP_TOP, 320, 200 - MAP_TOP);
        else
            cine_screen_update(&o.scr_work, 0, CREDITS_TOP, 0, CREDITS_TOP, 320, CREDITS_HEIGHT);
    } else {
        cine_screen_update(&o.scr_work, 0, MAP_TOP, 0, MAP_TOP, 320, MAP_HEIGHT);
    }
    o.update = 0;
}

static void do_ship(void)
{
    if (o.ship_off || o.ship_at < 0 || o.ship_at >= o.ship_path_count || !o.shipsprite.count)
        return;
    const CineFrame *first = &o.shipsprite.frames[1];
    int y = o.ship_y[o.ship_at] - (first->height >> 1);
    int x = o.ship_x[o.ship_at] - (first->width >> 2) - o.pan_x;
    cine_sprite_draw(&o.scr_work, &o.shipsprite, o.ship_wave, x, y);
}

static int do_credit(void)
{
    const Credit *c = &o.credit[o.credit_at];
    if (c->start > o.credit_frame || c->end < o.credit_frame || c->series < 0 || c->series > 2)
        return 0;
    const CineSeries *series = &o.creditsprite[c->series];
    if (c->sprite < 1 || c->sprite > series->count)
        return 1;
    const CineFrame *f = &series->frames[c->sprite];
    cine_sprite_draw(&o.scr_work, series, c->sprite, 160 - (f->width >> 1), 183 - (f->height >> 1));
    return 1;
}

/* The sun's picture by the animation's frame: it rises, then sets a little. */
static int16_t sun_sprite(void)
{
    static const int16_t from[] = {0x87, 0x99, 0xad, 0xc3, 0xdc, 0xec, 0xfc};
    static const int16_t sprite[] = {2, 3, 4, 5, 6, 7, 6};
    int16_t s = 1;
    for (int i = 0; i < 7; i++)
        if (o.anim_frame >= from[i])
            s = sprite[i];
    return s;
}

static int do_anims(void)
{
    int drew = 0;
    for (int i = 0; i < o.anims_count; i++) {
        Anim *a = &o.anim[i];
        if (!a->active)
            continue;
        int16_t sprite = a->series == SERIES_SUN ? sun_sprite() : a->sprite;
        if (!sprite || a->series < 0 || a->series > 9)
            continue;
        const CineSeries *series = &o.animsprite[a->series];
        if (sprite > series->count)
            continue;
        const CineFrame *f = &series->frames[sprite];
        int x = a->base_x + f->x - (f->width >> 1) - o.pan_x;
        int y = f->y - f->height + 1;
        cine_sprite_draw(&o.scr_work, series, sprite, x, y);
        drew = 1;
    }
    return drew;
}

/* A step of the timing (each loop's own clock against the same pan_timing). */
static int due(uint32_t since) { return (int32_t)(o.game_clock - since) >= o.pan_timing; }

static void pan(void)
{
    if (!due(o.pan_clock))
        return;
    o.pan_clock = o.game_clock;
    if (o.pan_x)
        o.pan_x--;
    o.update |= UPDATE_MAP;
    get_map();
    if (o.anim_frame > ANIM_FRAME_SHIP_FIRST) {
        do_ship();
        do_anims();
    } else {
        do_anims();
        do_ship();
    }
}

/* (the original times the ship by the pan's clock) */
static void ship_move(void)
{
    if (o.ship_path_count - 1 <= o.ship_at || !due(o.pan_clock))
        return;
    o.ship_at++;
    o.ship_wave++;
    if (o.ship_wave > o.shipsprite.count)
        o.ship_wave = 1;
    do_ship();
    o.update |= UPDATE_MAP;
    o.ship_clock = o.game_clock;
}

static void credit_loop(void)
{
    if (!due(o.credit_clock))
        return;
    o.credit_frame++;
    Credit *c = &o.credit[o.credit_at];
    if (c->end < o.credit_frame && c->end != 0) {
        o.credit_at++;
        cine_rect_copy(&o.scr_work, 0, CREDITS_TOP, &o.scr_orig2, 0, 0, 320, CREDITS_HEIGHT);
        o.update |= UPDATE_CREDITS;
    }
    if (o.credit_frame == CREDIT_MUSIC_FRAME)
        cine_sound_play(MUSIC_CREDITS);
    if (do_credit())
        o.update |= UPDATE_CREDITS;
    if (o.show_frame) {
        char number[16];
        snprintf(number, sizeof number, "%d", o.credit_frame);
        cine_rect_copy(&o.scr_work, 0, CREDITS_TOP, &o.scr_orig2, 0, 0,
                       cine_font_string_width(&o.font_inter, number, 0) + 12, CREDITS_HEIGHT);
        o.update |= UPDATE_CREDITS;
        cine_font_write(&o.scr_work, &o.font_inter, number, 10, 169, 0);
    }
    o.credit_clock = o.game_clock;
}

static void anim_loop(void)
{
    if (!due(o.anim_clock))
        return;
    o.anim_frame++;
    for (int i = 0; i < o.anims_count; i++) {
        Anim *a = &o.anim[i];
        if (!a->active && a->frame == o.anim_frame) {
            if (a->series < 0) {
                o.opening_going = 0;    /* the end */
            } else {
                a->active = 1;
                if (a->series == SERIES_LOGO)
                    o.update |= UPDATE_FADE_IN;
                if (a->series == SERIES_BONK)
                    o.ship_off = 1;
                if (a->series == SERIES_GUY)
                    cine_sound_play(SOUND_GUY);
            }
        }
        if (!a->active || a->series < 0 || a->series > 9)
            continue;
        a->sprite++;
        int16_t count = o.animsprite[a->series].count;
        if (count >= a->sprite)
            continue;
        if (a->repeats) {
            a->repeats--;
            a->sprite = 1;
            if (!a->repeats)
                a->active = 0;
        } else {
            a->sprite = count;
            if (a->series == SERIES_GUY)
                a->sprite = (int16_t)(count - 5);   /* the last five, again and again */
        }
    }
    if (do_anims())
        o.update |= UPDATE_MAP;
    o.anim_clock = o.game_clock;
}

/* Skipped: straight to the game's logo (faded in), the panorama at its left end. 0 if there is no
 * logo to go to (none, or already there). */
static int jump_to_logo(void)
{
    int logo = -1;
    for (int i = 0; i < o.anims_count; i++)
        if (o.anim[i].series == SERIES_LOGO)
            logo = i;
    if (logo < 0 || o.anim[logo].frame <= o.anim_frame)
        return 0;
    o.pan_x = 0;
    o.anim_frame = o.credit_frame = (int16_t)(o.anim[logo].frame - 1);
    o.ship_at = (int16_t)(o.ship_path_count - 1);
    o.ship_clock = o.credit_clock = o.anim_clock = o.pan_clock = 0;
    o.game_clock = (uint32_t)o.pan_timing;
    credit_loop();
    anim_loop();
    ship_move();
    pan();
    o.update = UPDATE_FADE_IN;
    perform_update();
    return 1;
}

/* "Loading Game..." (@MESSAGES) under the logo. */
static void show_loading(void)
{
    char message[80] = "";
    if (!cine_text_open("OPENING", "MESSAGES") && cine_text_get())
        snprintf(message, sizeof message, "%s", cine_text_line());
    cine_text_close();
    int width = cine_font_string_width(&o.font_inter, message, 0) - 1;
    cine_font_write(&o.scr_work, &o.font_inter, message, 160 - (width >> 1), 188, 0);
    cine_screen_update(&o.scr_work, 0, 0, 0, 0, 320, 200);
}

/* The keys: Enter, Escape, the space bar and the mouse's buttons stop (see the top), + = and - _
 * change the pace. */
static void get_input(void)
{
    int mouse;
    int key = cine_input(&mouse);
    if (!key)
        return;
    if (key >= 'a' && key <= 'z')
        key -= 0x20;
    switch (key) {
    case '-':
    case '_':
        o.pan_timing++;
        o.logo_timing++;
        return;
    case '+':
    case '=':
        o.pan_timing--;
        o.logo_timing--;
        return;
    case '\r':
    case 0x1b:
    case ' ':
    case KEY_ALT_Q:
    case KEY_ALT_X:
        break;
    default:
        return;
    }
    if (o.logo_going) {
        o.logo_going = 0;
        if (o.demo && !mouse) {
            o.to_game = 0;
            o.opening_going = 0;
            o.stop_early = 1;
        }
        return;
    }
    o.opening_going = 0;
    o.stop_early = 1;
    if (o.demo && !mouse)
        o.to_game = 0;
    if (key == KEY_ALT_X || key == KEY_ALT_Q)
        o.to_game = 0;
    if (!o.to_game)
        return;
    jump_to_logo();
    show_loading();
}

static void open_loop(void)
{
    o.pan_x = PAN_START;
    get_map();
    o.update = UPDATE_PALETTE | UPDATE_CREDITS | UPDATE_MAP;
    do {
        o.game_clock = cine_timer_read();
        credit_loop();
        if (o.anim_frame < ANIM_FRAME_SHIP_FIRST) {
            ship_move();
            anim_loop();
        } else {
            anim_loop();
            ship_move();
        }
        pan();
        perform_update();
        get_input();
    } while (o.opening_going);
}

/* ---- the MicroProse logo ---- */

static void apply_fade_in(void)
{
    for (int i = 0; i < 768; i++) {
        int v = o.pal[i] + o.increments[i];
        o.pal[i] = (uint8_t)(v > o.palette[i] ? o.palette[i] : v);
    }
}

static void apply_fade_out(void)
{
    for (int i = 0; i < 768; i++)
        o.pal[i] = o.pal[i] >= o.increments[i] ? (uint8_t)(o.pal[i] - o.increments[i]) : 0;
}

/* A step of the logo's fade each tick of the 600 Hz count (17 steps, in or out). */
static void fade_loop(void)
{
    if (o.fade_count > 16)
        return;
    uint32_t now = cine_timer_read_600();
    if ((int32_t)(now - o.fade_clock) < 1)
        return;
    if (o.logo_frame >= LOGO_FADE_OUT)
        apply_fade_out();
    else
        apply_fade_in();
    cine_set_palette(o.pal);
    o.fade_count++;
    o.fade_clock = now;
}

/* A rectangle [x, x + width) x [y, y + height). */
typedef struct {
    int x, y, width, height;
} Rect;

static void do_logo(void)
{
    const CineFrame *l = &o.logo.frames[o.logo_sprite];
    int logo_x = l->x - (l->width >> 1), logo_y = l->y - l->height + 23;
    Rect logo_area = {logo_x - 8, 22, l->width + 16, l->height + 16};
    int name_shown = o.logo_frame >= LOGO_NAME_FROM, name_done = 0;
    if (o.name_sprite > o.logo_name.count) {
        o.name_sprite = o.logo_name.count;
        name_done = 1;
    }
    const CineFrame *n = &o.logo_name.frames[o.name_sprite];
    int name_x = n->x - (n->width >> 1), name_y = n->y - n->height + 23;
    Rect name_area = {name_x - 8, name_y - 8, n->width + 16, n->height + 16};
    cine_rect_fill(&o.scr_work, logo_area.x, logo_area.y, logo_area.width, logo_area.height, 0);
    if (name_shown && !name_done)
        cine_rect_fill(&o.scr_work, name_area.x, name_area.y, name_area.width, name_area.height, 0);
    if (name_shown)
        cine_sprite_draw(&o.scr_work, &o.logo_name, o.name_sprite, name_x, name_y);
    cine_sprite_draw(&o.scr_work, &o.logo, o.logo_sprite, logo_x, logo_y);
    Rect a = logo_area;
    if (name_shown && !name_done) {
        cine_screen_update(&o.scr_work, a.x, a.y, a.x, a.y, a.width, a.height);
        a = name_area;
    } else if (name_shown) {
        /* both, as one rectangle */
        int top = name_area.y < logo_area.y ? name_area.y : logo_area.y;
        int right = name_area.x + name_area.width - 1, logo_right = logo_area.x + logo_area.width - 1;
        if (right < logo_right)
            right = logo_right;
        int bottom = name_area.y + name_area.height - 1, logo_bottom = logo_area.y + logo_area.height - 1;
        if (bottom < logo_bottom)
            bottom = logo_bottom;
        int left = name_area.x < logo_area.x ? name_area.x : logo_area.x;
        a.x = left;
        a.y = top;
        a.width = right - left + 1;
        a.height = bottom - top + 1;
    }
    cine_screen_update(&o.scr_work, a.x, a.y, a.x, a.y, a.width, a.height);
    if (++o.logo_sprite > o.logo.count)
        o.logo_sprite = 1;
    if (name_shown)
        o.name_sprite++;
}

static void logo_loop(void)
{
    if ((int32_t)(o.game_clock - o.logo_clock) < o.logo_timing)
        return;
    o.logo_frame++;
    do_logo();
    if (o.logo_frame == o.fade_up_start)
        o.fade_count = 0;
    if (o.logo_frame == LOGO_FADE_OUT) {
        o.fade_count = 0;
        memcpy(o.pal, o.palette, sizeof o.pal);
    }
    if (o.logo_frame > LOGO_END)
        o.logo_going = 0;
    o.logo_clock = o.game_clock;
}

static void open_logo(void)
{
    memset(o.pal, 0, sizeof o.pal);
    cine_fade_increments(o.palette, o.increments, 4);
    cine_buffer_fill(&o.scr_work, 0);
    do {
        o.game_clock = cine_timer_read();
        logo_loop();
        fade_loop();
        get_input();
    } while (o.logo_going);
}

/* ---- the video (video.h) in place of the logo and the voyage ---- */

static const char *const anim_names[10] = {"OPENWND1", "OPENSUN", "OPENMON1", "OPENWND2", "OPENMON2",
                                           "OPENMON3", "OPENFISH", "OPENGUY", "OPENLOGO", "OPENBONK"};

/* Played; a key stops it as it stops the voyage (in a demonstration, back to DOS; Alt-Q, Alt-X too).
 * Then, on to the game, the screen the game keeps under its menu ("viceroy -o") as a skip leaves
 * it, from what there is of the voyage's files (the pack has the coast, its border and the logo):
 * the game's logo over the coast's left end, "Loading Game..." under it when a key stopped the
 * video. Missing files leave their part black (and are not the program's failure). */
static void opening_video(CineVideo *video)
{
    int mouse;
    int key = cine_video_play(video, &mouse);
    if (key) {
        o.stop_early = 1;
        if ((o.demo && !mouse) || key == KEY_ALT_X || key == KEY_ALT_Q)
            o.to_game = 0;
    }
    if (!o.to_game)
        return;
    int exit_value = o.exit_value;
    load_ship_path();
    load_credits();
    load_anims();
    o.exit_value = exit_value;
    if (!cine_buffer_init(&o.scr_orig, PANORAMA_WIDTH, MAP_HEIGHT) ||
        cine_picture_load("OPENING", &o.scr_orig, 0, o.palette))
        return;
    cine_buffer_fill(&o.scr_work, 0);
    cine_buffer_view(&o.scr_map, &o.scr_work, MAP_TOP, 320, MAP_HEIGHT);
    cine_picture_load("OPENBORD", &o.scr_work, 0, NULL);
    if (cine_buffer_init(&o.scr_orig2, 320, CREDITS_HEIGHT))
        cine_rect_copy(&o.scr_orig2, 0, 0, &o.scr_work, 0, CREDITS_TOP, 320, CREDITS_HEIGHT);
    cine_series_load("OPENSHIP", &o.shipsprite, NULL);
    for (int i = 0; i < 3; i++) {
        char name[16];
        snprintf(name, sizeof name, "OPENCRD%d", i + 1);
        cine_series_load(name, &o.creditsprite[i], NULL);
    }
    for (int i = 0; i < 10; i++)
        cine_series_load(anim_names[i], &o.animsprite[i], NULL);
    cine_set_palette(o.palette);
    if (!jump_to_logo()) {
        o.pan_x = 0;
        get_map();
        o.update = UPDATE_FADE_IN;
        perform_update();
    }
    if (key)
        show_loading();
}

/* ---- the program ---- */

static void flag_parse(const CineOption *option)
{
    switch (option->letter) {
    case 'C':
        if (option->has_value)
            o.sound_card = 'N';
        break;
    case 'D':
        o.demo = o.to_game = 1;
        if (option->has_value) {
            /* a new demonstration: its saved game deleted */
            static const char save[] = "COLONY05.SAV";
            uint16_t at = (uint16_t)(SP - 0x100);
            for (size_t i = 0; i < sizeof save; i++)
                WB(SS, (uint16_t)(at + i), (uint8_t)save[i]);
            DS = SS;
            DX = at;
            AH = 0x41;
            cpu_int(0x21);
        }
        break;
    case 'F': o.show_frame = 1; break;
    case 'G': o.to_game = 1; break;
    case 'L': o.sound_local = 1; break;
    case 'M': break;    /* (the free memory: not shown) */
    case 'O': o.from_game = 1; break;
    case 'P':
        snprintf(o.path, sizeof o.path, "%s", option->has_value ? option->value : "");
        o.special_path = 1;
        break;
    default: break;
    }
}

static void free_all(void)
{
    cine_series_free(&o.logo);
    cine_series_free(&o.logo_name);
    cine_series_free(&o.shipsprite);
    for (int i = 0; i < 3; i++)
        cine_series_free(&o.creditsprite[i]);
    for (int i = 0; i < 10; i++)
        cine_series_free(&o.animsprite[i]);
    cine_font_free(&o.font_inter);
    cine_buffer_free(&o.scr_work);
    cine_buffer_free(&o.scr_orig);
    cine_buffer_free(&o.scr_orig2);
}

/* opening(): the files, the screen, the sound, the logo, the voyage (or the video in their place);
 * then the game. */
static void opening(char *next, size_t size)
{
    CineVideo *video = cine_video_open("OPENING");
    if (!video && (!load_ship_path() || !load_credits() || !load_anims()))
        goto end;
    cine_timer_install();
    if (!o.from_game) {
        AX = 0x13;
        cpu_int(0x10);
    }
    cine_mouse_init();
    memset(o.palette, 0, sizeof o.palette);
    cine_set_palette(o.palette);
    if (!cine_buffer_init(&o.scr_work, 320, 200)) {
        o.exit_value = 3;
        goto end;
    }
    cine_font_load("FONTINTR", &o.font_inter);
    cine_font_set_colors(0xff, 0xfe, 0xfd, 0);
    cine_sound_load(o.sound_card, &o.sound, o.sound_local);
    if (!cine_sound_loaded())
        o.fade_up_start = 1;
    if (!cine_video_has_sound(video))   /* (a video with sound of its own: that alone) */
        cine_sound_play(MUSIC_OPENING);
    if (video) {
        opening_video(video);
        goto end;
    }
    if (cine_series_load("MPSLOGO", &o.logo, o.palette) || cine_series_load("MPSNAME", &o.logo_name, NULL)) {
        o.exit_value = 0x14d;
        goto end;
    }
    open_logo();
    if (!o.opening_going)
        goto end;
    cine_series_free(&o.logo);
    cine_series_free(&o.logo_name);
    if (!cine_buffer_init(&o.scr_orig, PANORAMA_WIDTH, MAP_HEIGHT)) {
        o.exit_value = 1;
        goto end;
    }
    if (cine_picture_load("OPENING", &o.scr_orig, 0, o.palette)) {
        o.exit_value = 2;
        goto end;
    }
    cine_buffer_fill(&o.scr_work, 0);
    cine_screen_update(&o.scr_work, 0, 0, 0, 0, 320, 200);
    cine_buffer_view(&o.scr_map, &o.scr_work, MAP_TOP, 320, MAP_HEIGHT);
    if (cine_picture_load("OPENBORD", &o.scr_work, 0, NULL)) {
        o.exit_value = 4;
        goto end;
    }
    if (!cine_buffer_init(&o.scr_orig2, 320, CREDITS_HEIGHT)) {
        o.exit_value = 5;
        goto end;
    }
    cine_rect_copy(&o.scr_orig2, 0, 0, &o.scr_work, 0, CREDITS_TOP, 320, CREDITS_HEIGHT);
    if (cine_series_load("OPENSHIP", &o.shipsprite, NULL)) {
        o.exit_value = 6;
        goto end;
    }
    for (int i = 0; i < 3; i++) {
        char name[16];
        snprintf(name, sizeof name, "OPENCRD%d", i + 1);
        if (cine_series_load(name, &o.creditsprite[i], NULL)) {
            o.exit_value = 7 + i;
            goto end;
        }
    }
    for (int i = 0; i < 10; i++)
        cine_series_load(anim_names[i], &o.animsprite[i], NULL);
    open_loop();
end:
    cine_sound_queue(1);
    if (!o.to_game && !o.stop_early)
        cine_fade_to_black(o.palette, 0);
    if (o.to_game)
        for (int waited = 0; waited < 32000 && cine_sound_queue(8); waited++)
            ;
    cine_sound_unload();
    if (!o.to_game) {
        AX = 3;
        cpu_int(0x10);
    }
    cine_timer_remove();
    free_all();
    cine_video_close(video);
    next[0] = 0;
    /* -o: the game keeps the screen the opening leaves (mode 13h, its palette, the logo over the
     * coast) and does not set the mode again. An opening that failed (its files missing: the free
     * asset pack has no PATH.DAT; the exit value says which) may have set up no screen at all, so
     * then the game starts as without the opening: without -o, setting its own (else it draws in
     * the text mode, and nothing is shown). */
    if (o.to_game) {
        char flags[8];
        snprintf(flags, sizeof flags, "%s%s%s", o.exit_value ? "" : "o", o.demo ? "d" : "", o.sound_local ? "l" : "");
        snprintf(next, size, "viceroy%s%s%s%s", flags[0] ? " -" : "", flags, o.special_path ? " -p:" : "",
                 o.special_path ? o.path : "");
    }
}

int play_opening(const char *arguments, char *next, size_t size)
{
    memset(&o, 0, sizeof o);
    o.pan_timing = 8;
    o.logo_timing = 6;
    o.ship_at = -1;
    o.ship_wave = 1;
    o.fade_count = 0xff;
    o.fade_up_start = 0x20;
    o.logo_going = o.opening_going = 1;
    o.logo_sprite = o.name_sprite = 1;
    cine_program_begin();
    cine_config_read(&o.sound);
    o.sound_card = cine_sound_letter(o.sound.board_type);
    CineOption options[32];
    int count = cine_parse_options(arguments, options, 32);
    for (int i = 0; i < count; i++)
        flag_parse(&options[i]);
    opening(next, size);
    if (o.exit_value)
        fprintf(stderr, "recol: the opening: exit value %d\n", o.exit_value);
    return 0;
}
