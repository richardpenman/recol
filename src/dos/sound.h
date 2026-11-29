/* Sound hardware emulation (sound.c), the OPL2 FM synthesizer (opl.c), MIDI output (midi.c). */
#ifndef RECOL_SOUND_H
#define RECOL_SOUND_H

#include <stdint.h>

void sound_init(void);
void sound_tick(uint32_t now_ms);
/* 1 if the port belongs to the sound hardware (and *v / the write was handled) */
int sound_port_in(uint16_t port, uint8_t *v);
int sound_port_out(uint16_t port, uint8_t v);

/* The sound hardware's state (the DMA controller, the Sound Blaster, the MPU-401, the OPL2's
 * registers) kept, then put back: the verification of the replacements (src/game/lift.c) runs
 * the original and the replacement from the same state, and the sound driver reads ports whose
 * answers depend on it (the DMA flip-flop, the DSP's output queue ...). */
void sound_state_keep(void);
void sound_state_restore(void);
void opl_state_keep(void);
void opl_state_restore(void);

void opl_init(int rate, int audio);
void opl_index(uint8_t reg);
void opl_write(uint8_t value);
uint8_t opl_status(void);
void opl_tick(uint32_t now_ms);
/* add n samples of the FM output to buf */
void opl_render(int32_t *buf, int n);

void midi_out(uint8_t byte);

#endif
