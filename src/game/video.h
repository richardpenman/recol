/* The opening's and the ending's videos (docs/ASSETS.md, "The opening and the ending: video"):
 * video/OPENING.MPG and video/CLOSING.MPG (MPEG-1 video, MP2 sound), played by OPENING.EXE's and
 * CLOSING.EXE's reconstructions (src/game/opening.c, closing.c) in place of their animations, with
 * pl_mpeg (src/third_party/pl_mpeg.h, MIT).
 *
 * Only the standalone builds (the normal play: native and the browser's) play them; the builds that
 * run the original's code, whose checks compare the animations with the originals', never do (no
 * video is ever found there).
 *
 * Which file: in the custom folder's video/ always; in the pack's (or FreeCol's files' layer) when
 * the game's folder lacks the program's classic animation (the player without Colonization: with it
 * the classic animation plays, as docs/ASSETS.md says). RECOL_VIDEO=0 plays none; RECOL_VIDEO=1
 * plays the pack's even with the classic animation. NAME-L.MPG (640 x 400, the wide window's) is
 * taken before NAME.MPG when the HD renderer draws at 2x or more (RECOL_HD, 4 by default). */
#ifndef RECOL_VIDEO_H
#define RECOL_VIDEO_H

typedef struct CineVideo CineVideo;

/* The video in place of NAME's animation ("OPENING", "CLOSING"), opened, or NULL: none (or not a
 * video pl_mpeg can play). */
CineVideo *cine_video_open(const char *name);
/* Whether its sound track has sound (not silence, nor none): then the program's music is not
 * started, the video's sound plays alone. */
int cine_video_has_sound(const CineVideo *video);
/* Played: its frames shown in place of the screen (through the HD renderer's frame, full colour,
 * scaled to the window: hd_present_picture), its sound into the game's audio output (the fed
 * stream, plat_feed_*), on the PC's clock (RECOL_VCLOCK's too), until its end or a key that stops
 * the original's animation: Enter, Escape, the space bar, Alt-Q, Alt-X (cine_input's codes) or a
 * mouse button (0x1b, *mouse 1). Returns that key, 0 when it played to its end. */
int cine_video_play(CineVideo *video, int *mouse);
void cine_video_close(CineVideo *video);
/* While a video plays, what the machine presents (src/dos/bios.c) is its frame: 1 when it showed it
 * (then the screen's picture is not shown), 0 when no video plays. */
int cine_video_present(void);

#endif
