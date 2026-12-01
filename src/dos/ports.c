/* I/O ports: the VGA DAC (palette) and status register, the PIT, the PIC, the keyboard
 * controller. Sound hardware is absent (reads return 0xFF). */
#include <stdio.h>
#include <stdlib.h>

#include "../platform/platform.h"
#include "cpu.h"
#include "machine.h"
#include "sound.h"

uint8_t vga_dac[768];
int vga_dac_dirty = 1;
uint16_t pit_divisor;

static int dac_write_index, dac_read_index;
static int pit_latch_lo, pit_access_lo = 1;
static uint8_t port61;

/* The ports' state, for the replacement verification (src/game/lift.c), as the sound chip's: the
 * sound driver reads port 61h (the speaker) into memory. */
void ports_state_save(int *to)
{
    to[0] = dac_write_index;
    to[1] = dac_read_index;
    to[2] = pit_latch_lo;
    to[3] = pit_access_lo;
    to[4] = port61;
}
void ports_state_load(const int *from)
{
    dac_write_index = from[0];
    dac_read_index = from[1];
    pit_latch_lo = from[2];
    pit_access_lo = from[3];
    port61 = (uint8_t)from[4];
}
static int verbose;
static FILE *port_log;    /* RECOL_PORT_LOG */
uint8_t kbd_port60(void);

void ports_init(void)
{
    if (getenv("RECOL_PORT_LOG") && !port_log)
        port_log = fopen(getenv("RECOL_PORT_LOG"), "w");
    verbose = getenv("RECOL_TRACE_PORTS") != NULL;
    pit_divisor = 0;
}

uint8_t port_in8(uint16_t port)
{
    uint8_t sv;
    if (sound_port_in(port, &sv))
        return sv;
    switch (port) {
    case 0x3C9: {
        uint8_t v = vga_dac[dac_read_index % 768];
        dac_read_index = (dac_read_index + 1) % 768;
        return v;
    }
    case 0x3DA: {
        /* vertical retrace (bit 3) for ~1.4 ms of each 14.3 ms frame (70 Hz) */
        uint32_t t = machine_ms() % 14;
        machine_idle_poll();
        IRQ_POLL();
        return (uint8_t)(t < 2 ? 0x09 : (t & 1));
    }
    case 0x3C7: return 0;   /* DAC state */
    case 0x60: return kbd_port60();
    case 0x61: return port61;
    case 0x64: return 0x14;
    case 0x21: return 0;
    case 0x40: return (uint8_t)(machine_ms() * 1193);
    case 0x201: return 0xF0;  /* no joystick (buttons up, axes timed out) */
    default:
        if (verbose)
            fprintf(stderr, "in %04x\n", port);
        return 0xFF;
    }
}

uint16_t port_in16(uint16_t port)
{
    return (uint16_t)(port_in8(port) | port_in8((uint16_t)(port + 1)) << 8);
}

PortCapture *port_capture;
int port_log_paused;

int port_is_sound(uint16_t port)
{
    return (port >= 0x388 && port <= 0x38b) || (port >= 0x220 && port <= 0x22f) || port == 0x330 || port == 0x331 ||
           port <= 0x0f || (port >= 0x81 && port <= 0x8f) || (port >= 0xc0 && port <= 0xdf) || port == 0x21 ||
           port == 0xa1 || (port >= 0xb88 && port <= 0xb8b) || (port >= 0xf88 && port <= 0xf8b) ||
           (port >= 0x1388 && port <= 0x138b);
}

static void port_record(uint16_t port, uint8_t v)
{
    if (port_capture) {
        PortCapture *c = port_capture;
        if (c->count == c->capacity) {
            size_t capacity = c->capacity ? c->capacity * 2 : 1024;
            uint32_t *writes = realloc(c->writes, capacity * sizeof *writes);
            if (!writes)
                return;
            c->writes = writes;
            c->capacity = capacity;
        }
        c->writes[c->count++] = (uint32_t)port << 8 | v;
    }
    if (port_log && !port_log_paused)
        fprintf(port_log, "%u %x %02x\n", (unsigned)machine_ms(), port, v);
}

void port_out8(uint16_t port, uint8_t v)
{
    if ((port_capture || port_log) && port_is_sound(port))
        port_record(port, v);
    if (sound_port_out(port, v))
        return;
    switch (port) {
    case 0x3C8: dac_write_index = v * 3; break;
    case 0x3C7: dac_read_index = v * 3; break;
    case 0x3C9:
        vga_dac[dac_write_index % 768] = v & 63;
        dac_write_index = (dac_write_index + 1) % 768;
        vga_dac_dirty = 1;
        break;
    case 0x43:
        if ((v & 0xC0) == 0)   /* channel 0 */
            pit_access_lo = 1;
        break;
    case 0x40:
        if (pit_access_lo) {
            pit_latch_lo = v;
            pit_access_lo = 0;
        } else {
            pit_divisor = (uint16_t)(pit_latch_lo | v << 8);
            pit_access_lo = 1;
        }
        break;
    case 0x61: port61 = v; break;
    case 0x20: case 0x21: case 0xA0: case 0xA1: break;
    default:
        if (verbose)
            fprintf(stderr, "out %04x, %02x\n", port, v);
        break;
    }
}

void port_out16(uint16_t port, uint16_t v)
{
    port_out8(port, (uint8_t)v);
    port_out8((uint16_t)(port + 1), (uint8_t)(v >> 8));
}
