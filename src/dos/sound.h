/* Sound hardware emulation (sound.c), the OPL2 FM synthesizer (opl.c), MIDI output (midi.c). */
#ifndef RECOL_SOUND_H
#define RECOL_SOUND_H

#include <stdint.h>

void sound_init(void);
void sound_tick(uint32_t now_ms);
/* How far ahead of the clock the output is mixed (ms): a sound given now is heard that much later. */
int sound_mix_ahead_ms(void);
/* 1 if the port belongs to the sound hardware (and *v / the write was handled) */
int sound_port_in(uint16_t port, uint8_t *v);
int sound_port_out(uint16_t port, uint8_t v);

void opl_init(int rate, int audio);
void opl_index(uint8_t reg);
void opl_write(uint8_t value);
uint8_t opl_status(void);
#include <stddef.h>
size_t opl_state_size(void);
void opl_state_save(void *to);
void opl_state_load(const void *from);
/* the sound cards' (sound.c) */
size_t sound_state_size(void);
void sound_state_save(void *to);
void sound_state_load(const void *from);
/* the ports' (ports.c): 5 ints */
void ports_state_save(int *to);
void ports_state_load(const int *from);
void opl_tick(uint32_t now_ms);
/* add n samples of the FM output to buf */
void opl_render(int32_t *buf, int n);

void midi_out(uint8_t byte);

#endif
