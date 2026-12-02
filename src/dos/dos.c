/* DOS (int 21h) for the recompiled program: files in the game folder, memory blocks (a real
 * MCB chain in emulated memory), the PSP and environment, interrupt vectors, date and time. */
#include <ctype.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <time.h>

#include "../platform/platform.h"
#include "cpu.h"
#include "machine.h"

#define MAX_FILES 40
#define MEM_TOP EMS_FRAME_SEG   /* conventional memory ends at the EMS page frame */
#define LIST_OF_LISTS_SEG 0x00D0    /* below the environment (ENV_SEG): function 52h's answer */
#define LIST_OF_LISTS_OFF 0x0010

static FILE *files[MAX_FILES];
static int is_config[MAX_FILES];
static int is_ems[MAX_FILES];      /* the EMMXXXX0 device (EMS detection) */   /* the handle is CONFIG.COL (see config_patch) */

/* CONFIG.COL, bytes 0-1: the music card's port; byte 2: the music card, whose driver the game
 * loads (0x10 AdLib ASOUND.COL; 0x20 Sound Blaster 16, 0x21, 0x22 Pro Audio Spectrum PSOUND.COL;
 * 0x30, 0x31 Roland RSOUND.COL; 0x38 General MIDI GSOUND.COL; other: none). The music is played
 * through the emulated OPL2 (AdLib) unless RECOL_MUSIC says otherwise: midi (as configured),
 * none, adlib, sb16 (0x20 at 220h: PSOUND.COL's OPL3 music), roland (0x30 at 330h), gm (0x38 at
 * 330h), or a card's number (its port as configured). */
static void config_patch(uint16_t seg, uint16_t off, long pos, size_t n)
{
    static const struct {
        const char *name;
        uint8_t card;
        uint16_t port;
    } choices[] = {{"none", 0, 0}, {"adlib", 0x10, 0}, {"sb16", 0x20, 0x220}, {"roland", 0x30, 0x330}, {"gm", 0x38, 0x330}};
    const char *music = getenv("RECOL_MUSIC");
    uint8_t card = 0x10;
    uint16_t port = 0;
    if (music && strcmp(music, "midi") == 0)
        return;
    if (music && *music) {
        char *end;
        unsigned long number = strtoul(music, &end, 0);
        if (!*end)
            card = (uint8_t)number;
        for (size_t i = 0; i < sizeof choices / sizeof choices[0]; i++)
            if (strcmp(music, choices[i].name) == 0) {
                card = choices[i].card;
                port = choices[i].port;
            }
    }
    for (long at = 0; at < 3; at++) {
        if (at < 2 && !port)
            continue;
        uint8_t v = at == 2 ? card : (uint8_t)(port >> 8 * at);
        if (pos <= at && pos + (long)n > at)
            WB(seg, (uint16_t)(off + at - pos), v);
    }
}
static uint16_t dta_seg, dta_off;
static int verbose;

static void set_cf(int c) { cpu_set_cf(c); }
static void fail(uint16_t err) { AX = err; set_cf(1); }

/* ---- memory: MCBs ('M'/'Z', owner, size in paragraphs) ---- */
static void mcb_write(uint16_t seg, char type, uint16_t owner, uint16_t size)
{
    WB(seg, 0, (uint8_t)type);
    WW(seg, 1, owner);
    WW(seg, 3, size);
}

static void mcb_init(void)
{
    /* The program owns everything from its PSP to the top of conventional memory. */
    mcb_write(PSP_SEG - 1, 'Z', PSP_SEG, (uint16_t)(MEM_TOP - 1 - PSP_SEG));
}

static void mcb_coalesce(void)
{
    uint16_t seg = PSP_SEG - 1;
    for (;;) {
        char type = (char)RB(seg, 0);
        uint16_t size = RW(seg, 3);
        if (type == 'Z')
            return;
        uint16_t next = (uint16_t)(seg + 1 + size);
        if (RW(seg, 1) == 0 && RW(next, 1) == 0) {
            mcb_write(seg, (char)RB(next, 0), 0, (uint16_t)(size + 1 + RW(next, 3)));
            continue;
        }
        seg = next;
    }
}

static int mem_alloc(uint16_t paras, uint16_t *out, uint16_t *largest)
{
    uint16_t seg = PSP_SEG - 1, best = 0;
    mcb_coalesce();
    for (;;) {
        char type = (char)RB(seg, 0);
        uint16_t size = RW(seg, 3);
        if (RW(seg, 1) == 0) {
            if (size >= paras) {
                if (size > paras) {
                    mcb_write((uint16_t)(seg + 1 + paras), type, 0, (uint16_t)(size - paras - 1));
                    type = 'M';
                }
                mcb_write(seg, type, PSP_SEG, paras);
                *out = (uint16_t)(seg + 1);
                return 1;
            }
            if (size > best)
                best = size;
        }
        if (type == 'Z')
            break;
        seg = (uint16_t)(seg + 1 + size);
    }
    *largest = best;
    return 0;
}

static int mem_resize(uint16_t block, uint16_t paras, uint16_t *largest)
{
    uint16_t m = (uint16_t)(block - 1);
    mcb_coalesce();
    char type = (char)RB(m, 0);
    uint16_t size = RW(m, 3);
    if (paras <= size) {
        if (paras < size) {
            mcb_write((uint16_t)(m + 1 + paras), type, 0, (uint16_t)(size - paras - 1));
            mcb_write(m, 'M', RW(m, 1), paras);
            mcb_coalesce();
        }
        return 1;
    }
    uint16_t avail = size;
    if (type != 'Z') {
        uint16_t next = (uint16_t)(m + 1 + size);
        if (RW(next, 1) == 0)
            avail = (uint16_t)(size + 1 + RW(next, 3));
        if (avail >= paras) {
            char ntype = (char)RB(next, 0);
            if (avail > paras) {
                mcb_write((uint16_t)(m + 1 + paras), ntype, 0, (uint16_t)(avail - paras - 1));
                mcb_write(m, 'M', RW(m, 1), paras);
            } else {
                mcb_write(m, ntype, RW(m, 1), paras);
            }
            return 1;
        }
    }
    *largest = avail;
    return 0;
}

/* ---- names: strip drive and directories, keep the file name (all files are in one folder) ---- */
static void dos_name(uint16_t seg, uint16_t off, char *out, size_t size)
{
    char raw[128];
    size_t n = 0;
    while (n < sizeof raw - 1 && RB(seg, (uint16_t)(off + n)))
        raw[n] = (char)RB(seg, (uint16_t)(off + n)), n++;
    raw[n] = 0;
    const char *p = raw;
    for (const char *q = raw; *q; q++)
        if (*q == '\\' || *q == '/' || *q == ':')
            p = q + 1;
    size_t k = 0;
    for (; *p && k < size - 1; p++)
        out[k++] = (char)toupper((unsigned char)*p);
    out[k] = 0;
}

static int new_handle(void)
{
    for (int h = 5; h < MAX_FILES; h++)
        if (!files[h])
            return h;
    return -1;
}

/* ---- find first / next ---- */
static char find_pattern[16];
static char find_names[512][16];
static int find_count, find_pos;
static uint8_t find_attr;

static int wild_match(const char *pat, const char *name)
{
    /* DOS 8.3 matching: compare name and extension parts separately */
    char pn[9], pe[4], nn[9], ne[4];
    const char *dot;
    memset(pn, ' ', 8); memset(pe, ' ', 3); memset(nn, ' ', 8); memset(ne, ' ', 3);
    dot = strchr(pat, '.');
    for (int i = 0, j = 0; pat[i] && pat + i != dot && j < 8; i++) {
        if (pat[i] == '*') { while (j < 8) pn[j++] = '?'; break; }
        pn[j++] = pat[i];
    }
    if (dot)
        for (int i = 1, j = 0; dot[i] && j < 3; i++) {
            if (dot[i] == '*') { while (j < 3) pe[j++] = '?'; break; }
            pe[j++] = dot[i];
        }
    dot = strchr(name, '.');
    for (int i = 0, j = 0; name[i] && name + i != dot && j < 8; i++) nn[j++] = name[i];
    if (dot)
        for (int i = 1, j = 0; dot[i] && j < 3; i++) ne[j++] = dot[i];
    for (int i = 0; i < 8; i++) if (pn[i] != '?' && pn[i] != nn[i]) return 0;
    for (int i = 0; i < 3; i++) if (pe[i] != '?' && pe[i] != ne[i]) return 0;
    return 1;
}

static int find_next(void)
{
    while (find_pos < find_count) {
        const char *name = find_names[find_pos++];
        if (!wild_match(find_pattern, name))
            continue;
        FILE *f = plat_open_game_file(name, "rb");
        long size = 0;
        if (f) {
            fseek(f, 0, SEEK_END);
            size = ftell(f);
            fclose(f);
        }
        uint16_t s = dta_seg, o = dta_off;
        WB(s, (uint16_t)(o + 0x15), 0x20);
        WW(s, (uint16_t)(o + 0x16), 0);
        WW(s, (uint16_t)(o + 0x18), (uint16_t)((1994 - 1980) << 9 | 1 << 5 | 1));
        WW(s, (uint16_t)(o + 0x1A), (uint16_t)size);
        WW(s, (uint16_t)(o + 0x1C), (uint16_t)(size >> 16));
        for (int i = 0; i < 13; i++)
            WB(s, (uint16_t)(o + 0x1E + i), (uint8_t)(i < (int)strlen(name) ? name[i] : 0));
        return 1;
    }
    return 0;
}

/* ---- load overlay: an MZ program's image at seg, its relocations by reloc ---- */
static int load_overlay(const char *name, uint16_t seg, uint16_t reloc)
{
    size_t size;
    uint8_t *d = plat_load_game_file(name, &size);
    if (!d)
        return 2;
    if (size < 28 || d[0] != 'M' || d[1] != 'Z') {
        free(d);
        return 11;
    }
#define U16(p) ((uint16_t)((p)[0] | (p)[1] << 8))
    uint32_t pages = U16(d + 4), last = U16(d + 2), hdr = U16(d + 8) * 16u;
    uint32_t end = last ? (pages - 1) * 512 + last : pages * 512;
    if (end > size)
        end = (uint32_t)size;
    uint32_t base = (uint32_t)seg * 16;
    if (hdr > end || base + (end - hdr) > MEM_SIZE) {
        free(d);
        return 8;
    }
    memcpy(mem + base, d + hdr, end - hdr);
    int c_driver = sound_c_driver_loaded(name, seg, d + hdr, end - hdr);
#ifdef RECOL_STANDALONE
    if (!c_driver) {
        /* x86 code, which the standalone build does not run */
        free(d);
        return 2;
    }
#else
    (void)c_driver;
#endif
    unsigned nrel = U16(d + 6), relofs = U16(d + 24);
    for (unsigned i = 0; i < nrel && relofs + 4 * i + 4 <= size; i++) {
        const uint8_t *r = d + relofs + 4 * i;
        uint32_t a = base + U16(r + 2) * 16u + U16(r);
        uint16_t v = (uint16_t)(mem[a] | mem[a + 1] << 8);
        v = (uint16_t)(v + reloc);
        mem[a] = (uint8_t)v;
        mem[a + 1] = (uint8_t)(v >> 8);
    }
#undef U16
    free(d);
    return 0;
}

/* ---- int 21h ---- */
static void dos_int21_run(void)
{
    char name[64];
    uint8_t ah = AH;
    if (verbose)
        fprintf(stderr, "int21 ax=%04x bx=%04x cx=%04x dx=%04x\n", AX, BX, CX, DX);
    switch (ah) {
    case 0x02:
        putchar(DL);
        break;
    case 0x06:
        if (DL == 0xFF) { AL = 0; cpu_set_flags((uint16_t)(cpu_get_flags() | 0x40)); }
        else putchar(DL);
        break;
    case 0x09: {
        uint16_t o = DX;
        for (int n = 0; n < 4096 && RB(DS, o) != '$'; n++, o++)
            putchar(RB(DS, o));
        fflush(stdout);
        break;
    }
    case 0x0B: AL = 0; break;
    case 0x0E: AL = 26; break;
    case 0x19: AL = 2; break;    /* C: */
    case 0x1A: dta_seg = DS; dta_off = DX; break;
    case 0x25:
        WW(0, (uint16_t)(AL * 4), DX);
        WW(0, (uint16_t)(AL * 4 + 2), DS);
        break;
    case 0x2A: {
        time_t t = time(NULL);
        struct tm *tm = localtime(&t);
        CX = (uint16_t)(tm->tm_year + 1900);
        DH = (uint8_t)(tm->tm_mon + 1);
        DL = (uint8_t)tm->tm_mday;
        AL = (uint8_t)tm->tm_wday;
        break;
    }
    case 0x2C: {
        uint32_t ms = machine_ms();
        time_t t = time(NULL);
        struct tm *tm = localtime(&t);
        CH = (uint8_t)tm->tm_hour;
        CL = (uint8_t)tm->tm_min;
        DH = (uint8_t)tm->tm_sec;
        DL = (uint8_t)(ms / 10 % 100);
        break;
    }
    case 0x2B: case 0x2D: AL = 0; break;   /* set date / time: accepted, the host's clock is kept */
    case 0x2F: ES = dta_seg; BX = dta_off; break;
    case 0x30: AX = 0x0005; BX = 0; CX = 0; break;  /* DOS 5.0 */
    case 0x33: if (AL == 0) DL = 0; break;
    case 0x35:
        BX = RW(0, (uint16_t)(AL * 4));
        ES = RW(0, (uint16_t)(AL * 4 + 2));
        break;
    case 0x36: AX = 64; BX = 0x4000; CX = 512; DX = 0x8000; break;
    case 0x3B: set_cf(0); break;
    case 0x3C:
    case 0x3D:
    case 0x5B: {
        dos_name(DS, DX, name, sizeof name);
        int h = new_handle();
        if (h < 0) { fail(4); break; }
        if (ah == 0x3D && strcmp(name, "EMMXXXX0") == 0) {
            static FILE *placeholder;
            if (!placeholder) placeholder = tmpfile();
            files[h] = placeholder;
            is_ems[h] = 1;
            AX = (uint16_t)h;
            set_cf(0);
            break;
        }
        FILE *f;
        if (ah == 0x3D) {
            int mode = AL & 3;
            f = plat_open_game_file(name, mode == 0 ? "rb" : "r+b");
            if (!f && mode != 0)
                f = plat_open_game_file(name, "rb");
        } else {
            f = plat_open_game_file(name, "w+b");
        }
        if (verbose || !f)
            fprintf(stderr, "dos: open %s (%02x) -> %s\n", name, AL, f ? "ok" : "not found");
        if (!f) { fail(2); break; }
        files[h] = f;
        is_config[h] = strcmp(name, "CONFIG.COL") == 0;
        AX = (uint16_t)h;
        set_cf(0);
        break;
    }
    case 0x3E:
        if (BX < MAX_FILES && files[BX] && is_ems[BX]) {
            files[BX] = NULL;
            is_ems[BX] = 0;
            set_cf(0);
        } else if (BX < MAX_FILES && files[BX]) {
            fclose(files[BX]);
            files[BX] = NULL;
            set_cf(0);
        } else if (BX < 5) {
            set_cf(0);
        } else {
            fail(6);
        }
        break;
    case 0x3F: {
        if (BX == 0) { AX = 0; set_cf(0); break; }
        if (BX >= MAX_FILES || !files[BX]) { fail(6); break; }
        uint16_t n = CX, o = DX;
        size_t got = 0;
        long pos0 = ftell(files[BX]);
        /* read in pieces. A buffer that goes past the end of its segment goes on in the memory
         * after it, as DOS (DOSBox's too) writes it: OPENING.EXE's loader reads the rest of a large
         * picture's item (OPENING.PIK) to offset F000 */
        uint8_t buf[4096];
        uint32_t linear = (uint32_t)DS * 16 + o;
        while (got < n) {
            size_t want = n - got < sizeof buf ? n - got : sizeof buf;
            size_t r = fread(buf, 1, want, files[BX]);
            for (size_t i = 0; i < r; i++)
                if (linear + got + i < MEM_SIZE)
                    mem[linear + got + i] = buf[i];
            got += r;
            if (r < want) break;
        }
        if (is_config[BX])
            config_patch(DS, o, pos0, got);
        AX = (uint16_t)got;
        set_cf(0);
        break;
    }
    case 0x40: {
        uint16_t n = CX, o = DX;
        if (BX == 1 || BX == 2) {
            for (uint16_t i = 0; i < n; i++) fputc(RB(DS, (uint16_t)(o + i)), BX == 1 ? stdout : stderr);
            AX = n;
            set_cf(0);
            break;
        }
        if (BX >= MAX_FILES || !files[BX]) { fail(6); break; }
        if (n == 0) {   /* truncate at the current position */
            long pos = ftell(files[BX]);
            fflush(files[BX]);
            (void)pos;
            AX = 0;
            set_cf(0);
            break;
        }
        if (verbose)
            fprintf(stderr, "dos: write %u bytes at file offset %ld from %04x:%04x\n", n, ftell(files[BX]), DS, o);
        for (uint16_t i = 0; i < n; i++)
            fputc(RB(DS, (uint16_t)(o + i)), files[BX]);
        AX = n;
        set_cf(0);
        break;
    }
    case 0x41: {
        dos_name(DS, DX, name, sizeof name);
        FILE *f = plat_open_game_file(name, "rb");
        if (!f) { fail(2); break; }
        fclose(f);
        plat_remove_game_file(name);
        set_cf(0);
        break;
    }
    case 0x42: {
        if (BX >= MAX_FILES || !files[BX]) { fail(6); break; }
        long ofs = (long)(int32_t)((uint32_t)CX << 16 | DX);
        int whence = AL == 0 ? SEEK_SET : AL == 1 ? SEEK_CUR : SEEK_END;
        if (fseek(files[BX], ofs, whence) != 0) { fail(25); break; }
        long pos = ftell(files[BX]);
        AX = (uint16_t)pos;
        DX = (uint16_t)(pos >> 16);
        set_cf(0);
        break;
    }
    case 0x43:
        dos_name(DS, DX, name, sizeof name);
        if (AL == 0) {
            FILE *f = plat_open_game_file(name, "rb");
            if (!f) { fail(2); break; }
            fclose(f);
            CX = 0x20;
        }
        set_cf(0);
        break;
    case 0x44:
        switch (AL) {
        case 0x00:
            DX = BX < 5 ? (BX == 0 ? 0x80 | 0x01 : 0x80 | 0x02) : (BX < MAX_FILES && is_ems[BX]) ? 0x80 : 0x0002;
            set_cf(0);
            break;
        case 0x07: AL = 0xFF; set_cf(0); break;   /* output status: ready */
        case 0x08: AX = 1; set_cf(0); break;   /* not removable */
        case 0x09: DX = 0; set_cf(0); break;   /* local */
        default: set_cf(0); break;
        }
        break;
    case 0x47:
        WB(DS, SI, 0);
        set_cf(0);
        break;
    case 0x48: {
        uint16_t seg, largest = 0;
        if (mem_alloc(BX, &seg, &largest)) { AX = seg; set_cf(0); }
        else { BX = largest; fail(8); }
        break;
    }
    case 0x49:
        if (RB((uint16_t)(ES - 1), 0) == 'M' || RB((uint16_t)(ES - 1), 0) == 'Z') {
            WW((uint16_t)(ES - 1), 1, 0);
            mcb_coalesce();
            set_cf(0);
        } else {
            fail(9);
        }
        break;
    case 0x4A: {
        uint16_t largest = 0;
        if (mem_resize(ES, BX, &largest)) set_cf(0);
        else { BX = largest; fail(8); }
        break;
    }
    case 0x4B:
        /* Load overlay (AL=3): the sound drivers (*SOUND.COL), run by the interpreter. One of the
         * game's programs, loaded (AL=3: the Microsoft C library's execv loads the next program
         * over the current one and jumps to it, its command line put in the PSP) or run (AL=0):
         * VICEROY.EXE chaining to OPENING.EXE or CLOSING.EXE, the program in its place as DOS
         * would run it (programs.c: OPENING.EXE and CLOSING.EXE in C; does not return). The
         * EXEC of other programs is not supported. */
        dos_name(DS, DX, name, sizeof name);
        if (AL == 0 || AL == 3) {
            char command[160];
            uint16_t tail_off = 0x80, tail_seg = PSP_SEG;
            if (AL == 0) {
                tail_off = RW(ES, (uint16_t)(BX + 2));
                tail_seg = RW(ES, (uint16_t)(BX + 4));
            }
            size_t n = (size_t)snprintf(command, sizeof command, "%s ", name);
            uint8_t length = RB(tail_seg, tail_off);
            for (uint16_t i = 0; i < length && n + 1 < sizeof command; i++) {
                char c = (char)RB(tail_seg, (uint16_t)(tail_off + 1 + i));
                if (c == '\r')
                    break;
                command[n++] = c;
            }
            command[n] = 0;
            machine_chain(command);     /* (returns if it is not one of the game's programs) */
        }
        if (AL == 3 && !getenv("RECOL_NO_SOUND_DRIVER")) {
            int err = sound_files_driver_wanted() ? 2 : load_overlay(name, RW(ES, BX), RW(ES, (uint16_t)(BX + 2)));
            /* No driver of the original's to load (or RECOL_MUSIC=files): the music and effects
             * files' driver in its place, if there are such files (src/game/files_driver.c) */
            if (err == 2 && sound_files_driver_load(name, RW(ES, BX)))
                err = 0;
#ifdef RECOL_STANDALONE
            /* The drivers are x86 code, which the standalone build does not run: only the versions
             * whose code is in C (src/game/sound_drivers.c) are loaded; another is refused, the
             * game goes on without sound (as with RECOL_NO_SOUND_DRIVER). docs/STANDALONE.md */
            if (err == 2) {
                static int told;
                if (!told++)
                    fprintf(stderr, "recol: the sound driver %s is not a version whose code is in C, and the standalone "
                                    "build does not run x86 code: no music or sound effects\n", name);
                fail(2);
                break;
            }
#endif
            if (verbose || err)
                fprintf(stderr, "dos: load overlay %s at %04x -> %d\n", name, RW(ES, BX), err);
            if (err) fail((uint16_t)err);
            else set_cf(0);
        } else {
            if (verbose)
                fprintf(stderr, "dos: exec %s (%02x) refused\n", name, AL);
            fail(2);
        }
        break;
    case 0x4C:
        machine_exit(AL);
        break;
    case 0x4D: AX = 0; break;
    case 0x4E: {
        dos_name(DS, DX, find_pattern, sizeof find_pattern);
        find_attr = (uint8_t)CX;
        find_count = plat_list_game_files("", find_names, 512);
        find_pos = 0;
        if (find_next()) set_cf(0);
        else fail(18);
        break;
    }
    case 0x4F:
        if (find_next()) set_cf(0);
        else fail(18);
        break;
    case 0x50: break;
    case 0x51:
    case 0x62: BX = PSP_SEG; break;
    case 0x56: {
        char to[64];
        dos_name(DS, DX, name, sizeof name);
        dos_name(ES, DI, to, sizeof to);
        if (plat_rename_game_file(name, to) == 0) set_cf(0);
        else fail(2);
        break;
    }
    case 0x57:
        if (AL == 0) { CX = 0; DX = (uint16_t)((1994 - 1980) << 9 | 1 << 5 | 1); }
        set_cf(0);
        break;
    case 0x59: AX = 0; BH = 0; BL = 0; CH = 0; break;
    case 0x29: AL = 0; break;   /* parse a file name into an FCB: left blank (the C library's exec) */
    case 0x52:  /* the list of lists: only the first MCB's segment, before it (the library's exec) */
        WW(LIST_OF_LISTS_SEG, LIST_OF_LISTS_OFF - 2, PSP_SEG - 1);
        ES = LIST_OF_LISTS_SEG;
        BX = LIST_OF_LISTS_OFF;
        break;
    case 0x67: set_cf(0); break;   /* the handle count: accepted */
    default:
        fprintf(stderr, "recol: unimplemented DOS function %02x (ax=%04x)\n", ah, AX);
        fail(1);
        break;
    }
}

/* ---- the journal of the replacements' verification (src/game/lift.c) ----
 * The original of a replaced function runs first and its DOS calls are recorded (the inputs that
 * matter, the registers and the memory after); the replacement then runs from the same state and
 * its DOS calls are matched against the record and given the recorded results without running
 * again (a file read twice would move on, a file written twice...): the files stay as the
 * original left them, and a replacement making other calls is reported. */
typedef struct {
    uint16_t in[6];             /* AX, BX, CX, DX, DS and a checksum of the data read from memory */
    uint32_t buffer;            /* a read's DS:DX: the data goes to the replay's buffer */
    Cpu out;
    uint16_t out_flags;
    uint32_t changed_count, changed_start;
} JournalCall;
static int journal_mode;        /* 0 off, 1 recording, 2 replaying */
static JournalCall *journal;
static int journal_count, journal_capacity, journal_next, journal_mismatch;
static uint32_t *journal_changed;   /* address << 8 | value */
static uint32_t journal_changed_count, journal_changed_capacity;
static uint8_t *journal_before;

static uint16_t journal_checksum(uint16_t seg, uint16_t off, uint16_t count, int string)
{
    uint16_t sum = 0;
    for (uint32_t i = 0; string ? i < 128 : i < count; i++) {
        uint8_t b = RB(seg, (uint16_t)(off + i));
        sum = (uint16_t)((sum << 3 | sum >> 13) + b);
        if (string && !b)
            break;
    }
    return sum;
}

/* The inputs of the call that decide what it does. */
static void journal_inputs(uint16_t in[6])
{
    uint8_t ah = AH;
    memset(in, 0, 6 * sizeof *in);
    in[0] = AX;
    switch (ah) {
    case 0x3C: case 0x5B: in[2] = CX; /* fall through */
    case 0x3D: case 0x41: case 0x43: case 0x4B:
        in[5] = journal_checksum(DS, DX, 0, 1);
        break;
    case 0x4E: in[2] = CX; in[5] = journal_checksum(DS, DX, 0, 1); break;
    case 0x3E: case 0x44: case 0x42: in[1] = BX; in[2] = CX; in[3] = DX; break;
    case 0x3F: in[1] = BX; in[2] = CX; break;
    case 0x40: in[1] = BX; in[2] = CX; in[5] = journal_checksum(DS, DX, CX, 0); break;
    case 0x1A: in[3] = DX; in[4] = DS; break;
    case 0x2F: case 0x4F: case 0x2A: case 0x2C: case 0x30: case 0x19: break;
    default: in[1] = BX; in[2] = CX; in[3] = DX; break;
    }
    if (ah == 0x3E || ah == 0x44)
        in[2] = in[3] = 0;
    if (ah == 0x3E || ah == 0x2F || ah == 0x4F || ah == 0x1A || ah == 0x41 || ah == 0x3F || ah == 0x40 || ah == 0x4E)
        in[0] = (uint16_t)(ah << 8);
}

void dos_journal_record(void)
{
    journal_mode = 1;
    journal_count = 0;
    journal_changed_count = 0;
}

void dos_journal_replay(void)
{
    journal_mode = 2;
    journal_next = 0;
    journal_mismatch = 0;
}

int dos_journal_end(char *buf, size_t size)
{
    int mode = journal_mode;
    journal_mode = 0;
    if (mode != 2)
        return 0;
    if (journal_mismatch) {
        snprintf(buf, size, " DOS call %d differs", journal_mismatch);
        return 1;
    }
    if (journal_next != journal_count) {
        snprintf(buf, size, " DOS calls %d != %d", journal_count, journal_next);
        return 1;
    }
    return 0;
}

void dos_int21(void)
{
    if (journal_mode == 1) {
        if (journal_count == journal_capacity) {
            journal_capacity = journal_capacity ? 2 * journal_capacity : 16;
            journal = realloc(journal, (size_t)journal_capacity * sizeof *journal);
        }
        if (!journal_before)
            journal_before = malloc(MEM_SIZE);
        JournalCall *call = &journal[journal_count++];
        journal_inputs(call->in);
        call->buffer = LIN(DS, DX);
        memcpy(journal_before, mem, MEM_SIZE);
        dos_int21_run();
        call->out = cpu;
        call->out_flags = cpu_get_flags();
        call->changed_start = journal_changed_count;
        for (uint32_t a = 0; a < MEM_SIZE; a++)
            if (mem[a] != journal_before[a]) {
                if (journal_changed_count == journal_changed_capacity) {
                    journal_changed_capacity = journal_changed_capacity ? 2 * journal_changed_capacity : 4096;
                    journal_changed = realloc(journal_changed, journal_changed_capacity * sizeof *journal_changed);
                }
                journal_changed[journal_changed_count++] = a << 8 | mem[a];
            }
        call->changed_count = journal_changed_count - call->changed_start;
        return;
    }
    if (journal_mode == 2) {
        uint16_t in[6];
        journal_inputs(in);
        if (journal_mismatch || journal_next >= journal_count || memcmp(in, journal[journal_next].in, sizeof in)) {
            if (!journal_mismatch) {
                journal_mismatch = journal_next + 1;
                if (getenv("RECOL_JOURNAL_DEBUG")) {
                    fprintf(stderr, "journal %d of %d: now %04x %04x %04x %04x %04x %04x\n", journal_next, journal_count,
                            in[0], in[1], in[2], in[3], in[4], in[5]);
                    for (int k = 0; k < journal_count; k++)
                        fprintf(stderr, "  rec %d: %04x %04x %04x %04x %04x %04x\n", k, journal[k].in[0], journal[k].in[1],
                                journal[k].in[2], journal[k].in[3], journal[k].in[4], journal[k].in[5]);
                }
            }
            journal_next++;
            AX = 1;
            set_cf(1);
            return;
        }
        JournalCall *call = &journal[journal_next++];
        /* a read's data goes where this call reads to */
        uint32_t shift = AH == 0x3F ? LIN(DS, DX) - call->buffer : 0;
        cpu.a = call->out.a;
        cpu.b = call->out.b;
        cpu.c = call->out.c;
        cpu.d = call->out.d;
        cpu.es = call->out.es;
        cpu_set_flags(call->out_flags);
        for (uint32_t i = 0; i < call->changed_count; i++) {
            uint32_t entry = journal_changed[call->changed_start + i];
            uint32_t address = (entry >> 8) + shift;
            if (address < MEM_SIZE)
                mem[address] = (uint8_t)entry;
        }
        return;
    }
    dos_int21_run();
}

static char command_line[128];
static int command_line_set;

void dos_set_command_line(const char *tail)
{
    snprintf(command_line, sizeof command_line, "%s", tail ? tail : "");
    command_line_set = 1;
}

void dos_init(void)
{
    verbose = getenv("RECOL_TRACE_DOS") != NULL;
    mcb_init();
    /* PSP */
    WW(PSP_SEG, 0, 0x20CD);
    WW(PSP_SEG, 2, MEM_TOP - 1);
    WW(PSP_SEG, 0x2C, ENV_SEG);
    WB(PSP_SEG, 0x80, 0);
    WB(PSP_SEG, 0x81, 0x0D);
    /* The command line's tail (" -k -m:map": the game's options, program_main): the one the
     * program chained to was given (programs.c), else RECOL_COMMAND_LINE's, for tests. */
    const char *tail = command_line_set ? command_line : getenv("RECOL_COMMAND_LINE");
    if (tail && *tail) {
        size_t n = strlen(tail) < 126 ? strlen(tail) : 126;
        WB(PSP_SEG, 0x80, (uint8_t)(n + 1));
        WB(PSP_SEG, 0x81, ' ');
        for (size_t i = 0; i < n; i++)
            WB(PSP_SEG, (uint16_t)(0x82 + i), (uint8_t)tail[i]);
        WB(PSP_SEG, (uint16_t)(0x82 + n), 0x0D);
    }
    for (int i = 0; i < 20; i++)
        WB(PSP_SEG, (uint16_t)(0x18 + i), (uint8_t)(i < 5 ? i : 0xFF));
    WW(PSP_SEG, 0x32, 20);
    WW(PSP_SEG, 0x34, 0x18);
    WW(PSP_SEG, 0x36, PSP_SEG);
    /* Environment: one variable, then the program's path (argv[0]). */
    static const char env[] = "PATH=C:\\\0\0\1\0C:\\VICEROY.EXE";
    for (size_t i = 0; i < sizeof env; i++)
        WB(ENV_SEG, (uint16_t)i, (uint8_t)env[i]);
    dta_seg = PSP_SEG;
    dta_off = 0x80;
}
