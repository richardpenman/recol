/* The FAB compression of MADSPACK files (segments 1176-1195, 11b5): the decoders and the
 * procedures that feed them (memory or a file, within limits).
 *
 * The compressed data: "FAB", a byte n (10 to 13: the window is 2^n bytes), then a stream of
 * 16-bit words of flag bits (low bit first) interleaved with the bytes they describe:
 *   1        a literal byte follows;
 *   0 0 b b  a copy of bb + 2 bytes from 256 - byte back (the byte follows);
 *   0 1      a word follows: its top 16 - n bits (with the bits above set) the distance back
 *            (as a negative offset), its low bits a count c: c + 2 bytes, or if 0 a byte
 *            follows: 0 the end, 1 nothing (the pointers normalised), else that + 1 bytes.
 * A word of flags is read when the previous one's 15th bit has been used (its 16th comes after).
 *
 * The decoders keep their state in registers, as the originals (BP the flags, DX their count),
 * and call the input and output procedures (madspack_read_memory ...: callbacks reached through
 * far pointers) with the registers the originals have then, so that what reaches DOS is the
 * same. madspack_fab_decode_streams works in a buffer of its own (the work buffer, paragraph
 * aligned): the input in 0x800 bytes at 0x1c, the output in 0x1000 bytes at 0x281c after the
 * window; madspack_fab_decode_to_memory reads into it (0x800 bytes at 0x10) and writes to
 * memory; madspack_fab_decode_memory goes from memory to memory. */
#include "frame.h"

enum {
    FAB_SEGMENT = 0x11b5,
    /* the work buffer's fields (madspack_fab_decode_streams) */
    FAB_CALLER_BP = 0x00, FAB_CALLER_DS = 0x02,
    FAB_DISTANCE_SHIFT = 0x04,          /* byte: 16 - n */
    FAB_COUNT_MASK = 0x05,              /* byte: 2^(16-n) - 1 */
    FAB_DISTANCE_HIGH = 0x06,           /* byte: 0xff << (n - 8) */
    FAB_WINDOW = 0x08,                  /* word: 2^n */
    FAB_WINDOW_PARAGRAPHS = 0x0a,       /* word: 2^(n-4) */
    FAB_READ_PROC = 0x0c,               /* far procedures */
    FAB_WRITE_PROC = 0x10,
    FAB_TRANSFER = 0x14,                /* word: the bytes a procedure is asked for or given */
    FAB_TOTAL = 0x16,                   /* long: the bytes written */
    FAB_INPUT = 0x1c,                   /* 0x800 bytes */
    FAB_INPUT_LAST = 0x81b,
    FAB_OUTPUT = 0x281c,                /* 0x1000 bytes */
    FAB_OUTPUT_LAST = 0x381b,
    FAB_OUTPUT_SIZE = 0x1000,
    FAB_INPUT_SIZE = 0x800,
    /* madspack_fab_decode_to_memory's: the transfer word at 0x0c, the input at 0x10 */
    FAB2_TRANSFER = 0x0c,
    FAB2_INPUT = 0x10,
    FAB2_INPUT_LAST = 0x80f,
    FAB2_READ_PROC = 0x0250,            /* in the code segment: the read procedure */
    FAB3_PARAMETERS = 0x0458,           /* in the code segment: madspack_fab_decode_memory's
                                           shift, mask, high bits (0x45a), window (0x45c) and
                                           its paragraphs (0x45e) */
    FAB_SIGNATURE = 0x4146,             /* "FA" */
};

typedef enum { FAB_STREAMS, FAB_TO_MEMORY, FAB_MEMORY } FabVariant;

/* Where each variant calls its input procedure (the return addresses pushed). */
enum { SITE_FLAGS, SITE_LITERAL, SITE_BIT_1, SITE_BIT_2, SITE_BIT_3, SITE_SHORT, SITE_LONG, SITE_CODE, SITE_COUNT };

typedef struct {
    FabVariant variant;
    uint16_t input_last;
    RecompFn refill;
    uint16_t returns[SITE_COUNT];
    /* where the parameters are: the work buffer (DS) or the code segment */
    uint16_t parameters_segment, parameters;
} FabDecoder;

static void fab_refill(const FabDecoder *decoder, uint16_t return_offset)
{
    PUSH(return_offset);
    decoder->refill();
}

static void fab_flush(uint16_t return_offset)
{
    PUSH(return_offset);
    madspack_fab_flush_output();
}

/* lodsw / lodsb, the input refilled first when at its end. */
static void fab_load_word(const FabDecoder *decoder, int site)
{
    if (decoder->refill && SI >= decoder->input_last)
        fab_refill(decoder, decoder->returns[site]);
    AX = RW(DS, SI);
    SI = (uint16_t)(SI + 2);
}
static void fab_load_byte(const FabDecoder *decoder, int site)
{
    if (decoder->refill && SI > decoder->input_last)
        fab_refill(decoder, decoder->returns[site]);
    AL = RB(DS, SI);
    SI++;
}

/* stosb, the output written out first when full (madspack_fab_decode_streams). */
static void fab_store(const FabDecoder *decoder, uint16_t flush_return)
{
    if (decoder->variant == FAB_STREAMS && DI > FAB_OUTPUT_LAST)
        fab_flush(flush_return);
    WB(ES, DI, AL);
    DI++;
}

/* The next flag bit (rcr bp, 1): a new word read when DX counts down to 0. */
static int fab_bit(const FabDecoder *decoder, int site)
{
    DX--;
    if (DX == 0) {
        fab_load_word(decoder, site);
        DL = 0x10;
        int bit = BP & 1;
        BP = AX;
        return bit;
    }
    int bit = BP & 1;
    BP = (uint16_t)(BP >> 1);
    return bit;
}

static uint8_t fab_parameter_byte(const FabDecoder *decoder, uint16_t field)
{
    return RB(decoder->parameters_segment, (uint16_t)(decoder->parameters + field));
}
static uint16_t fab_parameter_word(const FabDecoder *decoder, uint16_t field)
{
    return RW(decoder->parameters_segment, (uint16_t)(decoder->parameters + field));
}

/* The header's second word (AX: 'B' and n) checked and the parameters set; 0 if not FAB. */
static int fab_parameters(const FabDecoder *decoder)
{
    if (AL != 'B' || AH < 0xa || AH > 0xd)
        return 0;
    /* (from the parameters' start: the shift, the mask, the high bits, the window (+4) and its
       paragraphs (+6)) */
    uint16_t seg = decoder->parameters_segment, at = decoder->parameters;
    enum { high = 2, window = 4 };
    uint8_t n = AH;
    CL = (uint8_t)(0x10 - n);
    WB(seg, at, CL);
    AL = (uint8_t)((1u << CL) - 1);
    WB(seg, (uint16_t)(at + 1), AL);
    CL = n;
    AX = (uint16_t)(1u << CL);
    WW(seg, (uint16_t)(at + window), AX);
    CL = (uint8_t)(CL - 4);
    AX = (uint16_t)(1u << CL);
    WW(seg, (uint16_t)(at + window + 2), AX);
    CL = (uint8_t)(CL - 4);
    AL = (uint8_t)(0xff << CL);
    WB(seg, (uint16_t)(at + high), AL);
    return 1;
}

/* The pointers normalised (code 1 of madspack_fab_decode_to_memory and _memory): the output's
 * offset brought down to below the window + 16, and the input's below 16. */
static void fab_normalise(const FabDecoder *decoder)
{
    BX = DI;
    DI = (uint16_t)((DI & 0xf) + fab_parameter_word(decoder, 4));
    CL = 4;
    BX = (uint16_t)(BX >> 4);
    AX = (uint16_t)(ES + BX - fab_parameter_word(decoder, 6));
    ES = AX;
    if (decoder->variant == FAB_MEMORY) {
        BX = SI;
        SI &= 0xf;
        BX = (uint16_t)(BX >> CL);
        AX = (uint16_t)(DS + BX);
        DS = AX;
    }
}

/* The stream decoded from the flags word (in AX) on; returns at the end code. */
static void fab_decode(const FabDecoder *decoder)
{
    BP = AX;
    DX = 0x10;
    for (;;) {
        if (fab_bit(decoder, SITE_FLAGS)) {
            if (decoder->variant == FAB_MEMORY) {
                WB(ES, DI, RB(DS, SI));
                SI++;
                DI++;
            } else {
                fab_load_byte(decoder, SITE_LITERAL);
                fab_store(decoder, 0x00fb);
            }
            continue;
        }
        CX = 0;
        if (!fab_bit(decoder, SITE_BIT_1)) {
            CX = (uint16_t)((CX << 1) | fab_bit(decoder, SITE_BIT_2));
            CX = (uint16_t)((CX << 1) | fab_bit(decoder, SITE_BIT_3));
            CX = (uint16_t)(CX + 2);
            fab_load_byte(decoder, SITE_SHORT);
            BH = 0xff;
            BL = AL;
        } else {
            fab_load_word(decoder, SITE_LONG);
            BX = AX;
            CL = fab_parameter_byte(decoder, 0);
            BH = (uint8_t)(BH >> CL);
            BH |= fab_parameter_byte(decoder, 2);
            AH &= fab_parameter_byte(decoder, 1);
            if (AH == 0) {
                fab_load_byte(decoder, SITE_CODE);
                if (AL == 0)
                    return;
                if (AL == 1) {
                    if (decoder->variant != FAB_STREAMS)
                        fab_normalise(decoder);
                    continue;
                }
                CL = AL;
                CX++;
            } else {
                CL = AH;
                CX = (uint16_t)(CX + 2);
            }
        }
        do {
            AL = RB(ES, (uint16_t)(BX + DI));
            fab_store(decoder, 0x018a);
        } while (--CX);
    }
}

/* The linear address of ES:DI less that of the far pointer (the bytes written), into the long the
 * first argument points to. */
static void fab_store_written(uint16_t from_offset, uint16_t from_segment, uint16_t result_offset,
                              uint16_t result_segment)
{
    uint32_t end = ((uint32_t)ES << 4) + DI, start = ((uint32_t)from_segment << 4) + from_offset;
    DX = (uint16_t)(end >> 16);
    AX = (uint16_t)end;
    BX = (uint16_t)(start >> 16);
    CX = (uint16_t)start;
    uint32_t written = end - start;
    AX = (uint16_t)written;
    DX = (uint16_t)(written >> 16);
    DS = result_segment;
    SI = result_offset;
    WW(DS, SI, AX);
    WW(DS, (uint16_t)(SI + 2), DX);
}

/* The work buffer's segment (its offset rounded up to a paragraph), 0 if none. */
static uint16_t fab_work_segment(void)
{
    AX = frame_arg(0);
    ES = frame_arg(1);
    AX = (uint16_t)((uint16_t)(AX + 0xf) >> 4);
    DX = (uint16_t)(ES + AX);
    return DX;
}

/* The caller's BP and DS kept at the work buffer's start (DS: the work buffer from then on). */
static void fab_enter_work(void)
{
    PUSH(BP);
    PUSH(DS);
    DS = DX;
    WW(DS, FAB_CALLER_DS, POP());
    WW(DS, FAB_CALLER_BP, POP());
}

/* Decodes from the read procedure to the write procedure through the work buffer: 0, 0x16 not
 * FAB, 0x382c no work buffer; the bytes written at the work buffer's (unaligned) start. */
static void decode_streams_body(void)
{
    static const FabDecoder decoder = {
        FAB_STREAMS, FAB_INPUT_LAST, madspack_fab_refill_input,
        {0x00db, 0x00f1, 0x010c, 0x0125, 0x013e, 0x0156, 0x0167, 0x0199}, 0, FAB_DISTANCE_SHIFT};
    FabDecoder work = decoder;
    if (!fab_work_segment()) {
        AX = 0x382c;
        return;
    }
    fab_enter_work();
    work.parameters_segment = DS;
    AX = frame_arg(4);
    ES = frame_arg(5);
    WW(DS, FAB_READ_PROC, AX);
    WW(DS, FAB_READ_PROC + 2, ES);
    AX = frame_arg(2);
    ES = frame_arg(3);
    WW(DS, FAB_WRITE_PROC, AX);
    WW(DS, FAB_WRITE_PROC + 2, ES);
    SI = FAB_INPUT + FAB_INPUT_SIZE;
    DI = FAB_OUTPUT;
    ES = DX;
    AX = 0;
    WW(DS, FAB_TOTAL, 0);
    WW(DS, FAB_TOTAL + 2, 0);
    static const uint16_t header_returns[3] = {0x0065, 0x0074, 0x00bc};
    FabDecoder header = work;
    header.returns[SITE_FLAGS] = header_returns[0];
    fab_load_word(&header, SITE_FLAGS);
    if (AX != FAB_SIGNATURE) {
        AX = 0x16;
        return;
    }
    header.returns[SITE_FLAGS] = header_returns[1];
    fab_load_word(&header, SITE_FLAGS);
    if (!fab_parameters(&work)) {
        AX = 0x16;
        return;
    }
    header.returns[SITE_FLAGS] = header_returns[2];
    fab_load_word(&header, SITE_FLAGS);
    fab_decode(&work);
    fab_flush(0x01ad);
    BP = RW(DS, FAB_CALLER_BP);
    SI = FAB_TOTAL;
    DI = frame_arg(0);
    ES = frame_arg(1);
    for (int i = 0; i < 2; i++) {
        WW(ES, DI, RW(DS, SI));
        SI = (uint16_t)(SI + 2);
        DI = (uint16_t)(DI + 2);
    }
    AX = 0;
}

LIFTED_FAR_POPPING(madspack_fab_decode_streams, 12) /* int (void far *work, write procedure, read procedure) */
{
    frame_enter(0);
    PUSH(SI);
    PUSH(DI);
    PUSH(DS);
    decode_streams_body();
    DS = POP();
    DI = POP();
    SI = POP();
    frame_leave();
}

/* The input's last 0x800 bytes asked of the read procedure (the byte not read yet kept before
 * them). */
LIFTED_NEAR(madspack_fab_refill_input) /* void (DS: the work buffer, SI: the input's end) */
{
    AL = RB(DS, SI);
    SI = (uint16_t)(SI - FAB_INPUT_SIZE);
    WB(DS, SI, AL);
    WW(DS, FAB_TRANSFER, FAB_INPUT_SIZE);
    PUSH(BX); PUSH(CX); PUSH(DX); PUSH(SI); PUSH(DI); PUSH(DS); PUSH(ES); PUSH(BP);
    PUSH(DS);
    PUSH(FAB_INPUT);
    PUSH(DS);
    PUSH(FAB_TRANSFER);
    BP = RW(DS, FAB_CALLER_BP);
    DS = RW(DS, FAB_CALLER_DS);
    PUSH(FAB_SEGMENT);
    PUSH(0x01ee);
    cpu_call_far(RW(ES, FAB_READ_PROC + 2), RW(ES, FAB_READ_PROC));
    BP = POP(); ES = POP(); DS = POP(); DI = POP(); SI = POP(); DX = POP(); CX = POP(); BX = POP();
}

/* The output (DI - FAB_OUTPUT bytes) given to the write procedure; a full one's last window moved
 * before it. */
LIFTED_NEAR(madspack_fab_flush_output) /* void (DS = ES: the work buffer, DI: the output's end) */
{
    DI = (uint16_t)(DI - FAB_OUTPUT);
    WW(DS, FAB_TRANSFER, DI);
    uint32_t total = (RW(DS, FAB_TOTAL) | (uint32_t)RW(DS, FAB_TOTAL + 2) << 16) + DI;
    WW(DS, FAB_TOTAL, (uint16_t)total);
    WW(DS, FAB_TOTAL + 2, (uint16_t)(total >> 16));
    PUSH(AX); PUSH(BX); PUSH(CX); PUSH(DX); PUSH(SI); PUSH(DI); PUSH(DS); PUSH(ES); PUSH(BP);
    PUSH(ES);
    PUSH(FAB_OUTPUT);
    PUSH(DS);
    PUSH(FAB_TRANSFER);
    BP = RW(DS, FAB_CALLER_BP);
    DS = RW(DS, FAB_CALLER_DS);
    PUSH(FAB_SEGMENT);
    PUSH(0x0226);
    cpu_call_far(RW(ES, FAB_WRITE_PROC + 2), RW(ES, FAB_WRITE_PROC));
    BP = POP(); ES = POP(); DS = POP(); DI = POP(); SI = POP(); DX = POP(); CX = POP(); BX = POP(); AX = POP();
    if (RW(DS, FAB_TRANSFER) == FAB_OUTPUT_SIZE) {
        PUSH(CX);
        PUSH(SI);
        CX = RW(DS, FAB_WINDOW);
        SI = (uint16_t)(FAB_OUTPUT + FAB_OUTPUT_SIZE - CX);
        DI = (uint16_t)(FAB_OUTPUT - CX);
        for (CX = (uint16_t)(CX >> 1); CX; CX--) {
            WW(ES, DI, RW(DS, SI));
            SI = (uint16_t)(SI + 2);
            DI = (uint16_t)(DI + 2);
        }
        SI = POP();
        CX = POP();
    }
}

/* Decodes from the read procedure to memory (the input through the work buffer): 0, 0x16 not FAB,
 * 0x820 no work buffer; the bytes written at the work buffer's (unaligned) start. */
static void decode_to_memory_body(void)
{
    static const FabDecoder decoder = {
        FAB_TO_MEMORY, FAB2_INPUT_LAST, madspack_fab_refill_input_2,
        {0x0316, 0x032c, 0x033e, 0x0357, 0x0370, 0x0388, 0x0399, 0x03c2}, 0, FAB_DISTANCE_SHIFT};
    FabDecoder work = decoder;
    if (!fab_work_segment()) {
        AX = 0x820;
        return;
    }
    fab_enter_work();
    work.parameters_segment = DS;
    AX = frame_arg(4);
    ES = frame_arg(5);
    WW(FAB_SEGMENT, FAB2_READ_PROC, AX);
    WW(FAB_SEGMENT, FAB2_READ_PROC + 2, ES);
    SI = FAB2_INPUT + FAB_INPUT_SIZE;
    DI = frame_arg(2);
    ES = frame_arg(3);
    FabDecoder header = work;
    header.returns[SITE_FLAGS] = 0x02a0;
    fab_load_word(&header, SITE_FLAGS);
    if (AX != FAB_SIGNATURE) {
        AX = 0x16;
        return;
    }
    header.returns[SITE_FLAGS] = 0x02af;
    fab_load_word(&header, SITE_FLAGS);
    if (!fab_parameters(&work)) {
        AX = 0x16;
        return;
    }
    header.returns[SITE_FLAGS] = 0x02f7;
    fab_load_word(&header, SITE_FLAGS);
    fab_decode(&work);
    BP = RW(DS, FAB_CALLER_BP);
    uint16_t end_segment = ES, end_offset = DI;
    ES = frame_arg(3);
    DI = frame_arg(2);
    uint16_t to_segment = ES, to_offset = DI;
    ES = end_segment;
    DI = end_offset;
    fab_store_written(to_offset, to_segment, frame_arg(0), frame_arg(1));
    ES = to_segment;
    DI = to_offset;
    AX = 0;
}

LIFTED_FAR_POPPING(madspack_fab_decode_to_memory, 12) /* int (void far *work, void far *to, read procedure) */
{
    frame_enter(0);
    PUSH(SI);
    PUSH(DI);
    PUSH(DS);
    decode_to_memory_body();
    DS = POP();
    DI = POP();
    SI = POP();
    frame_leave();
}

LIFTED_NEAR(madspack_fab_refill_input_2) /* void (DS: the work buffer, SI: the input's end) */
{
    AL = RB(DS, SI);
    SI = (uint16_t)(SI - FAB_INPUT_SIZE);
    WB(DS, SI, AL);
    WW(DS, FAB2_TRANSFER, FAB_INPUT_SIZE);
    PUSH(BX); PUSH(CX); PUSH(DX); PUSH(SI); PUSH(DI); PUSH(DS); PUSH(ES); PUSH(BP);
    PUSH(DS);
    PUSH(FAB2_INPUT);
    PUSH(DS);
    PUSH(FAB2_TRANSFER);
    BP = RW(DS, FAB_CALLER_BP);
    DS = RW(DS, FAB_CALLER_DS);
    PUSH(FAB_SEGMENT);
    PUSH(0x044f);
    cpu_call_far(RW(FAB_SEGMENT, FAB2_READ_PROC + 2), RW(FAB_SEGMENT, FAB2_READ_PROC));
    BP = POP(); ES = POP(); DS = POP(); DI = POP(); SI = POP(); DX = POP(); CX = POP(); BX = POP();
}

/* Decodes from memory to memory: 0, 0x16 not FAB (then, as the original, with DS, DI and SI
 * popped one place off), 4 no result pointer; the bytes written into *written. */
LIFTED_FAR_POPPING(madspack_fab_decode_memory, 12) /* int (long far *written, void far *to, void far *from) */
{
    static const FabDecoder decoder = {
        FAB_MEMORY, 0, NULL, {0}, FAB_SEGMENT, FAB3_PARAMETERS};
    frame_enter(0);
    PUSH(SI);
    PUSH(DI);
    PUSH(DS);
    DI = frame_arg(0);
    ES = frame_arg(1);
    if (!(ES | DI)) {
        AX = 4;
        goto done;
    }
    PUSH(BP);
    SI = frame_arg(4);
    DS = frame_arg(5);
    DI = frame_arg(2);
    ES = frame_arg(3);
    AX = RW(DS, SI);
    SI = (uint16_t)(SI + 2);
    if (AX != FAB_SIGNATURE)
        goto not_fab;
    AX = RW(DS, SI);
    SI = (uint16_t)(SI + 2);
    if (!fab_parameters(&decoder))
        goto not_fab;
    AX = RW(DS, SI);
    SI = (uint16_t)(SI + 2);
    fab_decode(&decoder);
    BP = POP();
    fab_store_written(frame_arg(2), frame_arg(3), frame_arg(0), frame_arg(1));
    AX = 0;
    goto done;
not_fab:
    AX = 0x16;
done:
    DS = POP();
    DI = POP();
    SI = POP();
    frame_leave();
}

/* ---- the procedures feeding the decoders ---- */

static uint32_t data_long(uint16_t offset) { return data_word(offset) | (uint32_t)data_word((uint16_t)(offset + 2)) << 16; }
static void set_data_long(uint16_t offset, uint32_t value)
{
    set_data_word(offset, (uint16_t)value);
    set_data_word((uint16_t)(offset + 2), (uint16_t)(value >> 16));
}

/* The count asked limited to what the limit (a long, -1: none) leaves, taken off it. */
static uint16_t take_from_limit(uint16_t limit, uint16_t count, int *none_left)
{
    AX = data_word(limit);
    DX = data_word((uint16_t)(limit + 2));
    *none_left = 0;
    if (DX == 0xffff)
        return count;
    if (!(AX | DX)) {
        *none_left = 1;
        return count;
    }
    if (DX == 0 && count > AX)
        count = AX;
    uint32_t left = data_long(limit) - count;
    AX = (uint16_t)left;
    DX = (uint16_t)(left >> 16);
    set_data_long(limit, left);
    return count;
}

/* Up to *count bytes from MADSPACK_INPUT_POINTER (within MADSPACK_INPUT_LIMIT) to `to`: how many. */
LIFTED_FAR_POPPING(madspack_read_memory, 8) /* int (int far *count, void far *to) */
{
    frame_enter(2);
    PUSH(DI);
    PUSH(SI);
    DI = frame_arg(0);
    ES = frame_arg(1);
    int none_left;
    CX = take_from_limit(MADSPACK_INPUT_LIMIT, RW(ES, DI), &none_left);
    if (none_left)
        AX = 0;
    else {
        set_data_long(MADSPACK_INPUT_COUNT, data_long(MADSPACK_INPUT_COUNT) + CX);
        AX = CX;
        if (CX) {
            FarPointer from = data_far_pointer(MADSPACK_INPUT_POINTER);
            DI = frame_arg(2);
            ES = frame_arg(3);
            SI = from.offset;
            for (; CX; CX--) {
                WB(ES, DI, RB(from.segment, SI));
                SI++;
                DI++;
            }
            DX = SI;
            set_data_word(MADSPACK_INPUT_POINTER, DX);
        }
    }
    slw(2, AX);
    call_far_function_popping(far_pointer_normalize, 2, data_word(MADSPACK_INPUT_POINTER),
                              data_word(MADSPACK_INPUT_POINTER + 2));
    set_data_word(MADSPACK_INPUT_POINTER, AX);
    set_data_word(MADSPACK_INPUT_POINTER + 2, DX);
    AX = lw(2);
    lift_result_long = 0;
    SI = POP();
    DI = POP();
    frame_leave();
}

/* *count bytes from `from` to MADSPACK_OUTPUT_POINTER (within MADSPACK_OUTPUT_LIMIT); returns the
 * pointer's new offset (normalised). */
LIFTED_FAR_POPPING(madspack_write_memory, 8) /* int (int far *count, void far *from) */
{
    PUSH(BP);
    BP = SP;
    PUSH(DI);
    PUSH(SI);
    DI = frame_arg(0);
    ES = frame_arg(1);
    int none_left;
    CX = take_from_limit(MADSPACK_OUTPUT_LIMIT, RW(ES, DI), &none_left);
    if (!none_left) {
        set_data_long(MADSPACK_OUTPUT_COUNT, data_long(MADSPACK_OUTPUT_COUNT) + CX);
        AX = CX;
        if (CX) {
            FarPointer to = data_far_pointer(MADSPACK_OUTPUT_POINTER);
            DI = to.offset;
            ES = to.segment;
            SI = frame_arg(2);
            uint16_t from_segment = frame_arg(3);
            for (; CX; CX--) {
                WB(ES, DI, RB(from_segment, SI));
                SI++;
                DI++;
            }
            DX = DI;
            set_data_word(MADSPACK_OUTPUT_POINTER, DX);
        }
    }
    call_far_function_popping(far_pointer_normalize, 2, data_word(MADSPACK_OUTPUT_POINTER),
                              data_word(MADSPACK_OUTPUT_POINTER + 2));
    set_data_word(MADSPACK_OUTPUT_POINTER, AX);
    set_data_word(MADSPACK_OUTPUT_POINTER + 2, DX);
    lift_result_long = 0;
    SI = POP();
    DI = POP();
    SP = BP;
    BP = POP();
}

/* The count asked limited to what the limit (a long, negative: none) leaves. */
static uint16_t limited_count(uint16_t limit, uint16_t count)
{
    if ((int16_t)data_word((uint16_t)(limit + 2)) < 0)
        return count;
    int32_t left = (int32_t)data_long(limit);
    DX = 0;
    if ((int32_t)count > left) {
        DX = (uint16_t)((uint32_t)left >> 16);
        return (uint16_t)left;
    }
    return count;
}

/* Up to *count bytes (within MADSPACK_INPUT_LIMIT) read from MADSPACK_INPUT_FILE to `to`: how
 * many. */
LIFTED_FAR_POPPING(madspack_read_file, 8) /* int (int far *count, void far *to) */
{
    PUSH(BP);
    BP = SP;
    PUSH(SI);
    BX = frame_arg(0);
    ES = frame_arg(1);
    SI = limited_count(MADSPACK_INPUT_LIMIT, RW(ES, BX));
    if (SI) {
        AX = 1;
        DX = 0;
        BX = data_word(MADSPACK_INPUT_FILE);
        call_far_function_popping(file_read_far_block, 4, SI, 0, frame_arg(2), frame_arg(3));
        SI = AX;
        if ((int32_t)data_long(MADSPACK_INPUT_LIMIT) > 0)
            set_data_long(MADSPACK_INPUT_LIMIT, data_long(MADSPACK_INPUT_LIMIT) - SI);
        AX = 0;
        set_data_long(MADSPACK_INPUT_COUNT, data_long(MADSPACK_INPUT_COUNT) + SI);
    }
    AX = SI;
    lift_result_long = 0;
    SI = POP();
    BP = POP();
}

/* *count bytes (within MADSPACK_OUTPUT_LIMIT) from `from` written to MADSPACK_OUTPUT_FILE: how
 * many (0 if not written). */
LIFTED_FAR_POPPING(madspack_write_file, 8) /* int (int far *count, void far *from) */
{
    frame_enter(4);
    PUSH(SI);
    BX = frame_arg(0);
    ES = frame_arg(1);
    SI = limited_count(MADSPACK_OUTPUT_LIMIT, RW(ES, BX));
    if (SI) {
        AX = SI;
        DX = 0;
        slw(4, AX);
        slw(2, DX);
        BX = data_word(MADSPACK_OUTPUT_FILE);
        call_far_function_popping(file_write_far_block, 4, 1, 0, frame_arg(2), frame_arg(3));
        if (!(DX | AX))
            SI = 0;
        else {
            if ((int32_t)data_long(MADSPACK_OUTPUT_LIMIT) > 0)
                set_data_long(MADSPACK_OUTPUT_LIMIT, data_long(MADSPACK_OUTPUT_LIMIT) - lw(4));
            AX = lw(4);
            DX = lw(2);
            set_data_long(MADSPACK_OUTPUT_COUNT, data_long(MADSPACK_OUTPUT_COUNT) + lw(4));
        }
    }
    AX = SI;
    lift_result_long = 0;
    SI = POP();
    frame_leave();
}

/* The FAB coder's entries (none to compress; the decompressing ones in segment 1c2f). */
LIFTED_FAR(madspack_init_methods) /* void (void) */
{
    enum { FAB_ENTRIES_SEGMENT = 0x1c2f };
    set_data_word(MADSPACK_COMPRESSION, 1);
    set_data_byte(MADSPACK_METHODS_READY, 0xff);
    AX = 0;
    set_data_word(MADSPACK_COMPRESS_FAB + 2, AX);
    set_data_word(MADSPACK_COMPRESS_FAB, AX);
    set_data_word(MADSPACK_DECOMPRESS_FAB, 0x14);
    set_data_word(MADSPACK_DECOMPRESS_FAB + 2, FAB_ENTRIES_SEGMENT);
    set_data_word(MADSPACK_DECOMPRESS_FAB_TO_FILE, 0xa);
    set_data_word(MADSPACK_DECOMPRESS_FAB_TO_FILE + 2, FAB_ENTRIES_SEGMENT);
    set_data_word(MADSPACK_DECOMPRESS_FAB_FROM_MEMORY, 0);
    set_data_word(MADSPACK_DECOMPRESS_FAB_FROM_MEMORY + 2, FAB_ENTRIES_SEGMENT);
}
