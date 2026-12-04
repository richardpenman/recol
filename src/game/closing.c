/* CLOSING.EXE, the end of a won game, in C: reconstructed from the program (its module
 * closing.obj, 3 KB of Microsoft C; the names are its own, from its debugging information), on the
 * MADS library of src/game/cinematics.c.
 *
 * VICEROY.EXE runs it when the player has won the war of independence ("closing -gok[l]
 * [-p:path]", program_run_closing, after saving the game as COLONY10.SAV); without -k it does
 * nothing. It shows CLOS-BKG.PIK (the celebration in the town) with the animations of
 * CLOSING.TXT's @CLOSING over it, each repeating (a delay of frames between two showings of the
 * rock, the hat): the fireworks (CLOS-FWK.SS, a sound at four of their pictures), the Liberty
 * Bell, the rock, the hat (thrown in the air, with its sound), the lady, the man, the soldiers;
 * the music (the driver's command 0x3d), until frame 390 of 6 ticks of the 60 Hz clock (about 38
 * seconds). Enter, Escape or the space bar end it sooner (Alt-X, Alt-Q: without going back to the
 * game); + and - change its pace. Then VICEROY.EXE again ("viceroy -ow": the game reloaded from
 * COLONY10.SAV, the score shown).
 *
 * play_ending runs it on the emulated PC (src/dos/programs.c) and gives the command it chains to.
 * Not done: -m (the free memory: there is no DOS memory to report).
 *
 * In the standalone build a video (video.h: video/CLOSING.MPG) may take the animation's place. */
#include <stdio.h>
#include <string.h>

#include "cinematics.h"
#include "dos/cpu.h"
#include "dos/machine.h"
#include "programs.h"
#include "video.h"

enum {
    MAX_ANIMS = 15, SERIES = 7,
    SERIES_HAT = 0, SERIES_FIREWORKS = 4,
    UPDATE_PALETTE = 1, UPDATE_MAP = 4, UPDATE_FADE_IN = 8,
    MUSIC_CLOSING = 0x3d, SOUND_FIREWORK = 0x59, SOUND_HAT = 0x5a,
    KEY_ALT_Q = 0x110, KEY_ALT_X = 0x12d,
};

typedef struct {
    int16_t series, frame, repeats, base_x, delay, active, sprite;
} Anim;

static struct {
    int to_game, from_game, show_frame, sound_local, special_path, secret;
    char path[80];
    char sound_card;
    CineSoundConfig sound;
    int exit_value;
    int16_t anims_count;
    Anim anim[MAX_ANIMS + 1];
    int16_t anim_timing, anim_frame, opening_going, stop_early, update;
    uint32_t game_clock, anim_clock;
    CineBuffer scr_work, scr_orig;
    CineSeries animsprite[SERIES];
    CineFont font_inter;
    uint8_t palette[768];
} c;

static int load_anims(void)
{
    if (cine_text_open("CLOSING", "CLOSING")) {
        c.exit_value = 702;
        return 0;
    }
    Anim a;
    do {
        cine_text_get();
        a.series = (int16_t)cine_text_item_number();
        a.frame = (int16_t)cine_text_item_number();
        a.repeats = (int16_t)cine_text_item_number();
        a.base_x = (int16_t)cine_text_item_number();
        a.delay = (int16_t)cine_text_item_number();
        a.active = a.sprite = 0;
        if (a.frame && c.anims_count < MAX_ANIMS)
            c.anim[c.anims_count++] = a;
    } while (a.frame);
    cine_text_close();
    return c.anims_count;
}

/* get_map: the background back on the whole work buffer. */
static void get_map(void) { cine_rect_copy(&c.scr_work, 0, 0, &c.scr_orig, 0, 0, 320, 200); }

static void perform_update(void)
{
    if (c.update & UPDATE_FADE_IN) {
        cine_dissolve(&c.scr_work, 8);
    } else {
        if (c.update & UPDATE_PALETTE)
            cine_set_palette(c.palette);
        cine_screen_update(&c.scr_work, 0, 0, 0, 0, 320, 200);
    }
    c.update = 0;
}

static int do_anims(void)
{
    int drew = 0;
    get_map();
    for (int i = 0; i < c.anims_count; i++) {
        Anim *a = &c.anim[i];
        if (!a->active)
            continue;
        if (a->sprite && a->series >= 0 && a->series < SERIES && a->sprite <= c.animsprite[a->series].count) {
            const CineFrame *f = &c.animsprite[a->series].frames[a->sprite];
            cine_sprite_draw(&c.scr_work, &c.animsprite[a->series], a->sprite, a->base_x + f->x - (f->width >> 1),
                             f->y - f->height + 1);
            drew = 1;
        }
        if (a->series == SERIES_HAT && a->sprite == 1)
            cine_sound_play(SOUND_HAT);
    }
    if (c.show_frame) {
        char number[16];
        snprintf(number, sizeof number, "%d", c.anim_frame);
        cine_font_set_colors(0xff, 0x0f, 0x0f, 0x0f);
        cine_font_write(&c.scr_work, &c.font_inter, number, 5, 5, 1);
    }
    return drew;
}

static void anim_loop(void)
{
    if ((int32_t)(c.game_clock - c.anim_clock) < c.anim_timing)
        return;
    c.anim_frame++;
    for (int i = 0; i < c.anims_count; i++) {
        Anim *a = &c.anim[i];
        if (!a->active && a->frame == c.anim_frame) {
            if (a->series < 0)
                c.opening_going = 0;    /* the end */
            else
                a->active = 1;
        }
        if (!a->active || a->series < 0 || a->series >= SERIES)
            continue;
        int16_t count = c.animsprite[a->series].count;
        if (a->series == SERIES_FIREWORKS &&
            (a->sprite == 1 || a->sprite == 0x1b || a->sprite == 0x25 || a->sprite == 0x2a))
            cine_sound_play(SOUND_FIREWORK);
        if (++a->sprite <= count)
            continue;
        if (a->repeats == 0) {
            a->sprite = count;
            continue;
        }
        if (a->repeats > 0)
            a->repeats--;
        a->sprite = 1;
        if (a->repeats == 0) {
            a->active = 0;
        } else if (a->delay) {
            /* again after the delay */
            a->active = 0;
            a->frame = (int16_t)(a->delay + c.anim_frame);
        }
    }
    if (do_anims())
        c.update |= UPDATE_MAP;
    c.anim_clock = c.game_clock;
}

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
        c.anim_timing++;
        break;
    case '+':
    case '=':
        c.anim_timing--;
        break;
    case '\r':
    case 0x1b:
    case ' ':
    case KEY_ALT_Q:
    case KEY_ALT_X:
        c.opening_going = 0;
        c.stop_early = 1;
        if (key == KEY_ALT_X || key == KEY_ALT_Q)
            c.to_game = 0;
        break;
    default:
        break;
    }
}

static void open_loop(void)
{
    get_map();
    c.update = UPDATE_PALETTE | 2 | UPDATE_MAP;
    do {
        c.game_clock = cine_timer_read();
        anim_loop();
        perform_update();
        get_input();
    } while (c.opening_going);
}

static void flag_parse(const CineOption *option)
{
    switch (option->letter) {
    case 'C':
        if (option->has_value)
            c.sound_card = 'N';
        break;
    case 'F': c.show_frame = 1; break;
    case 'G': c.to_game = 1; break;
    case 'K': c.secret = 1; break;
    case 'L': c.sound_local = 1; break;
    case 'O': c.from_game = 1; break;
    case 'P':
        snprintf(c.path, sizeof c.path, "%s", option->has_value ? option->value : "");
        c.special_path = 1;
        break;
    default: break;
    }
}

/* The video (video.h) in place of the celebration: a key stops it as it stops the animation. */
static void closing_video(CineVideo *video)
{
    int mouse;
    int key = cine_video_play(video, &mouse);
    if (key) {
        c.stop_early = 1;
        if (key == KEY_ALT_X || key == KEY_ALT_Q)
            c.to_game = 0;
    }
}

static void closing(char *next, size_t size)
{
    static const char *const names[SERIES] = {"CLOS-HAT", "CLOS-LDY", "CLOS-MAN", "CLOS-MIL",
                                              "CLOS-FWK", "CLOS-ROC", "CLOS-BEL"};
    CineVideo *video = cine_video_open("CLOSING");
    if (!video && !load_anims())
        goto end;
    cine_timer_install();
    if (!c.from_game) {
        AX = 0x13;
        cpu_int(0x10);
    }
    cine_mouse_init();
    memset(c.palette, 0, sizeof c.palette);
    cine_set_palette(c.palette);
    if (!cine_buffer_init(&c.scr_work, 320, 200)) {
        c.exit_value = 3;
        goto end;
    }
    cine_font_load("FONTINTR", &c.font_inter);
    cine_font_set_colors(0xff, 0xfe, 0xfd, 0);
    cine_sound_load(c.sound_card, &c.sound, c.sound_local);
    if (!cine_video_has_sound(video))   /* (a video with sound of its own: that alone) */
        cine_sound_play(MUSIC_CLOSING);
    if (video) {
        closing_video(video);
        goto end;
    }
    if (!cine_buffer_init(&c.scr_orig, 320, 200)) {
        c.exit_value = 1;
        goto end;
    }
    if (cine_picture_load("CLOS-BKG", &c.scr_orig, 0, c.palette)) {
        c.exit_value = 2;
        goto end;
    }
    cine_buffer_fill(&c.scr_work, 0);
    cine_screen_update(&c.scr_work, 0, 0, 0, 0, 320, 200);
    cine_rect_copy(&c.scr_work, 0, 0, &c.scr_orig, 0, 0, 320, 200);
    for (int i = 0; i < SERIES; i++)
        cine_series_load(names[i], &c.animsprite[i], NULL);
    open_loop();
end:
    if (cine_sound_loaded()) {
        cine_sound_queue(1);
        if (!c.to_game && !c.stop_early)
            cine_fade_to_black(c.palette, 0);
        if (c.to_game)
            for (int waited = 0; waited < 32000 && cine_sound_queue(8); waited++)
                ;
        cine_sound_unload();
    }
    if (!c.to_game) {
        AX = 3;
        cpu_int(0x10);
    }
    cine_timer_remove();
    for (int i = 0; i < SERIES; i++)
        cine_series_free(&c.animsprite[i]);
    cine_font_free(&c.font_inter);
    cine_buffer_free(&c.scr_work);
    cine_buffer_free(&c.scr_orig);
    cine_video_close(video);
    next[0] = 0;
    if (c.to_game)
        snprintf(next, size, "viceroy -ow%s%s%s", c.sound_local ? "l" : "", c.special_path ? " -p:" : "",
                 c.special_path ? c.path : "");
}

int play_ending(const char *arguments, char *next, size_t size)
{
    memset(&c, 0, sizeof c);
    c.anim_timing = 6;
    c.opening_going = 1;
    next[0] = 0;
    cine_program_begin();
    cine_config_read(&c.sound);
    c.sound_card = cine_sound_letter(c.sound.board_type);
    CineOption options[32];
    int count = cine_parse_options(arguments, options, 32);
    for (int i = 0; i < count; i++)
        flag_parse(&options[i]);
    if (c.secret)
        closing(next, size);
    if (c.exit_value)
        fprintf(stderr, "recol: the ending: exit value %d\n", c.exit_value);
    return 0;
}
