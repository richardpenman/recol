/* Strings and file names in the resident code (segments 0c0b, 0c42, 0c4f, 0c5e, 0c67, 0d16, 11a4,
 * 11aa, 11b0): lines cut and ended, blanks trimmed, numbers parsed (decimal, "0x" hexadecimal,
 * "0b" binary, "0d" decimal), extensions added or replaced, a path's folder and a path joined to
 * a name (all in capitals). They work through the C library's far string functions, as the
 * originals. */
#include "frame.h"

enum {
    DOT = 0x2626,                   /* "." (file_name_add_default_extension) */
    DOT_2 = 0x2628,                 /* "." (file_name_set_extension) */
    BACKSLASH = 0x262a,             /* "\\" */
};

static uint16_t far_strrchr(FarPointer string, uint16_t character)
{
    return c_crt_far_strrchr(string, character).offset;   /* (the segment left in DX) */
}

/* The string cut at its last newline; the newline's address (null if none). */
NATIVE_FAR_POPPING() FarPointer string_cut_at_newline_native(FarPointer string)
{
    frame_enter(4);
    PUSH(SI);
    SI = far_strrchr(string, '\n');
    set_local_word(2, DX);
    if (DX | SI)
        WB(DX, SI, 0);
    FarPointer newline = far_pointer(local_word(2), SI);
    SI = POP();
    frame_leave();
    return newline;
}

/* A newline put at the end of the string. */
NATIVE_FAR_POPPING() void string_append_newline_native(FarPointer string)
{
    frame_enter(8);
    PUSH(DI);
    DI = string.offset;
    AX = string.segment;
    set_local_word(8, DI);
    set_local_word(6, AX);
    uint16_t length = c_crt_far_strlen(far_pointer(AX, DI));
    BX = (uint16_t)(length + local_word(8));
    ES = local_word(6);
    WB(ES, BX, '\n');
    BX++;
    WB(ES, BX, 0);
    DI = POP();
    frame_leave();
}

/* The blanks (spaces, tabs) at the end of the string removed. */
NATIVE_FAR_POPPING() void string_trim_right_native(FarPointer string)
{
    frame_enter(4);
    PUSH(DI);
    PUSH(SI);
    c_crt_far_strlen(string);
    do {
        SI = 0xffff;
        uint16_t length = c_crt_far_strlen(string);
        BX = (uint16_t)(length + string.offset - 1);
        ES = string.segment;
        DI = BX;
        set_local_word(2, ES);
        uint8_t last = RB(ES, BX);
        if (last == ' ' || last == '\t')
            WB(ES, DI, 0);
        else
            SI = 0;
        AX = (uint16_t)(DI - 1);
        if (AX < string.offset)
            SI = 0;
    } while (SI);
    SI = POP();
    DI = POP();
    frame_leave();
}

/* The blanks at both ends removed (the rest moved to the start through a copy on the stack). */
NATIVE_FAR_POPPING() void string_trim_native(FarPointer string)
{
    enum { COPY = 0x104 };
    frame_enter(COPY);
    PUSH(DI);
    PUSH(SI);
    DI = string.offset;
    c_string_trim_right(string);
    AX = string.segment;
    CX = DI;
    SI = CX;
    set_local_word(2, AX);
    ES = AX;
    BX = DI;
    if (RB(ES, BX)) {
        while (RB(AX, SI) == ' ' || RB(AX, SI) == '\t') {
            SI++;
            if (!RB(AX, SI))
                break;
        }
        AX = DATA_SEGMENT;
        DS = AX;
    }
    c_crt_far_strcpy(far_pointer(SS, local_address(COPY)), far_pointer(local_word(2), SI));
    c_crt_far_strcpy(far_pointer(string.segment, DI), far_pointer(SS, local_address(COPY)));
    SI = POP();
    DI = POP();
    frame_leave();
}

/* A number: "0x..." hexadecimal, "0b..." binary, "0d..." decimal, else decimal (atoi). */
NATIVE_FAR_REGISTERS(BX) int16_t string_parse_number_native(uint16_t text)
{
    int16_t number;
    frame_enter(2);
    PUSH(SI);
    SI = text;
    uint16_t decimal_from = SI;
    if (data_byte(SI) == '0') {
        BX = data_byte((uint16_t)(SI + 1));
        uint8_t letter = BL;
        if (data_byte((uint16_t)(CTYPE_CLASSES + BX)) & CTYPE_LOWER)
            letter = (uint8_t)(letter - 0x20);
        set_local_byte(1, letter);
        if (letter == 'X') {
            number = (int16_t)c_string_parse_hex((uint16_t)(SI + 2));
            goto done;
        }
        if (letter == 'B') {
            number = (int16_t)c_string_parse_binary((uint16_t)(SI + 2));
            goto done;
        }
        if (letter == 'D') {
            AX = (uint16_t)(SI + 2);
            decimal_from = AX;
        }
    }
    number = c_crt_atoi(decimal_from);
done:
    SI = POP();
    frame_leave();
    return number;
}

/* Hexadecimal digits (either case); at the first other character the rest is skipped. */
NATIVE_FAR_REGISTERS(BX) uint16_t string_parse_hex_native(uint16_t text)
{
    enum { CURSOR = 6 };
    frame_enter(4);
    PUSH(text);     /* (the cursor, local CURSOR) */
    PUSH(DI);
    PUSH(SI);
    DI = 0;
    if (data_byte(BX)) {
        do {
            AX = (uint16_t)(int8_t)data_byte(BX);
            SI = AX;
            set_local_word(CURSOR, local_word(CURSOR) + 1);
            if (data_byte((uint16_t)(CTYPE_CLASSES + SI)) & CTYPE_LOWER)
                SI = (uint16_t)(SI - 0x20);
            if (data_byte((uint16_t)(CTYPE_CLASSES + SI)) & CTYPE_NUMERAL) {
                AX = (uint16_t)(SI - '0');
                DI = (uint16_t)((DI << 4) + AX);
            } else if ((int16_t)SI >= 'A' && (int16_t)SI <= 'F') {
                AX = (uint16_t)(SI - 0x37);
                DI = (uint16_t)((DI << 4) + AX);
            } else {
                BX = local_word(CURSOR);
                if (data_byte(BX)) {
                    do
                        BX++;
                    while (data_byte(BX));
                    set_local_word(CURSOR, BX);
                }
            }
            BX = local_word(CURSOR);
        } while (data_byte(BX));
    }
    uint16_t number = DI;
    SI = POP();
    DI = POP();
    frame_leave();
    return number;
}

/* Binary digits; at the first other character the rest is skipped. */
NATIVE_FAR_REGISTERS(BX) uint16_t string_parse_binary_native(uint16_t text)
{
    PUSH(DI);
    PUSH(SI);
    DI = 0;
    if (data_byte(text)) {
        SI = text;
        do {
            AX = (uint16_t)(int8_t)data_byte(SI);
            DX = AX;
            SI++;
            BX = DX;
            if (data_byte((uint16_t)(CTYPE_CLASSES + BX)) & CTYPE_LOWER)
                DX = (uint16_t)(DX - 0x20);
            if (DX == '0' || DX == '1') {
                AX = (uint16_t)(DX - '0');
                DI = (uint16_t)((DI << 1) + AX);
            } else if (data_byte(SI)) {
                do
                    SI++;
                while (data_byte(SI));
            }
        } while (data_byte(SI));
    }
    uint16_t number = DI;
    SI = POP();
    DI = POP();
    return number;
}

/* The extension added if the name has none (in capitals). */
NATIVE_FAR_POPPING() void file_name_add_default_extension_native(FarPointer extension, FarPointer name)
{
    PUSH(BP);
    BP = SP;
    PUSH(SI);
    SI = name.offset;
    uint16_t segment = name.segment;
    far_strrchr(far_pointer(segment, SI), '.');
    if (!(DX | AX)) {
        c_crt_far_strcat(far_pointer(segment, SI), far_pointer(DS, DOT));
        c_crt_far_strcat(far_pointer(segment, SI), extension);
    }
    AX = segment;
    c_crt_far_strupr(far_pointer(AX, SI));
    SI = POP();
    BP = POP();
}

/* The name copied to `to` with its extension replaced (in capitals). */
NATIVE_FAR_POPPING() void file_name_set_extension_native(FarPointer extension, FarPointer name, FarPointer to)
{
    frame_enter(4);
    PUSH(DI);
    PUSH(SI);
    CX = name.offset;
    SI = to.offset;
    AX = name.segment;
    DX = to.segment;
    if (CX != SI || AX != DX)
        c_crt_far_strcpy(far_pointer(DX, SI), far_pointer(AX, CX));
    far_strrchr(far_pointer(to.segment, SI), '.');
    DI = AX;
    set_local_word(2, DX);
    if (DX | AX)
        WB(local_word(2), DI, 0);
    AX = to.segment;
    DI = AX;
    c_crt_far_strcat(far_pointer(AX, SI), far_pointer(DS, DOT_2));
    c_crt_far_strcat(far_pointer(DI, SI), extension);
    c_crt_far_strupr(far_pointer(DI, SI));
    SI = POP();
    DI = POP();
    frame_leave();
}

/* The folder of a path (up to its last backslash, kept if it ends there) copied to `to`, in
 * capitals; `to`. */
NATIVE_FAR_POPPING() FarPointer file_path_directory_native(FarPointer path, FarPointer to)
{
    enum { COPY = 0x54 };
    frame_enter(COPY);
    PUSH(DI);
    c_crt_far_strcpy(far_pointer(SS, local_address(COPY)), path);
    far_strrchr(far_pointer(SS, local_address(COPY)), '\\');
    DI = AX;
    set_local_word(2, DX);
    if (DX | AX) {
        if (RB(local_word(2), (uint16_t)(DI + 1)))
            WB(local_word(2), DI, 0);
        c_crt_far_strcpy(to, far_pointer(SS, local_address(COPY)));
        WB(local_word(2), DI, '\\');
    } else
        c_crt_far_strcpy(to, far_pointer(SS, local_address(COPY)));
    c_crt_far_strupr(to);
    DI = POP();
    frame_leave();
    return to;
}

/* The folder and the name joined with a backslash into `to`, in capitals; `to`. */
NATIVE_FAR_POPPING() FarPointer file_path_join_native(FarPointer name, FarPointer folder, FarPointer to)
{
    enum { COPY = 0x54 };
    frame_enter(COPY);
    PUSH(SI);
    c_crt_far_strcpy(far_pointer(SS, local_address(COPY)), folder);
    AX = local_address(COPY);
    SI = AX;
    set_local_word(2, SS);
    BX = AX;
    if (RB(SS, BX)) {
        do
            SI++;
        while (RB(local_word(2), SI));
    }
    BX = (uint16_t)(SI - 1);
    if (RB(local_word(2), BX) != '\\')
        c_crt_strcat(local_address(COPY), BACKSLASH);
    c_crt_far_strcpy(to, far_pointer(SS, local_address(COPY)));
    c_crt_far_strcat(to, name);
    c_crt_far_strupr(to);
    SI = POP();
    frame_leave();
    return to;
}
