/* The PC around the recompiled program: DOS, the BIOS, the VGA, the timer, keyboard and mouse,
 * implemented over the platform layer (src/platform). */
#ifndef RECOL_MACHINE_H
#define RECOL_MACHINE_H

#include <stddef.h>
#include <stdint.h>

/* Interrupt vectors not taken over by the program point at BIOS_SEG:n. */
#define BIOS_SEG 0xF000
#define PSP_SEG 0x0100
#define LOAD_SEG 0x0110   /* VICEROY.EXE's image: after the PSP */
#define ENV_SEG 0x00E0
/* EMS: the page frame (64 KB at the top of conventional memory) and the device int 67h points to */
#define EMS_FRAME_SEG 0x9000
#define EMS_DEVICE_SEG 0x0070

/* Load VICEROY.EXE from the game folder into memory as the recompiled code expects. 0 on success.
 * (The standalone build reads no file: the data segment from src/game/data_segment.c.) */
int machine_load(const char *exe_name);
/* What machine_load found: the segment of overlay `index` (from 1; 0 if none), their count, and
 * the program's entry point and stack (relocated). */
uint16_t machine_overlay_seg(int index);
int machine_overlay_count(void);
void machine_entry(uint16_t *seg, uint16_t *off, uint16_t *ss, uint16_t *sp);
/* Set up DOS, the BIOS data area and the hardware, then run the program. Returns its exit code. */
int machine_run(void);

/* The PC's time in ms: the host's clock, or with RECOL_VCLOCK a virtual clock that advances
 * with the program's work and polling, so that runs are reproducible (tests). */
uint32_t machine_ms(void);
/* The virtual clock kept, then put back: the verification of the replacements (src/game/lift.c)
 * runs the original and the replacement from the same time (polls and waits move it). */
void machine_clock_keep(void);
void machine_clock_restore(void);
/* Wait ms milliseconds of the PC's time (sleeping on the host unless the clock is virtual). */
void machine_wait(uint32_t ms);
void machine_interrupt(uint8_t n);
/* The program is polling (the retrace, keyboard, mouse, clock): when it polls very often, sleep
 * a little instead of spinning. */
void machine_idle_poll(void);       /* the built-in handler of interrupt n */
void machine_builtin_vector(uint16_t n); /* a far call/jump to an original vector (iret frame on the stack) */
int machine_foreign_call(uint16_t seg, uint16_t off); /* code loaded at run time (sound drivers) */
/* The sound drivers in C (src/game/sound_drivers.c): told of the driver DOS loaded (its image: 1
 * if it is a version the C is of, which then runs in its place), and called for a call to an
 * address in it (1 if done). */
int sound_c_driver_loaded(const char *name, uint16_t segment, const uint8_t *image, size_t size);
int sound_c_driver_active(void);
int sound_c_driver_call(uint16_t segment, uint16_t offset);
/* The music and effects files' driver (src/game/files_driver.c): wanted in place of any
 * (RECOL_MUSIC=files); loaded at the segment in place of the driver's file `name` (1), if there
 * are such files or it is wanted. */
int sound_files_driver_wanted(void);
int sound_files_driver_load(const char *name, uint16_t segment);
void machine_fatal(void);
void machine_exit(int code);

/* The standalone build (docs/STANDALONE.md; src/dos/standalone.c, src/game/standalone.c): no
 * VICEROY.EXE, no recompiled code, no interpreter. */
/* A function of src/game at its original address (overlay: 0 the resident code, else the overlay's
 * index; seg relative to the image or the overlay), from tools/lift_table.py --standalone. */
typedef struct {
    int overlay;
    uint16_t seg, off;
    void (*fn)(void);
} StandaloneFunction;
extern const StandaloneFunction standalone_functions[];
extern const int standalone_function_count;
/* The table of functions by address (and the thunks to them) made from standalone_functions. */
void standalone_resolve(void);
/* The C run-time's start-up in C, then the program (src/game/standalone.c): does not return. */
void standalone_start(void);
/* A call to an address without a C function: the address reported and the program ended. */
void standalone_missing(uint16_t seg, uint16_t off);
/* A named function without a C function of its own (tools/lift_table.py --standalone): called
 * through its address (an alias of a replacement), else reported as missing. */
void standalone_call_named(const char *name, int overlay, uint16_t seg, uint16_t off);

/* ems.c */
void ems_init(void);
void ems_int67(void);
/* the replacement verification (src/game/lift.c): the original's run begins, the replacement's,
 * the check ends (keeping the original's results, or the replacement's) */
void ems_verify_begin(void);
void ems_verify_between(void);
void ems_verify_end(int keep_original);
/* dos.c */
void dos_init(void);
void dos_int21(void);
/* The verification of the replacements (src/game/lift.c): the DOS calls of the original are
 * recorded, then those of the replacement matched against them and given the same results;
 * dos_journal_end is 0 if they were the same calls, else describes the first difference. */
void dos_journal_record(void);
void dos_journal_replay(void);
int dos_journal_end(char *buf, size_t size);
/* bios.c */
void bios_init(void);
void bios_int(uint8_t n);
void video_present(void);
/* The window's events and the screen, if due (for long stretches of C: bios.c). */
void machine_host_poll(void);
/* The resizable screen's map mode (src/game/widescreen.c): its display, if on, and the game's
 * mouse pointer drawn on a copy of it. */
int wide_display(const uint8_t **pixels, int *width, int *height, int *dirty_top, int *dirty_bottom);
void wide_draw_pointer(uint8_t *frame, int width, int height, int x, int y, int *top, int *bottom);
/* In a view of the screen that takes the mouse (a message box centred): its origin and size. */
int wide_mouse_origin(int *x, int *y, int *width, int *height);
/* ports.c */
extern uint8_t vga_dac[768];   /* 6-bit */
extern int vga_dac_dirty;
extern uint16_t pit_divisor;
void ports_init(void);
/* keyboard: queue a PC scan code (set 1, bit 7 = release) */
void kbd_push_scancode(uint8_t code);
int kbd_pending(void);
/* script.c: scripted input and screenshots (RECOL_SCRIPT) */
void script_init(void);
void script_tick(uint32_t now_ms);
int script_mouse(int *x, int *y, int *buttons);

#endif
