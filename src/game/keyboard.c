/* The keyboard through the BIOS (segments 0bf3, 0bf7, 0bfa): a key waiting, a key read (an
 * extended key's scan code in the low byte, 1 in the high byte), the keys waiting discarded, and
 * the Alt+letter keys turned into their letters. */
#include "game.h"
#include "lift.h"

/* Whether a key is waiting (int 16h, function 1: ZF clear). The same code is reached at two
 * addresses (0bf3:0042 and 0bf7:0002). */
static void key_waiting(void)
{
    PUSH(BP);
    BP = SP;
    AH = 1;
    cpu_int(0x16);
    AX = ZF() ? 0 : 1;
    SP = BP;
    BP = POP();
}

LIFTED_FAR(bios_key_available) /* int (void) */
{
    key_waiting();
}

LIFTED_FAR(key_available) /* int (void) */
{
    key_waiting();
}

/* The next key (waited for): its character, or 0x100 + its scan code for an extended key. */
LIFTED_FAR(key_read) /* int (void) */
{
    PUSH(BP);
    BP = SP;
    AH = 0;
    cpu_int(0x16);
    if (AL != 0)
        AH = 0;
    else {
        AL = AH;
        AH = 1;
    }
    SP = BP;
    BP = POP();
}

LIFTED_FAR(keys_discard) /* void (void) */
{
    while (call_far_function(key_available, 0))
        call_far_function(key_read, 0);
}

/* An Alt+letter key (0x110 + its scan code) as its capital letter; a small letter as a capital;
 * any other key as it is. */
LIFTED_FAR(key_alt_to_letter) /* int (int key in AX) */
{
    /* the letters of the scan codes 0x10 to 0x32 (0: not a letter) */
    static const char letters[0x23] = "QWERTYUIOP\0\0\0\0ASDFGHJKL\0\0\0\0\0ZXCVBNM";
    uint16_t key = AX;
    DX = key;
    uint16_t index = (uint16_t)(key - 0x110);
    if (index <= 0x22) {
        BX = (uint16_t)(index << 1);
        if (letters[index]) {
            AX = (uint8_t)letters[index];
            return;
        }
    }
    AX = (int16_t)key >= 'a' && (int16_t)key <= 'z' ? (uint16_t)(key - 0x20) : key;
}
