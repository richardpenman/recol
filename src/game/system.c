/* The stack and the upper memory (segments 0bf3, 1198, 1210, 1213): the unused part of the stack
 * cleared and measured (the debug statistics), XMS looked for and its upper memory blocks (UMBs)
 * allocated and freed, a record of their segments kept. */
#include "frame.h"

enum {
    XMS_VERSION = 0xa668,           /* word: the driver's version (function 0) */
    XMS_UPPER_BLOCKS = 0xa66a,      /* words: the UMBs' segments (allocated: at 4 * n, freed: 2 * n) */
    XMS_FIRST_UPPER_BLOCK = 0x26ec, /* word: the memory record of the first UMB allocated (a test) */
    XMS_UMB_SEGMENT = 0x1198,       /* xms_initialize's segment (its return address) */
    /* (memory.c's statistics: the first UMB free size, the flag that it was recorded) */
    UPPER_FIRST_FREE = 0x2666,
    UPPER_FIRST_RECORDED = 0x264e,
};

/* The stack below SP, down to STACK_LIMIT, cleared: its size. */
LIFTED_FAR(stack_clear_unused) /* int (void) */
{
    PUSH(SI);
    DX = 0;
    DI = data_word(STACK_LIMIT);
    CX = (uint16_t)(DI - SP);
    if (DI < SP) {
        CX = (uint16_t)(SP - DI);
        DX = CX;
        ES = DS;
        AL = 0;
        for (; CX; CX--)
            WB(ES, DI++, AL);
    }
    AX = DX;
    SI = POP();
}

/* How much of the stack below SP (from STACK_LIMIT up) is still 0: never used. */
LIFTED_FAR(stack_measure_unused) /* int (void) */
{
    PUSH(SI);
    BX = 0;
    SI = data_word(STACK_LIMIT);
    CX = (uint16_t)(SI - SP);
    if (SI < SP) {
        CX = (uint16_t)(SP - SI);
        DX = CX;
        do {
            AL = data_byte(SI++);
            if (AL)
                break;
        } while (--CX);
        BX = (uint16_t)(DX - CX);
    }
    AX = BX;
    SI = POP();
}

/* The XMS driver's entry called (function in AH), with the original's return address. */
static void xms_call(uint16_t return_segment, uint16_t return_offset)
{
    PUSH(return_segment);
    PUSH(return_offset);
    cpu_call_far(data_word(XMS_ENTRY + 2), data_word(XMS_ENTRY));
}

/* An XMS driver of version 2 at least looked for (unless XMS_DISABLED), and its upper memory
 * tried (a block of a paragraph allocated, its memory record noted, freed); whether there is one. */
LIFTED_FAR(xms_initialize) /* int (void) */
{
    frame_enter(4);
    set_data_word(XMS_AVAILABLE, 0);
    if (!data_word(XMS_DISABLED)) {
        AX = 0x4300;
        cpu_int(0x2f);
        if (AL == 0x80) {
            AX = 0x4310;
            cpu_int(0x2f);
            set_data_word(XMS_ENTRY, BX);
            set_data_word(XMS_ENTRY + 2, ES);
            AH = 0;
            xms_call(XMS_UMB_SEGMENT, 0x0075);
            set_data_word(XMS_VERSION, AX);
            if (AX >= 0x200)
                set_data_word(XMS_AVAILABLE, 0xffff);
        }
    }
    set_data_word(UPPER_FIRST_FREE, 0xffff);
    set_data_word(UPPER_FIRST_FREE + 2, 0xffff);
    set_data_byte(UPPER_FIRST_RECORDED, 0);
    if (data_word(XMS_AVAILABLE)) {
        call_far_function(xms_allocate_upper_block, 2, 1, 0);
        set_local_word(4, AX);
        set_local_word(2, DX);
        if (DX | AX) {
            AX = local_word(4);
            ES = local_word(2);
            AX = (uint16_t)(ES - 1);
            set_data_word(XMS_FIRST_UPPER_BLOCK, AX);
            call_far_function(xms_free_upper_block, 2, local_word(4), local_word(2));
        }
    }
    AX = data_word(XMS_AVAILABLE);
    frame_leave();
}

/* The largest upper memory block free, in bytes (0 if none). */
LIFTED_FAR(xms_largest_upper_block) /* long (void) */
{
    PUSH(BP);
    BP = SP;
    AX = data_word(XMS_AVAILABLE);
    if (AX) {
        AH = 0x10;
        DX = 0xffff;
        xms_call(0x1210, 0x0021);
        if (AL == 0 && BL == 0xb0) {
            AX = (uint16_t)(DX << 4);
            DX = (uint16_t)(DX >> 12);
            BP = POP();
            return_long(AX | (uint32_t)DX << 16);
            return;
        }
    }
    BP = POP();
    return_long(0);
}

/* An upper memory block of `bytes` allocated (16 at most kept): its address (segment:0), or 0. */
LIFTED_FAR(xms_allocate_upper_block) /* void far *(long bytes) */
{
    PUSH(BP);
    BP = SP;
    AX = 0;
    DX = 0;
    BX = data_word(XMS_UPPER_BLOCK_COUNT);
    if ((int16_t)BX < 0x10) {
        AX = (uint16_t)(((uint16_t)(frame_arg(0) - 1) >> 4) + 1);
        DX = (uint16_t)((frame_arg(1) << 12) + AX);
        AH = 0x10;
        xms_call(0x1213, 0x0030);
        DX = 0;
        if (AL) {
            DX = BX;
            AX = 0;
            BX = data_word(XMS_UPPER_BLOCK_COUNT);
            set_data_word(XMS_UPPER_BLOCK_COUNT, (uint16_t)(BX + 1));
            BX = (uint16_t)(BX << 2);
            set_data_word((uint16_t)(XMS_UPPER_BLOCKS + BX), DX);
        }
    }
    BP = POP();
    lift_result_long = 1;
}

/* An upper memory block freed (and taken out of the record). */
LIFTED_FAR(xms_free_upper_block) /* void (void far *block) */
{
    PUSH(BP);
    BP = SP;
    DX = frame_arg(1);
    BX = XMS_UPPER_BLOCKS;
    CX = data_word(XMS_UPPER_BLOCK_COUNT);
    if (CX) {
        int found = 0;
        do {
            AX = data_word(BX);
            if (AX == DX) {
                found = 1;
                break;
            }
            BX = (uint16_t)(BX + 2);
        } while (--CX);
        if (found) {
            for (CX--; CX; CX--) {
                AX = data_word((uint16_t)(BX + 2));
                set_data_word(BX, AX);
                BX = (uint16_t)(BX + 2);
            }
            set_data_word(XMS_UPPER_BLOCK_COUNT, (uint16_t)(data_word(XMS_UPPER_BLOCK_COUNT) - 1));
        }
    }
    AH = 0x11;
    xms_call(0x1213, 0x007f);
    BP = POP();
}
