/* The game's mouse pointer shown as the system's (normal play: docs/HD.md, "The pointer").
 *
 * The game draws its pointer itself (mouse.c: into the 320 x 200 picture, with a save-under; in
 * the map mode on the display as it is presented: widescreen.c). In normal play the system's
 * pointer takes its place everywhere in the window, over the picture and beside it alike: at each
 * present its shape (the pointer's image, with its HD art), hot spot and whether the game shows it
 * are given to the platform (plat_set_system_pointer), which makes a system cursor of it at the
 * window's scale; the game's own drawing leaves the picture as it is under the pointer.
 *
 * Not in the runs that check the replacements against the original (RECOL_VERIFY, RECOL_ORIGINAL,
 * RECOL_DOS_PROGRAM: the pointer drawn as the original draws it, every byte), nor with
 * RECOL_POINTER=drawn (the drawn pointer, as before), nor where the platform cannot show one that
 * large (a browser's limit): the drawn pointer then. */
#ifndef RECOL_SYSTEM_POINTER_H
#define RECOL_SYSTEM_POINTER_H

#include <stdint.h>

/* Whether the system's pointer shows the game's now (the game's drawing leaves it out). */
int system_pointer_on(void);
/* The program's data segment (the pointer's state is in it): mouse_initialize. */
void system_pointer_data_segment(uint16_t ds);
/* At each present (src/dos/bios.c): the pointer's shape, hot spot and visibility given to the
 * platform; `shown` 0 when no pointer can be (not mode 0x13, a video playing). */
void system_pointer_present(int shown);

#endif
