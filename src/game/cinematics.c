/* The MADS library of OPENING.EXE and CLOSING.EXE, in C (cinematics.h). Each part says which of
 * the originals' routines it is (their names, from the programs' own debugging information). */
#include <ctype.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

#include "cinematics.h"
#include "dos/cpu.h"
#include "dos/machine.h"
#include "engine/mads.h"
#include "platform/platform.h"
#include "render_display.h"

enum {
    TRANSPARENT = 0xfd,         /* a sprite's pixels of this colour are not drawn */
    PIT_HZ = 1193182,
    TIMER_RATE = 1960,          /* timer_install's count of the PIT: 609 interrupts a second */
    BDA = 0x40,
    BDA_MOTOR_TIME_OUT = 0x40,  /* byte: counted down by the BIOS's clock tick */
};

/* ---- the program ---- */

static uint16_t stack_segment;      /* the block the stack (and DOS's names) are in */

static void dos_call(void) { cpu_int(0x21); }

void cine_program_begin(void)
{
    /* as a program's start-up does: its memory cut to what it needs, here a block for the stack
     * and for the names it gives DOS; the rest is DOS's (the sound driver goes there) */
    ES = PSP_SEG;
    BX = 0x10;
    AH = 0x4a;
    dos_call();
    BX = 0x200;
    AH = 0x48;
    dos_call();
    stack_segment = AX;
    SS = stack_segment;
    SP = 0x1ffe;
    DS = ES = stack_segment;
    cpu.iflag = 1;
}

int cine_parse_options(const char *arguments, CineOption *options, int max)
{
    int count = 0;
    const char *at = arguments;
    while (at && *at) {
        while (*at == ' ')
            at++;
        if (*at != '-' && *at != '/') {   /* (not an option: skipped) */
            while (*at && *at != ' ')
                at++;
            continue;
        }
        at++;
        while (*at && *at != ' ') {
            CineOption option = {(char)toupper((unsigned char)*at++), "", 0};
            if (*at == ':' && (option.letter == 'C' || option.letter == 'D' || option.letter == 'P')) {
                at++;
                size_t n = 0;
                while (*at && *at != ' ') {
                    if (n + 1 < sizeof option.value)
                        option.value[n++] = *at;
                    at++;
                }
                option.value[n] = 0;
                option.has_value = 1;
            }
            if (count < max)
                options[count++] = option;
        }
    }
    return count;
}

/* ---- buffers ---- */

int cine_buffer_init(CineBuffer *buffer, int width, int height)
{
    buffer->pixels = calloc((size_t)width * height, 1);
    buffer->width = (int16_t)width;
    buffer->height = (int16_t)height;
    buffer->owned = 1;
    return buffer->pixels != NULL;
}

void cine_buffer_free(CineBuffer *buffer)
{
    if (buffer->owned)
        free(buffer->pixels);
    memset(buffer, 0, sizeof *buffer);
}

void cine_buffer_view(CineBuffer *view, const CineBuffer *of, int y, int width, int height)
{
    view->pixels = of->pixels + (size_t)y * of->width;
    view->width = (int16_t)width;
    view->height = (int16_t)height;
    view->owned = 0;
}

void cine_buffer_fill(CineBuffer *buffer, uint8_t colour)
{
    memset(buffer->pixels, colour, (size_t)buffer->width * buffer->height);
}

void cine_rect_fill(CineBuffer *buffer, int x, int y, int width, int height, uint8_t colour)
{
    if (x < 0) {
        width += x;
        x = 0;
    }
    if (y < 0) {
        height += y;
        y = 0;
    }
    if (x + width > buffer->width)
        width = buffer->width - x;
    if (y + height > buffer->height)
        height = buffer->height - y;
    if (width <= 0 || height <= 0)
        return;
    for (int row = 0; row < height; row++)
        memset(buffer->pixels + (size_t)(y + row) * buffer->width + x, colour, (size_t)width);
}

void cine_rect_copy(CineBuffer *to, int to_x, int to_y, const CineBuffer *from, int from_x, int from_y, int width,
                    int height)
{
    /* (unclipped in the original; kept inside both buffers here) */
    for (int row = 0; row < height; row++) {
        int ty = to_y + row, fy = from_y + row;
        if (ty < 0 || ty >= to->height || fy < 0 || fy >= from->height)
            continue;
        for (int column = 0; column < width; column++) {
            int tx = to_x + column, fx = from_x + column;
            if (tx >= 0 && tx < to->width && fx >= 0 && fx < from->width)
                to->pixels[(size_t)ty * to->width + tx] = from->pixels[(size_t)fy * from->width + fx];
        }
    }
}

void cine_sprite_draw(CineBuffer *buffer, const CineSeries *series, int frame, int x, int y)
{
    if (frame < 1 || frame > series->count)
        return;
    const CineFrame *f = &series->frames[frame];
    for (int row = 0; row < f->height; row++) {
        int ty = y + row;
        if (ty < 0 || ty >= buffer->height)
            continue;
        const uint8_t *from = f->pixels + (size_t)row * f->width;
        uint8_t *to = buffer->pixels + (size_t)ty * buffer->width;
        for (int column = 0; column < f->width; column++) {
            int tx = x + column;
            if (tx >= 0 && tx < buffer->width && from[column] != TRANSPARENT)
                to[tx] = from[column];
        }
    }
}

/* ---- files ---- */

static int read_pack(const char *name, const char *extension, MadsPack *pack)
{
    char file[96];
    snprintf(file, sizeof file, "%s%s%s", name, strchr(name, '.') ? "" : ".", strchr(name, '.') ? "" : extension);
    return madspack_load(file, pack);
}

static uint16_t word_at(const uint8_t *p) { return (uint16_t)(p[0] | p[1] << 8); }

int cine_picture_load(const char *name, CineBuffer *buffer, int bottom, uint8_t *palette)
{
    MadsPack pack;
    if (read_pack(name, "PIK", &pack) != 0)
        return 1;
    int failed = 1;
    if (pack.count >= 2 && pack.item[0].size >= 4) {
        int height = word_at(pack.item[0].data), width = word_at(pack.item[0].data + 2);
        size_t size = (size_t)width * height;
        if (pack.item[1].size >= size && width == buffer->width) {
            int top = bottom ? buffer->height - height : 0;
            if (top >= 0 && top + height <= buffer->height) {
                memcpy(buffer->pixels + (size_t)top * buffer->width, pack.item[1].data, size);
                failed = 0;
            }
        }
        if (!failed && palette) {
            failed = pack.count < 3 || pack.item[2].size < 768;
            if (!failed)
                memcpy(palette, pack.item[2].data, 768);
        }
    }
    madspack_free(&pack);
    return failed;
}

/* A frame's rows as sprite_draw reads them: a mode byte (FF: the row is empty; FD: pairs of a
 * count and a colour; otherwise single pixels, FE n c a run), up to FF; a count of 0 is 256. */
static void decode_frame(const uint8_t *data, size_t size, CineFrame *frame)
{
    size_t at = 0;
#define NEXT() (at < size ? data[at++] : 0xff)
    for (int row = 0; row < frame->height; row++) {
        uint8_t *out = frame->pixels + (size_t)row * frame->width;
        int column = 0;
        uint8_t mode = NEXT();
        if (mode == 0xff)
            continue;
        for (;;) {
            uint8_t value = NEXT(), count = 1;
            if (value == 0xff)
                break;
            if (mode == 0xfd) {
                count = value;
                value = NEXT();
            } else if (value == 0xfe) {
                count = NEXT();
                value = NEXT();
            }
            int n = count ? count : 256;
            for (; n; n--, column++)
                if (column < frame->width)
                    out[column] = value;
        }
    }
#undef NEXT
}

int cine_series_load(const char *name, CineSeries *series, uint8_t *palette)
{
    memset(series, 0, sizeof *series);
    MadsPack pack;
    if (read_pack(name, "SS", &pack) != 0)
        return -1;
    int failed = -1;
    if (pack.count >= 4 && pack.item[0].size >= 40) {
        int count = word_at(pack.item[0].data + 38);
        if (pack.item[1].size >= (size_t)count * 16) {
            series->count = (int16_t)count;
            series->frames = calloc((size_t)count + 1, sizeof *series->frames);
            failed = series->frames ? 0 : -1;
            for (int i = 0; i < count && !failed; i++) {
                const uint8_t *record = pack.item[1].data + 16 * i;
                uint32_t offset = word_at(record) | (uint32_t)word_at(record + 2) << 16;
                uint32_t size = word_at(record + 4) | (uint32_t)word_at(record + 6) << 16;
                CineFrame *frame = &series->frames[i + 1];
                frame->x = (int16_t)word_at(record + 8);
                frame->y = (int16_t)word_at(record + 10);
                frame->width = (int16_t)word_at(record + 12);
                frame->height = (int16_t)word_at(record + 14);
                frame->pixels = malloc((size_t)(frame->width > 0 ? frame->width : 1) *
                                       (frame->height > 0 ? frame->height : 1));
                if (!frame->pixels) {
                    failed = -1;
                    break;
                }
                memset(frame->pixels, TRANSPARENT, (size_t)(frame->width > 0 ? frame->width : 1) *
                                                     (frame->height > 0 ? frame->height : 1));
                if (offset < pack.item[3].size)
                    decode_frame(pack.item[3].data + offset,
                                 size < pack.item[3].size - offset ? size : pack.item[3].size - offset, frame);
            }
            if (!failed && palette && pack.item[2].size >= 768)
                memcpy(palette, pack.item[2].data, 768);
        }
    }
    madspack_free(&pack);
    if (failed)
        cine_series_free(series);
    return failed;
}

void cine_series_free(CineSeries *series)
{
    if (series->frames)
        for (int i = 1; i <= series->count; i++)
            free(series->frames[i].pixels);
    free(series->frames);
    memset(series, 0, sizeof *series);
}

int cine_font_load(const char *name, CineFont *font)
{
    MadsPack pack;
    memset(font, 0, sizeof *font);
    if (read_pack(name, "FF", &pack) != 0)
        return -1;
    if (pack.count >= 1 && pack.item[0].size >= 386) {
        font->data = pack.item[0].data;
        font->size = pack.item[0].size;
        pack.item[0].data = NULL;
    }
    madspack_free(&pack);
    return font->data ? 0 : -1;
}

void cine_font_free(CineFont *font)
{
    free(font->data);
    memset(font, 0, sizeof *font);
}

static uint8_t font_colors[4];

void cine_font_set_colors(uint8_t value0, uint8_t value1, uint8_t value2, uint8_t value3)
{
    font_colors[0] = value0;
    font_colors[1] = value1;
    font_colors[2] = value2;
    font_colors[3] = value3;
}

static uint8_t font_byte(const CineFont *font, size_t at) { return at < font->size ? font->data[at] : 0; }

int cine_font_string_width(const CineFont *font, const char *text, int spacing)
{
    int width = 0;
    for (const char *c = text; *c; c++) {
        int w = font_byte(font, (size_t)(2 + (int8_t)*c - 1));
        if (w > 0 && c[1])
            w += spacing;
        width += w;
    }
    return width;
}

/* As VICEROY.EXE's font_draw_text (src/game/draw.c): stops at a character that would go past the
 * buffer's right edge; rows outside the buffer left out. */
void cine_font_write(CineBuffer *buffer, const CineFont *font, const char *text, int x, int y, int spacing)
{
    int skipped_rows = 0;
    if (y < 0) {
        skipped_rows = -y;
        y = 0;
    }
    int rows = font_byte(font, 0) - skipped_rows;
    if (y + rows > buffer->height)
        rows = buffer->height - y;
    if (rows <= 0)
        return;
    int position = x, right = x;
    for (const char *c = text; *c; c++) {
        uint8_t character = (uint8_t)(*c - 1);
        if (character & 0x80)
            break;
        uint8_t width = font_byte(font, (size_t)(2 + character));
        if (!width)
            continue;
        right += width;
        if (right > buffer->width)
            break;
        size_t glyph = font_byte(font, (size_t)(0x82 + 2 * character)) |
                       (size_t)font_byte(font, (size_t)(0x83 + 2 * character)) << 8;
        glyph += (size_t)skipped_rows * (((width - 1) >> 2) + 1);
        for (int row = 0; row < rows; row++) {
            uint8_t bits = font_byte(font, glyph++);
            int in_byte = 4;
            for (int column = 0; column < width; column++) {
                uint8_t colour = font_colors[bits >> 6];
                bits = (uint8_t)(bits << 2);
                int px = position + column;
                if (colour != 0xff && px >= 0 && px < buffer->width)
                    buffer->pixels[(size_t)(y + row) * buffer->width + px] = colour;
                if (column + 1 < width && --in_byte == 0) {
                    bits = font_byte(font, glyph++);
                    in_byte = 4;
                }
            }
        }
        position += (int8_t)width + spacing;
        right += spacing;
    }
}

/* The text library (text_open, text_get, text_item_number): lines read as fgets in text mode
 * does (80 bytes at most), the line feed and the spaces before and after taken off, '_' read as
 * a space; items up to a comma, read as numbers as stoi does (atoi, or 0x.. hexadecimal). */
static uint8_t *text_file;
static size_t text_size, text_at;
static char text_buffer[80];
static const char *text_pointer;

void cine_text_close(void)
{
    free(text_file);
    text_file = NULL;
}

static void trim(char *line)
{
    size_t n = strlen(line);
    while (n && (line[n - 1] == ' ' || line[n - 1] == '\t'))
        line[--n] = 0;
    size_t start = 0;
    while (line[start] == ' ' || line[start] == '\t')
        start++;
    memmove(line, line + start, n - start + 1);
}

static int text_read_line(void)
{
    if (!text_file || text_at >= text_size)
        return 0;
    size_t n = 0;
    while (n < sizeof text_buffer - 1 && text_at < text_size) {
        char c = (char)text_file[text_at++];
        if (c == '\r' && text_at < text_size && text_file[text_at] == '\n')
            continue;   /* (text mode) */
        if (c == 0x1a) {   /* (text mode's end of file) */
            text_at = text_size;
            break;
        }
        text_buffer[n++] = c;
        if (c == '\n')
            break;
    }
    text_buffer[n] = 0;
    char *feed = strrchr(text_buffer, '\n');
    if (feed)
        *feed = 0;
    trim(text_buffer);
    return 1;
}

int cine_text_open(const char *name, const char *section)
{
    if (name) {
        cine_text_close();
        char file[96];
        snprintf(file, sizeof file, "%s%s", name, strchr(name, '.') ? "" : ".TXT");
        text_file = plat_load_game_file(file, &text_size);
        text_at = 0;
        if (!text_file)
            return 1;
    }
    if (section) {
        char wanted[82] = "@";
        strncat(wanted, section, sizeof wanted - 2);
        for (char *c = wanted; *c; c++)
            *c = (char)toupper((unsigned char)*c);
        for (;;) {
            if (!text_read_line()) {
                cine_text_close();
                return 1;
            }
            if (strcmp(wanted, text_buffer) == 0)
                break;
        }
        text_pointer = text_buffer + strlen(text_buffer);
    }
    return 0;
}

int cine_text_get(void)
{
    if (!text_read_line()) {
        cine_text_close();
        return 0;
    }
    for (char *c = text_buffer; *c; c++)
        if (*c == '_')
            *c = ' ';
    text_pointer = text_buffer;
    return 1;
}

const char *cine_text_line(void) { return text_buffer; }

int cine_text_item_number(void)
{
    char item[80];
    size_t n = 0;
    const char *at = text_pointer ? text_pointer : "";
    while (*at && *at != ',') {
        if (n + 1 < sizeof item)
            item[n++] = *at;
        at++;
    }
    if (*at)
        at++;
    text_pointer = at;
    item[n] = 0;
    trim(item);
    if (item[0] == '0' && (item[1] == 'x' || item[1] == 'X'))
        return (int)(int16_t)strtol(item + 2, NULL, 16);
    if (item[0] == '0' && (item[1] == 'b' || item[1] == 'B'))
        return (int)(int16_t)strtol(item + 2, NULL, 2);
    return (int)(int16_t)atoi(item[0] == '0' && (item[1] == 'd' || item[1] == 'D') ? item + 2 : item);
}

/* CONFIG.COL through DOS (the program's block holds the name and the words read). */
void cine_config_read(CineSoundConfig *config)
{
    memset(config, 0, sizeof *config);
    static const char name[] = "CONFIG.COL";
    for (size_t i = 0; i < sizeof name; i++)
        WB(stack_segment, (uint16_t)i, (uint8_t)name[i]);
    DS = stack_segment;
    DX = 0;
    AX = 0x3d00;
    dos_call();
    if (CF())
        return;
    uint16_t handle = AX;
    uint16_t *words[7] = {&config->address, &config->board_type, &config->irq, &config->digitized_address,
                          &config->digitized_type, &config->digitized_irq, &config->digitized_dma};
    for (int i = 0; i < 7; i++) {
        DS = stack_segment;
        DX = 0x20;
        CX = 2;
        BX = handle;
        AH = 0x3f;
        dos_call();
        if (CF() || AX != 2)
            break;
        *words[i] = RW(stack_segment, 0x20);
    }
    BX = handle;
    AH = 0x3e;
    dos_call();
}

/* ---- the screen and the palette ---- */

void cine_screen_update(const CineBuffer *buffer, int from_x, int from_y, int to_x, int to_y, int width, int height)
{
    for (int row = 0; row < height; row++) {
        int fy = from_y + row, ty = to_y + row;
        if (fy < 0 || fy >= buffer->height || ty < 0 || ty >= 200)
            continue;
        /* (the columns inside both: one run) */
        int first = 0, end = width;
        if (from_x + first < 0) first = -from_x;
        if (to_x + first < 0) first = -to_x;
        if (from_x + end > buffer->width) end = buffer->width - from_x;
        if (to_x + end > 320) end = 320 - to_x;
        if (end > first)
            render_display_write(to_x + first, ty, &buffer->pixels[(size_t)fy * buffer->width + from_x + first],
                                 end - first);
    }
}

void cine_set_palette(const uint8_t *palette)
{
    /* mcga_setpal: in the VGA's vertical retrace (the whole palette fits in one, as the
     * original's measure finds): to its end, then the next one's start */
    while (port_in8(0x3da) & 8)
        ;
    while (!(port_in8(0x3da) & 8))
        ;
    render_palette_load(palette);
}

/* ---- the clock: timer_install's interrupt, counted here from the PC's time ---- */

static int timer_installed;
static uint32_t timer_start_ms;
static uint64_t timer_interrupts;           /* those run */
static uint32_t timer_600, timer_60;        /* timer_600_low, timer_60_low */
static int timer_countdown_60;              /* the interrupts (of those that count) to the next tick */
static int sound_on, noise_on;              /* TIMER_SOUND_ON, TIMER_NOISE_ON */
static uint16_t driver_segment, driver_entries[5], driver_entry_segment;

static uint16_t driver_call(int entry, int count, const uint16_t *arguments);

/* TIMER_INTERRUPT_8_HANDLER: every other interrupt it lets the driver make its noise (when it
 * asked to), every tenth it ticks the driver (whose answer turns the noise on or off) and counts
 * the clock. */
static void timer_interrupt(void)
{
    timer_600++;
    if (timer_600 & 1)
        return;
    if (noise_on)
        driver_call(4, 0, NULL);
    if (--timer_countdown_60)
        return;
    timer_countdown_60 = 5;
    if (sound_on) {
        int16_t answer = (int16_t)driver_call(3, 0, NULL);
        if (answer > 0)
            noise_on = 1;
        else if (answer < 0)
            noise_on = 0;
    }
    timer_60++;
}

/* The machine's turn (the window, the keys, the time going on), then the interrupts due. */
static void timer_poll(void)
{
    machine_idle_poll();
    cpu_irq_service();
    if (!timer_installed)
        return;
    uint64_t due = (uint64_t)(uint32_t)(machine_ms() - timer_start_ms) * PIT_HZ / TIMER_RATE / 1000;
    int n = 0;
    while (timer_interrupts < due && n++ < 2000) {
        timer_interrupts++;
        timer_interrupt();
    }
    if (timer_interrupts < due)
        timer_interrupts = due;
}

void cine_timer_install(void)
{
    timer_installed = 1;
    timer_start_ms = machine_ms();
    timer_interrupts = 0;
    timer_600 = timer_60 = 0;
    timer_countdown_60 = 1;
    noise_on = 0;
}

void cine_timer_remove(void) { timer_installed = 0; }

uint32_t cine_timer_read(void)
{
    timer_poll();
    script_frame(timer_60);
    return timer_60;
}

uint32_t cine_timer_read_600(void)
{
    timer_poll();
    return timer_600;
}

/* ---- the screen's effects ---- */

void cine_fade_increments(const uint8_t *palette, uint8_t *increments, int shift)
{
    for (int i = 0; i < 768; i++) {
        uint8_t step = (uint8_t)((palette[i] >> shift) + ((palette[i] >> (shift - 1)) & 1));
        increments[i] = step ? step : 1;
    }
}

void cine_fade_to_black(uint8_t *palette, int delay)
{
    uint8_t increments[768];
    cine_fade_increments(palette, increments, 3);
    int left;
    do {
        left = 0;
        uint32_t until = cine_timer_read_600() + (uint32_t)delay;
        for (int i = 0; i < 768; i++) {
            palette[i] = palette[i] >= increments[i] ? (uint8_t)(palette[i] - increments[i]) : 0;
            if (palette[i])
                left = 1;
        }
        cine_set_palette(palette);
        while (cine_timer_read_600() < until)
            ;
    } while (left);
}

void cine_dissolve(const CineBuffer *buffer, int speed)
{
    /* FADEPAGE: first in step with the BIOS's clock (its diskette motor's count down) */
    WB(BDA, BDA_MOTOR_TIME_OUT, 1);
    while (RB(BDA, BDA_MOTOR_TIME_OUT))
        timer_poll();
    int per_frame = speed ? 8800 / speed : 64000;
    uint32_t frame_start = machine_ms();
    int done = 0;
    uint16_t at = 1;
    for (int n = 0; n < 64000; n++) {
        do {
            int carry = at & 1;
            at >>= 1;
            if (carry)
                at ^= 0xb400;
        } while (at > 0xfa00);
        uint16_t pixel = (uint16_t)(at - 1);
        render_display_write(pixel % 320, pixel / 320, &buffer->pixels[pixel], 1);
        if (++done >= per_frame) {
            done = 0;
            /* a frame of the VGA (70 a second) */
            while ((uint32_t)(machine_ms() - frame_start) < 14)
                timer_poll();
            frame_start = machine_ms();
        }
    }
}

/* ---- input ---- */

void cine_mouse_init(void)
{
    AX = 0;
    cpu_int(0x33);
}

int cine_input(int *mouse)
{
    *mouse = 0;
    AH = 1;
    cpu_int(0x16);
    if (!(cpu_get_flags() & 0x40)) {
        AH = 0;
        cpu_int(0x16);
        return AL ? AL : 0x100 | AH;
    }
    AX = 3;
    cpu_int(0x33);
    if (BX) {
        *mouse = 1;
        return 0x1b;
    }
    return 0;
}

/* ---- sound: the driver in the emulated memory, called as the library calls it ---- */

char cine_sound_letter(uint16_t board_type)
{
    static const struct {
        uint8_t board;
        char letter;
    } boards[] = {{0x00, 'N'}, {0x01, 'I'}, {0x10, 'A'}, {0x11, 'A'}, {0x12, 'A'}, {0x18, 'A'}, {0x20, 'P'},
                  {0x19, 'A'}, {0x21, 'P'}, {0x22, 'P'}, {0x30, 'R'}, {0x31, 'R'}, {0x38, 'G'}};
    for (size_t i = 0; i < sizeof boards / sizeof boards[0]; i++)
        if (boards[i].board == board_type)
            return boards[i].letter;
    return 'N';
}

/* A far call of the driver's entry, the arguments pushed as C pushes them; its AX. */
static uint16_t driver_call(int entry, int count, const uint16_t *arguments)
{
    if (!driver_segment)
        return 0;
    uint16_t ds = DS, es = ES, saved_sp = SP;
    for (int i = count - 1; i >= 0; i--)
        PUSH(arguments[i]);
    PUSH(0xffff);   /* (the return address: the call returns to this C) */
    PUSH(0xffff);
    cpu_call_far(driver_entry_segment, driver_entries[entry]);
    SP = saved_sp;
    DS = ds;
    ES = es;
    return AX;
}

int cine_sound_loaded(void) { return driver_segment != 0; }

/* _sound_driver_load: into the largest free block (its memory record named "$sound$"), by DOS's
 * overlay load, then the block cut to the driver's size. Its segment, or 0. */
static uint16_t driver_load_file(const char *name)
{
    uint16_t block = 0;
    BX = 0xffff;
    AH = 0x48;
    dos_call();
    if (!CF())
        goto fail;
    uint16_t largest = (uint16_t)(BX - 2);
    BX = largest;
    AH = 0x48;
    dos_call();
    if (CF())
        return 0;
    block = AX;
    static const char record_name[] = "$sound$ ";
    for (int i = 0; i < 8; i++)
        WB((uint16_t)(block - 1), (uint16_t)(8 + i), (uint8_t)record_name[i]);
    size_t n = strlen(name);
    for (size_t i = 0; i <= n; i++)
        WB(stack_segment, (uint16_t)(0x40 + i), (uint8_t)name[i]);
    WW(stack_segment, 0x30, block);     /* the overlay's segment and relocation */
    WW(stack_segment, 0x32, block);
    DS = stack_segment;
    DX = 0x40;
    ES = stack_segment;
    BX = 0x30;
    AX = 0x4b03;
    dos_call();
    DS = ES = stack_segment;
    if (CF())
        goto fail;
    {
        uint32_t paragraphs = ((uint32_t)RW(block, 0x2c) + 0xf) >> 4;
        uint16_t size = (uint16_t)(RW(block, 0x2a) + paragraphs - block + 8);
        if (size > largest)
            goto fail;
        ES = block;
        BX = size;
        AH = 0x4a;
        dos_call();
        if (CF())
            goto fail;
    }
    return block;
fail:
    if (block) {
        ES = block;
        AH = 0x49;
        dos_call();
    }
    return 0;
}

static uint16_t driver_init(const uint16_t *arguments)
{
    script_sound_log("init", arguments[0], arguments[1], arguments[2]);
    return driver_call(0, 7, arguments);
}

int cine_sound_load(char letter, const CineSoundConfig *config, int local)
{
    (void)local;    /* (-l: the driver from the current folder; the game's folder is that) */
    char name[16] = "#SOUND.COL";
    name[0] = letter;
    driver_segment = 0;
    uint16_t segment = driver_load_file(name);
    if (segment) {
        driver_segment = segment;
        driver_entry_segment = RW(segment, 0x28);
        for (int i = 0; i < 5; i++)
            driver_entries[i] = RW(segment, (uint16_t)(0x32 + 2 * i));
        uint16_t arguments[7] = {config->address, config->board_type, config->irq, config->digitized_address,
                                 config->digitized_type, config->digitized_irq, config->digitized_dma};
        SI = config->digitized_dma;
        DI = config->address;
        if (driver_init(arguments))
            while (driver_init(arguments))
                ;
    }
    sound_on = driver_segment != 0;
    return sound_on;
}

uint16_t cine_sound_queue(uint16_t command)
{
    script_sound_log("command", command, 0, 0);
    uint16_t arguments[1] = {command};
    return driver_call(1, 1, arguments);
}

void cine_sound_play(uint16_t command)
{
    /* sound_play: commands below 16 always; music (0x20), effects (0x40) if switched on, which
     * they are in these programs */
    cine_sound_queue(command);
}

void cine_sound_unload(void)
{
    if (!driver_segment)
        return;
    cine_sound_queue(0);
    sound_on = 0;
    script_sound_log("shutdown", 0, 0, 0);
    driver_call(2, 0, NULL);
    ES = driver_segment;
    AH = 0x49;
    dos_call();
    DS = ES = stack_segment;
    driver_segment = 0;
}
