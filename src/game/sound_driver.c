/* The sound driver (segments 1047, 1059, 105f): *SOUND.COL loaded as an overlay (DOS's exec,
 * function 3) into the largest free block, then shrunk to its size; its five entries (init,
 * command, shutdown, tick, service) copied from its header into SOUND_DRIVER_ENTRIES, which point
 * at sound_driver_no_entry (returns 0) when none is linked. The sound cards' table gives a card's
 * driver letter and index. */
#include "frame.h"

enum {
    SOUND_SEGMENT = 0x1157,             /* sound_driver_no_entry's segment */
    SOUND_NO_ENTRY = 0x0103,
    SOUND_DRIVER_SAVED_SS = 0x26a3,     /* words: the stack while DOS loads the driver */
    SOUND_DRIVER_SAVED_SP = 0x26a5,
    SOUND_DRIVER_LOAD_BLOCK = 0x26a7,   /* words: DOS's overlay parameters: the load segment and
                                           the relocation factor */
    SOUND_DRIVER_BLOCK_NAME = 0x26ab,   /* chars[8]: the name put in the block's memory record */
    SOUND_COMMANDS_QUEUED = 0x26c4,     /* byte: commands held (8 at most) */
    SOUND_COMMANDS_HELD = 0x26c5,       /* byte: while set, sound_driver_command queues them */
    SOUND_COMMAND_QUEUE = 0x26b4,       /* words[8] */
    SOUND_DRIVER_ENTRY_SEGMENT = 0x28,  /* in the driver's header: its entries' segment, */
    SOUND_DRIVER_ENTRY_OFFSETS = 0x32,  /* and their offsets */
    SOUND_CARD_RECORD = 8,
    SOUND_CARDS_END = 0x2770,
    SOUND_CARD_LETTER = 6,
};

/* The driver (a file name) loaded: its segment, or 0. */
LIFTED_FAR(sound_driver_load) /* int (char far *name) */
{
    enum { BLOCK = 4, LARGEST = 2 };
    frame_enter(4);
    PUSH(ES);
    PUSH(DS);
    PUSH(SI);
    PUSH(DI);
    AX = 0;
    set_local_word(BLOCK, 0);
    BX = 0xffff;
    AH = 0x48;
    cpu_int(0x21);
    if (!CF())
        goto free;
    BX = (uint16_t)(BX - 2);
    set_local_word(LARGEST, BX);
    AH = 0x48;
    cpu_int(0x21);
    if (CF())
        goto fail;
    set_local_word(BLOCK, AX);
    PUSH(AX);
    ES = (uint16_t)(AX - 1);
    for (int i = 0; i < 8; i++)
        WB(ES, (uint16_t)(8 + i), data_byte((uint16_t)(SOUND_DRIVER_BLOCK_NAME + i)));
    SI = SOUND_DRIVER_BLOCK_NAME + 8;
    DI = 0x10;
    CX = 0;
    AX = POP();
    PUSH(BP);
    CX = SS;
    set_data_word(SOUND_DRIVER_SAVED_SS, CX);
    set_data_word(SOUND_DRIVER_SAVED_SP, SP);
    ES = DS;
    BX = SOUND_DRIVER_LOAD_BLOCK;
    set_data_word(BX, AX);
    set_data_word((uint16_t)(BX + 2), AX);
    DX = frame_arg(0);
    DS = frame_arg(1);
    AX = 0x4b03;
    cpu_int(0x21);
    int failed = CF();
    DX = DATA_SEGMENT;
    DS = DX;
    DX = data_word(SOUND_DRIVER_SAVED_SS);
    SS = DX;
    SP = data_word(SOUND_DRIVER_SAVED_SP);
    BP = POP();
    if (failed)
        goto free;
    ES = data_word(SOUND_DRIVER_LOAD_BLOCK);
    BX = RW(ES, 0x2a);
    /* (its size rounded up to paragraphs, the carry of the + 15 kept) */
    AX = (uint16_t)(((uint32_t)RW(ES, 0x2c) + 0xf) >> 4);
    BX = (uint16_t)(BX + AX - ES + 8);
    AX = ES;
    if (BX > local_word(LARGEST))
        goto free;
    AH = 0x4a;
    cpu_int(0x21);
    if (CF())
        goto free;
    AX = ES;
    goto done;
free:
    AX = local_word(BLOCK);
    if (AX) {
        ES = AX;
        AH = 0x49;
        cpu_int(0x21);
    }
fail:
    AX = 0;
done:
    DI = POP();
    SI = POP();
    DS = POP();
    ES = POP();
    frame_leave();
}

/* The loaded driver's entries copied (and SOUND_DRIVER_LINKED set, even without one). */
LIFTED_FAR(sound_driver_link) /* void (int driver) */
{
    frame_enter(0);
    PUSH(ES);
    PUSH(DS);
    PUSH(SI);
    PUSH(DI);
    set_data_byte(SOUND_DRIVER_LINKED, 0xff);
    DX = frame_arg(0);
    if (DX) {
        SI = SOUND_DRIVER_ENTRY_OFFSETS;
        DI = SOUND_DRIVER_ENTRIES;
        AX = DATA_SEGMENT;
        ES = AX;
        DS = DX;
        AX = RW(DS, SOUND_DRIVER_ENTRY_SEGMENT);
        for (CX = 5; CX; CX--) {
            WW(ES, DI, RW(DS, SI));
            SI = (uint16_t)(SI + 2);
            DI = (uint16_t)(DI + 2);
            WW(ES, DI, AX);
            DI = (uint16_t)(DI + 2);
        }
    }
    DI = POP();
    SI = POP();
    DS = POP();
    ES = POP();
    frame_leave();
}

/* The driver's memory freed and its entries unlinked. */
LIFTED_FAR(sound_driver_unload) /* void (int driver) */
{
    frame_enter(0);
    PUSH(ES);
    AX = frame_arg(0);
    if (AX) {
        ES = AX;
        AH = 0x49;
        cpu_int(0x21);
        call_far_function(sound_driver_unlink, 0);
    }
    ES = POP();
    frame_leave();
}

/* What an entry does when no driver is linked. */
LIFTED_FAR(sound_driver_no_entry) /* int (void) */
{
    AX = 0;
}

LIFTED_FAR(sound_driver_unlink) /* void (void) */
{
    PUSH(DI);
    AX = SOUND_SEGMENT;
    BX = SOUND_NO_ENTRY;
    for (CX = 5, DI = SOUND_DRIVER_ENTRIES; CX; CX--, DI = (uint16_t)(DI + 4)) {
        set_data_word(DI, BX);
        set_data_word((uint16_t)(DI + 2), AX);
    }
    DI = POP();
}

LIFTED_FAR(sound_driver_linked) /* int (void) */
{
    AH = 0;
    AL = data_byte(SOUND_DRIVER_LINKED);
}

/* A jump to the driver's entry: it returns to the caller (its result in AX). */
static void sound_driver_jump(int entry)
{
    uint16_t at = (uint16_t)(SOUND_DRIVER_ENTRIES + 4 * entry);
    cpu_call_far(data_word((uint16_t)(at + 2)), data_word(at));
    SP = (uint16_t)(SP - 4);
}

/* (not checked: the card's reset is timed, and the two runs' timings differ, as sound_initialize's) */
LIFTED_FAR_UNCHECKED(sound_driver_init) /* int (...) */
{
    sound_driver_jump(0);
}

/* A command to the driver, or queued (8 at most) while they are held. */
LIFTED_FAR(sound_driver_command) /* int (int command, ...) */
{
    if (!data_byte(SOUND_COMMANDS_HELD)) {
        sound_driver_jump(1);
        return;
    }
    AL = data_byte(SOUND_COMMANDS_QUEUED);
    if (AL < 8) {
        AX = AL;
        BX = (uint16_t)(AX << 1);
        AX = arg_far(0);
        set_data_word((uint16_t)(SOUND_COMMAND_QUEUE + BX), AX);
        set_data_byte(SOUND_COMMANDS_QUEUED, (uint8_t)(data_byte(SOUND_COMMANDS_QUEUED) + 1));
    }
}

/* (not checked: the driver stops the emulated card, whose state on the host is not in the memory:
   running it twice, original and replacement, crashes the card's emulation) */
LIFTED_FAR_UNCHECKED(sound_driver_shutdown) /* int (...) */
{
    sound_driver_jump(2);
}

LIFTED_FAR(sound_driver_tick) /* int (void) */
{
    sound_driver_jump(3);
}

LIFTED_FAR(sound_driver_service) /* int (void) */
{
    sound_driver_jump(4);
}

/* The driver letter of a sound card (its id in SOUND_CARDS), 'N' if not there. */
LIFTED_FAR(sound_card_driver_letter) /* char (int card in AX) */
{
    enum { LETTER = 1, UNSET = 4 };
    frame_enter(4);
    PUSH(DI);
    PUSH(SI);
    DI = AX;
    set_local_byte(LETTER, 'N');
    DX = 0;
    SI = SOUND_CARDS;
    CX = local_word(UNSET);
    while (SI < SOUND_CARDS_END) {
        AX = data_byte(SI);
        if (AX == DI) {
            DX = 0xffff;
            AL = data_byte((uint16_t)(SI + SOUND_CARD_LETTER));
            set_local_byte(LETTER, AL);
        }
        SI = (uint16_t)(SI + SOUND_CARD_RECORD);
        if (DX)
            break;
    }
    AL = (uint8_t)local_signed_byte(LETTER);
    SI = POP();
    DI = POP();
    frame_leave();
}

/* The index of a sound card (its id) in SOUND_CARDS, -1 if not there. */
LIFTED_FAR(sound_card_index) /* int (int card in AX) */
{
    PUSH(BP);
    BP = SP;
    PUSH(AX);
    PUSH(DI);
    DI = 0xffff;
    DX = 0;
    CX = 0;
    for (BX = SOUND_CARDS; BX < SOUND_CARDS_END;) {
        AX = data_byte(BX);
        if (AX == RW(SS, (uint16_t)(BP - 2))) {
            CX = 0xffff;
            DI = DX;
        }
        BX = (uint16_t)(BX + SOUND_CARD_RECORD);
        DX++;
        if (CX)
            break;
    }
    AX = DI;
    DI = POP();
    SP = BP;
    BP = POP();
}
