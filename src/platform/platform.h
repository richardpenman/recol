/* The machine the game runs on: what Colonization asked of DOS and the PC (VGA mode 13h,
 * the mouse driver, the keyboard, the timer, files), implemented over SDL2. */
#ifndef RECOL_PLATFORM_H
#define RECOL_PLATFORM_H

#include <stdint.h>
#include <stdio.h>

#define SCREEN_W 320
#define SCREEN_H 200

/* Start up: open the window, find the game's files in game_dir. 0 on success. */
int plat_init(const char *game_dir, int scale);
/* The folder the program is in (ends with a separator), or "" if unknown. */
const char *plat_base_path(void);
/* The player's own data folder (SDL's preference path, made if needed), or NULL. */
const char *plat_data_path(void);
/* Show a message to the player (a dialog box where there is a desktop). */
void plat_message(const char *title, const char *text);

/* Only set the game folder (tools and tests: no window). */
int plat_init_files_only(const char *game_dir);
void plat_shutdown(void);

/* The VGA screen: 320x200 bytes, and the DAC palette (256 x RGB, 8 bits per component). */
uint8_t *plat_screen(void);
void plat_set_palette(const uint8_t rgb[768]);
/* Show the screen as it is now. */
void plat_present(void);

/* The resizable screen (on unless RECOL_RESIZABLE=0): the game's screen is the window's size
 * over a whole number of window pixels per game pixel (the scale), so that pixels stay square and
 * sharp; RECOL_SCREEN=WxH forces its size. Off, the 320x200 screen is shown at 4:3 (plat_screen,
 * plat_present). */
int plat_resizable(void);
/* Resize the window to a game screen of width x height (scripts: `screen WxH`). */
void plat_set_screen_size(int width, int height);
/* The game's screen size now (at least 320x200). */
void plat_screen_size(int *width, int *height);
/* Show an indexed picture (the palette of plat_set_palette), centred in the window at the scale;
 * the mouse position (plat_mouse) is then given in its pixels. */
void plat_present_indexed(const uint8_t *pixels, int width, int height);
/* The same picture as the last one shown except (perhaps) in rows top to bottom: only those are
 * looked at (all of them when the picture's size, the palette or the window changed). */
void plat_present_indexed_rows(const uint8_t *pixels, int width, int height, int top, int bottom);

/* The HD layer (src/game/hd.c): its full-colour frame (width x height game pixels at n x: rows of
 * width * n colours 0xAARRGGBB) shown as plat_present_indexed_rows shows the 8-bit one (`indexed`,
 * the frame it stands for: kept for the screenshots); only the game rows top to bottom changed
 * since the last one (none when top > bottom). */
void plat_present_hd(const uint32_t *rgba, int n, const uint8_t *indexed, int width, int height, int top, int bottom);
/* The same for a picture of its own (a video's frame, 320 x 200 game pixels): the game's pointer
 * is not in it, so it is never taken out of it (as plat_present_hd does while the mouse is outside
 * the picture). */
void plat_present_hd_picture(const uint32_t *rgba, int n, const uint8_t *indexed);
/* HD art (`relative` to hd/, e.g. "sprites/PHYS0/000.png"): from custom/hd, $RECOL_HD_ART, then the
 * pack's hd/; RGBA pixels (malloc'd), or NULL. plat_hd_exists: whether that file or folder is in
 * one of them. */
uint8_t *plat_load_hd_rgba(const char *relative, int *width, int *height);
int plat_hd_exists(const char *relative);

/* Where the game drew the mouse pointer into the 320x200 picture (x, y, w, h in its pixels; w 0:
 * none) and the pixels it covers (rows of `stride` bytes): the background carried on past the
 * picture's edges (a 320x200 screen in a window of another shape) takes those instead, so the
 * pointer is not repeated there. */
void plat_set_pointer_cover(int x, int y, int w, int h, const uint8_t *under, int stride);
/* The same for the HD frame (plat_present_hd): the HD pixels under the pointer, (w * n) x (h * n)
 * colours 0xAARRGGBB in rows of w * n, at x, y (game pixels); rgba NULL: none (the save-under's
 * colour numbers enlarged stand in). Given before each plat_present_hd. */
void plat_set_hd_pointer_cover(const uint32_t *rgba, int n, int x, int y, int w, int h);

/* The game's pointer shown as the system's (normal play: src/game/system_pointer.c): its image,
 * (16 n) x (16 n) colours 0xAARRGGBB with straight alpha (0 transparent), its hot spot (game
 * pixels in the 16 x 16) and whether the game shows it. Given at each present: the platform makes a
 * system cursor of it at the picture's scale in the window (kept per shape and size) and shows it
 * over the whole window while the game shows its pointer, nowhere while it hides it. Once given, the
 * game's drawn pointer is no more covered (plat_set_pointer_cover) nor the system's hidden over the
 * picture. */
void plat_set_system_pointer(const uint32_t *argb, int n, int hot_x, int hot_y, int visible);
/* Whether such a pointer at the window's scale is one the system can show (a browser's are at most
 * 128 x 128): else the game's is drawn as before. */
int plat_system_pointer_fits(void);
/* Tests: the system's pointer as shown: whether it is in use and visible, its size and hot spot
 * (the system's pixels), a hash of its pixels and of the image it was made from, the game's hot
 * spot. */
typedef struct {
    int active, visible, width, height, hot_x, hot_y, game_hot_x, game_hot_y, n;
    uint32_t pixels_hash, image_hash;
} PlatPointerState;
void plat_system_pointer_state(PlatPointerState *state);
/* Tests: the image last given (plat_set_system_pointer) saved as a 32-bit BMP; -1 if none. */
int plat_save_system_pointer(const char *path);

/* Development timing (RECOL_PROFILE set): the time between plat_profile_start and
 * plat_profile_stop is added up under the name (a string literal), and the sums are listed on
 * stderr at the end. Without RECOL_PROFILE they do nothing. */
uint64_t plat_profile_start(void);
void plat_profile_stop(const char *name, uint64_t start);

/* Input. */
enum {
    KEY_NONE = 0,
    KEY_ESCAPE = 27,
    KEY_ENTER = 13,
    KEY_LEFT = 0x14B,
    KEY_RIGHT = 0x14D,
    KEY_UP = 0x148,
    KEY_DOWN = 0x150,
    KEY_QUIT = 0x1FF /* the window was closed */
};
/* Process pending events and yield to the host (the browser, on the web). */
void plat_poll(void);
/* The scripts' `window_mouse X Y` (tests): the system's mouse moved to (X, Y) of the window's
 * pixels, as a real move there (beside a 320x200 picture: outside it). */
void plat_window_mouse(int x, int y);
/* Next key from the keyboard buffer, or KEY_NONE. */
int plat_key(void);
/* Next PC keyboard scan code (set 1, without the release bit) and whether it was pressed or
 * released; -1 if none. Feeds the emulated keyboard controller. */
int plat_pc_scancode(int *down);
/* Mouse position in screen pixels (in the resizable screen, in the last picture shown's) and
 * buttons (bit 0 left, bit 1 right). */
void plat_mouse(int *x, int *y, int *buttons);
/* Whether the mouse is over the window (when it has left, the game's own pointer isn't shown). */
int plat_pointer_in_window(void);
/* Whether the window has been closed. */
int plat_quit_requested(void);

/* Audio output: mono 16-bit samples at rate Hz. 0 on success. */
int plat_audio_open(int rate);
void plat_audio_queue(const int16_t *samples, int n);
/* Samples queued and not yet played. */
int plat_audio_queued(void);

/* Sound files played into the audio output (src/platform/sound_files.c: Ogg Vorbis through
 * stb_vorbis, or WAV PCM; any rate, mono or stereo, mixed to mono at the output's rate): a few
 * streams, each playing one file. src/game/files_driver.c plays the music and effects files with
 * them, src/dos/sound.c mixes them with the emulated cards. */
enum { PLAT_STREAMS = 6 };
/* Play the file on the stream (what played there stops), looping or once, at a volume (256: as
 * recorded). 0 if it could not be read. */
int plat_stream_play(int stream, const char *path, int loop, int volume);
/* Stop the stream: at once (fade_ms 0) or fading out. */
void plat_stream_stop(int stream, int fade_ms);
void plat_stream_pause(int stream, int paused);
/* Whether it plays (a paused stream does; a fading one until it is silent). */
int plat_stream_playing(int stream);
/* The streams' next n samples at rate Hz, added to buf (nothing when none plays; the fed stream's
 * too). */
void plat_streams_render(int32_t *buf, int n, int rate);
/* The fed stream: samples the program gives as it goes (a video's sound track: src/game/video.c),
 * mono at `rate` Hz (-1 to 1), played into the same output after those given before (silence
 * while none is waiting), at a volume (256: as given). plat_feed_samples takes what fits (about
 * 1.5 seconds may wait) and returns how many; plat_feed_waiting: those not played yet;
 * plat_feed_close stops it. 0 from plat_feed_open if the rate is not usable. */
int plat_feed_open(int rate, int volume);
int plat_feed_samples(const float *mono, int n);
int plat_feed_waiting(void);
void plat_feed_close(void);

/* Milliseconds since start. */
uint32_t plat_ticks(void);
/* Wait (yielding to the host) for ms milliseconds. */
void plat_delay(uint32_t ms);

/* Open a file of the game by its DOS name, in any case (the files' names are upper case). */
FILE *plat_open_game_file(const char *name, const char *mode);
/* The custom folder ($RECOL_CUSTOM, else "custom" in the game's folder): a file's path in it. */
int plat_find_custom_file(const char *name, char *path, size_t size);
/* Whether the game's folder (the player's Colonization: not the custom folder, FreeCol's files or
 * the pack; nothing when RECOL_CLASSIC=0) has the file. */
int plat_game_folder_has(const char *name);
/* A custom PNG (e.g. "sidebar/LOADGAME.png") as RGBA pixels (malloc'd), or NULL. */
uint8_t *plat_load_custom_rgba(const char *name, int *width, int *height);
/* The full-screen picture the game loaded last (e.g. "LOADGAME" for LOADGAME.PIK): the side art of a
 * 320x200 screen in a wider window is looked for under its name (custom/sidebar/NAME.png). */
void plat_set_screen_name(const char *name);
/* The game's own file (not the custom one: the game folder's, else the pack's), for reading. */
FILE *plat_open_original_file(const char *name);
/* A custom version of a game file, or NULL (src/platform/custom.c). */
FILE *custom_open(const char *name);
/* The free asset pack's folder ("" none), a file's path in it, and a game file made from its
 * sources (docs/ASSETS.md), or NULL. */
const char *plat_pack_dir(void);
/* FreeCol's files' folder (make freecol-assets; "" none), a layer between the game's folder and
 * the pack: plat_find_pack_file looks in it, then in the pack. */
const char *plat_freecol_dir(void);
int plat_find_pack_file(const char *name, char *path, size_t size);
/* The folders files are looked for in, first to last: the custom folder, the game's folder,
 * FreeCol's files, the pack (those there are). How many. */
int plat_layer_dirs(const char *dirs[4]);
/* A file that may arrive later: 1 if it is there, 0 while it is being fetched, -1 if it cannot be
 * had. In the browser, a file missing from the files but listed in its folder's remote.txt
 * ("FILE BYTES" lines: the music, tools/freecol_web.py) is fetched over HTTP from next to the page
 * (its path without the leading '/') by the first call, without waiting, and is there once a later
 * call answers 1; elsewhere a missing file is -1. */
int plat_file_fetch(const char *path);
FILE *pack_open(const char *name);
/* Read a whole game file into memory (malloc'd); NULL if missing. */
uint8_t *plat_load_game_file(const char *name, size_t *size);

/* Delete / rename a file of the game folder. 0 on success. */
int plat_remove_game_file(const char *name);
int plat_rename_game_file(const char *from, const char *to);

/* Names of the game's files ending in ext (e.g. ".PIK"; "" for all), upper case, sorted. Returns how many
 * (at most max); each name up to 15 characters. */
int plat_list_game_files(const char *ext, char (*names)[16], int max);

/* Write the screen as it is now to a BMP file. 0 on success. */
int plat_save_screenshot(const char *path);

#endif
