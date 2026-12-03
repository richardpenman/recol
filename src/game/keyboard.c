/* The keyboard through the BIOS (segments 0bf3, 0bf7, 0bfa): a key waiting, a key read (an
 * extended key's scan code in the low byte, 1 in the high byte), the keys waiting discarded, and
 * the Alt+letter keys turned into their letters. */
#include "game.h"
#include "native.h"

/* Whether a key is waiting (int 16h, function 1: ZF clear). */
NATIVE_FAR uint16_t key_available_native(void)
{
    PUSH(BP);
    BP = SP;
    AH = 1;
    cpu_int(0x16);
    uint16_t available = ZF() ? 0 : 1;
    SP = BP;
    BP = POP();
    return available;
}

/* The next key (waited for): its character, or 0x100 + its scan code for an extended key. */
NATIVE_FAR uint16_t key_read_native(void)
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
    return AX;
}

NATIVE_FAR void keys_discard_native(void)
{
    while (c_key_available())
        c_key_read();
}

/* An Alt+letter key (0x110 + its scan code) as its capital letter; a small letter as a capital;
 * any other key as it is. */
NATIVE_FAR_REGISTERS(AX) uint16_t key_alt_to_letter_native(uint16_t key)
{
    /* the letters of the scan codes 0x10 to 0x32 (0: not a letter) */
    static const char letters[0x23] = "QWERTYUIOP\0\0\0\0ASDFGHJKL\0\0\0\0\0ZXCVBNM";
    DX = key;   /* (as the original leaves DX and BX) */
    uint16_t index = (uint16_t)(key - 0x110);
    if (index <= 0x22) {
        BX = (uint16_t)(index << 1);
        if (letters[index])
            return (uint8_t)letters[index];
    }
    return (int16_t)key >= 'a' && (int16_t)key <= 'z' ? (uint16_t)(key - 0x20) : key;
}
