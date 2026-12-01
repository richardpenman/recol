/* The part of the MADS engine's library that OPENING.EXE and CLOSING.EXE are built on (their
 * modules picture, sprite, buffer, font, mcga, video, timer, keys, mouse, sound, text, env), in
 * C for their reconstructions (src/game/opening.c, closing.c). The two programs run on the
 * emulated PC as the game does, between two runs of VICEROY.EXE (src/dos/programs.c), but their
 * pictures, sprites and fonts are in the host's memory: the screen is the VGA's memory, the
 * palette the DAC, the clock the PC's, the keys the BIOS's, the mouse its driver's, and the music
 * the game's own sound driver, loaded into the emulated memory as the originals load it.
 *
 * The library is the same one VICEROY.EXE has (its sprite drawing, text, rectangles: the same
 * code), so it follows src/game/draw.c where VICEROY.EXE's is reconstructed. */
#ifndef RECOL_CINEMATICS_H
#define RECOL_CINEMATICS_H

#include <stddef.h>
#include <stdint.h>

/* A buffer (the library's "buffer": a picture in memory, a row after the other). */
typedef struct {
    uint8_t *pixels;
    int16_t width, height;
    int owned;
} CineBuffer;

/* A sprite series (.SS) in memory: frames 1 to count (frame 0 unused), each with its place in the
 * artist's sheet (x, y), its size, and its pixels (MADS_TRANSPARENT where nothing is drawn). */
typedef struct {
    int16_t x, y, width, height;
    uint8_t *pixels;
} CineFrame;
typedef struct {
    int16_t count;
    CineFrame *frames;
} CineSeries;

/* A font (.FF) as the file has it. */
typedef struct {
    uint8_t *data;
    size_t size;
} CineFont;

/* CONFIG.COL: the sound card's settings, the seven words its first fourteen bytes hold. */
typedef struct {
    uint16_t address, board_type, irq, digitized_address, digitized_type, digitized_irq, digitized_dma;
} CineSoundConfig;

/* ---- the program around them ---- */
/* The emulated machine readied for a program in C (the memory given back to DOS but for a stack,
 * the interrupts on). */
void cine_program_begin(void);
/* The command line's options: the program's own letters (a '-' or '/' starts each argument,
 * every letter after it an option; "c:x", "p:path" take a value after a colon). */
typedef struct {
    char letter;    /* upper case */
    char value[80]; /* after ':', if there was one */
    int has_value;
} CineOption;
int cine_parse_options(const char *arguments, CineOption *options, int max);

/* ---- buffers, drawing ---- */
int cine_buffer_init(CineBuffer *buffer, int width, int height);
void cine_buffer_free(CineBuffer *buffer);
/* A buffer over rows of another (scr_map: the map's rows of the work buffer). */
void cine_buffer_view(CineBuffer *view, const CineBuffer *of, int y, int width, int height);
void cine_buffer_fill(CineBuffer *buffer, uint8_t colour);
/* buffer_rect_fill: clipped to the buffer. */
void cine_rect_fill(CineBuffer *buffer, int x, int y, int width, int height, uint8_t colour);
/* buffer_rect_copy_2 (VICEROY.EXE's surface_blit): from (from_x, from_y) to (to_x, to_y),
 * unclipped (the programs stay inside their buffers). */
void cine_rect_copy(CineBuffer *to, int to_x, int to_y, const CineBuffer *from, int from_x, int from_y, int width,
                    int height);
/* sprite_draw: the frame with its top left at (x, y), clipped to the buffer. */
void cine_sprite_draw(CineBuffer *buffer, const CineSeries *series, int frame, int x, int y);

/* ---- files ---- */
/* picture_load (palette NULL) and picture_load_2: a .PIK's pixels into the buffer (at its bottom
 * rows with `bottom`), its palette (6 bits) into `palette`. 0, or 1 when it could not. */
int cine_picture_load(const char *name, CineBuffer *buffer, int bottom, uint8_t *palette);
/* sprite_series_load: a .SS (its palette, 6 bits, into `palette` if not NULL). 0, or -1. */
int cine_series_load(const char *name, CineSeries *series, uint8_t *palette);
void cine_series_free(CineSeries *series);
int cine_font_load(const char *name, CineFont *font);
void cine_font_free(CineFont *font);
/* font_set_colors: the colours of the glyphs' pixel values 0-3 (0xff: transparent). */
void cine_font_set_colors(uint8_t value0, uint8_t value1, uint8_t value2, uint8_t value3);
int cine_font_string_width(const CineFont *font, const char *text, int spacing);
/* font_write: the text with its top left at (x, y). */
void cine_font_write(CineBuffer *buffer, const CineFont *font, const char *text, int x, int y, int spacing);
/* The text library on a .TXT file: open at the line after "@SECTION" (section NULL: at the
 * start; name NULL: the file already open), the next line, its next item (to the next comma) as a
 * number. */
int cine_text_open(const char *name, const char *section);
int cine_text_get(void);
const char *cine_text_line(void);
int cine_text_item_number(void);
void cine_text_close(void);
/* CONFIG.COL read (through DOS, as the game reads it: reCol's choice of music applies). */
void cine_config_read(CineSoundConfig *config);

/* ---- the screen and the palette ---- */
/* video_update: a rectangle of the buffer to the screen (mode 13h). */
void cine_screen_update(const CineBuffer *buffer, int from_x, int from_y, int to_x, int to_y, int width, int height);
/* mcga_setpal: the palette (768 bytes of 6 bits) to the DAC. */
void cine_set_palette(const uint8_t *palette);
/* video_fade: the buffer onto the screen a pixel at a time in a scattered order, `speed` (the
 * original's argument: 8 = 1,100 pixels a frame of the VGA's 70 Hz). */
void cine_dissolve(const CineBuffer *buffer, int speed);
/* fade_increments: what a step of a fade adds, an eighth (shift 3) or a sixteenth (4) of each
 * component, at least 1. */
void cine_fade_increments(const uint8_t *palette, uint8_t *increments, int shift);
/* fade_to_black: the palette in steps of an eighth to black, `delay` 600ths of a second apart. */
void cine_fade_to_black(uint8_t *palette, int delay);

/* ---- the clock ---- */
/* timer_install: the clock of 60 ticks a second (1960 counts of the PIT a tick of the
 * interrupt, 10 of them a tick of the clock) from now; its interrupt lets the sound driver play. */
void cine_timer_install(void);
void cine_timer_remove(void);
/* timer_read: the clock (the time passes: the interrupt's work done). */
uint32_t cine_timer_read(void);
uint32_t cine_timer_read_600(void);

/* ---- input ---- */
/* get_input's reading: a key (keys_get: the character, or 0x100 + the scan code), else 0x1b when
 * a mouse button is down (*mouse set). 0 when nothing. */
int cine_input(int *mouse);
void cine_mouse_init(void);

/* ---- sound ---- */
/* driver_load_sound_driver: "#SOUND.COL" (# the card's letter) loaded, linked and set up; the
 * timer's interrupt then lets it play. Whether one is loaded. */
int cine_sound_load(char letter, const CineSoundConfig *config, int local);
/* The card's letter (sound_get_letter), 'N' none. */
char cine_sound_letter(uint16_t board_type);
/* sound_queue: a command to the driver, its result. */
uint16_t cine_sound_queue(uint16_t command);
/* sound_play: the command if music / sound effects are on (they are). */
void cine_sound_play(uint16_t command);
/* driver_unload_sound_driver. */
void cine_sound_unload(void);
int cine_sound_loaded(void);

#endif
