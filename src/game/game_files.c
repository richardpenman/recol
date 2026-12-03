/* Numbers with leading zeros and the game's files (segment 09f6), and the initial random seed
 * (segment 09ef). */
#include "frame.h"

/* The seed the opening passes on: none in this version. */
NATIVE_FAR uint16_t random_initial_seed_native(void)
{
    return 0;
}

/* Appends the number (AX) with `digits` digits (DX), zeros in front, to the text: as many "0"
 * appended, then the digits added to them from the left. Returns the text. */
NATIVE_FAR_POPPING(AX, DX) FarPointer text_append_zero_padded_number_native(int16_t number, int16_t digits, FarPointer text)
{
    int16_t power = 1;
    for (int16_t i = 0; i < digits; i++) {
        if (i > 0)
            power = (int16_t)(power * 10);
        c_crt_far_strcat(text, far_pointer(DS, ZERO_TEXT));
    }
    uint16_t at = (uint16_t)(c_crt_far_strlen(text) - digits);
    if (c_crt_far_strlen(text) > at) {
        int16_t rest = number;
        do {
            if (power <= rest) {
                int16_t digit = (int16_t)(rest / power);
                rest = (int16_t)(rest - digit * power);
                set_far_byte(text, at, (uint8_t)(far_byte(text, at) + (uint8_t)digit));
            }
            power = (int16_t)(power / 10);
            at++;
        } while (c_crt_far_strlen(text) > at);
    }
    return text;
}

/* The path of one of the game's files: in the game's folder when one was given (a leading "*"
 * dropped from the name). Returns the path. */
NATIVE_FAR FarPointer game_file_path_native(FarPointer path, FarPointer name)
{
    if (far_byte(name, 0) == '*')
        name.offset++;
    if (!data_word(GAME_FOLDER_SET))
        c_crt_far_strcpy(path, name);
    else
        c_file_path_join(name, far_pointer(DS, GAME_FOLDER), path);
    return path;
}

/* Opens one of the game's files (fopen, the mode in BX). */
NATIVE_FAR_POPPING(BX) uint16_t game_file_open_native(uint16_t mode, FarPointer name)
{
    enum { PATH = 0x50 };
    frame_enter(0x50);
    PUSH(mode);
    PUSH(SI);
    c_game_file_path(far_pointer(SS, local_address(PATH)), name);
    uint16_t file = c_crt_fopen(local_address(PATH), mode);
    SI = POP();
    frame_leave();
    return file;
}

/* Whether one of the game's files (BX) can be opened. (The frame as the original's: the path
 * goes to DOS from the callee's frame.) */
NATIVE_FAR_REGISTERS(BX) uint16_t game_file_exists_native(uint16_t name)
{
    frame_enter(0);
    uint16_t exists = c_game_file_test_open(name);
    frame_leave();
    return exists;
}
