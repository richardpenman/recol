/* Numbers with leading zeros and the game's files (segment 09f6), and the initial random seed
 * (segment 09ef). */
#include "frame.h"

/* The seed the opening passes on: none in this version. */
LIFTED_FAR(random_initial_seed) /* int (void) */
{
    result_word(0);
}

/* Appends the number (AX) with `digits` digits (DX), zeros in front, to the text: as many "0"
 * appended, then the digits added to them from the left. Returns the text. */
LIFTED_FAR_POPPING(text_append_zero_padded_number, 4) /* char far *(int number in AX, int digits in DX,
                                                          char far *text) */
{
    int16_t number = (int16_t)AX, digits = (int16_t)DX;
    FarPointer text = arg_far_pointer(0);
    int16_t power = 1;
    for (int16_t i = 0; i < digits; i++) {
        if (i > 0)
            power = (int16_t)(power * 10);
        call_far_function(crt_far_strcat, 4, text.offset, text.segment, ZERO_TEXT, DS);
    }
    uint16_t at = (uint16_t)(call_far_function(crt_far_strlen, 2, text.offset, text.segment) - digits);
    if (call_far_function(crt_far_strlen, 2, text.offset, text.segment) > at) {
        int16_t rest = number;
        do {
            if (power <= rest) {
                int16_t digit = (int16_t)(rest / power);
                rest = (int16_t)(rest - digit * power);
                set_far_byte(text, at, (uint8_t)(far_byte(text, at) + (uint8_t)digit));
            }
            power = (int16_t)(power / 10);
            at++;
        } while (call_far_function(crt_far_strlen, 2, text.offset, text.segment) > at);
    }
    return_far(text);
}

/* The path of one of the game's files: in the game's folder when one was given (a leading "*"
 * dropped from the name). Returns the path. */
LIFTED_FAR(game_file_path) /* char far *(char far *path, char far *name) */
{
    FarPointer path = arg_far_pointer(0), name = arg_far_pointer(2);
    if (far_byte(name, 0) == '*')
        name.offset++;
    if (!data_word(GAME_FOLDER_SET))
        call_far_function(crt_far_strcpy, 4, path.offset, path.segment, name.offset, name.segment);
    else
        call_far_function_popping(file_path_join, 6, name.offset, name.segment, GAME_FOLDER, DS, path.offset,
                                  path.segment);
    return_far(path);
}

/* Opens one of the game's files (fopen, the mode in BX). */
LIFTED_FAR_POPPING(game_file_open, 4) /* FILE *(char far *name, char *mode in BX) */
{
    enum { PATH = 0x50 };
    uint16_t mode = BX;
    FarPointer name = arg_far_pointer(0);
    frame_enter(0x50);
    PUSH(BX);
    PUSH(SI);
    call_far_function(game_file_path, 4, local_address(PATH), SS, name.offset, name.segment);
    uint16_t file = call_far_function(crt_fopen, 2, local_address(PATH), mode);
    SI = POP();
    frame_leave();
    result_word(file);
}

/* Whether one of the game's files (BX) can be opened. (The frame as the original's: the path
 * goes to DOS from the callee's frame.) */
LIFTED_FAR(game_file_exists) /* int (char *name in BX) */
{
    frame_enter(0);
    uint16_t exists = call_far_function(game_file_test_open, 1, BX);
    frame_leave();
    result_word(exists);
}
