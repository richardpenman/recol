/* A colour replaced in a rectangle of a surface (segment 0ce4) and the width of a text in a font
 * (segment 0d3a). */
#include "frame.h"
#include "hd.h"

/* In the rectangle (x, y, width x rows) of the surface, the pixels of colour `from` set to `to`;
 * whether the surface has pixels. The pointer moves on by rows, the offset kept below 0x8000
 * (0x800 added to the segment), as the original's. */
LIFTED_FAR_POPPING(surface_replace_color, 14) /* int (int x in AX, int y in DX, int width in BX, char to,
                                                 char from, int rows, Surface) */
{
    enum { WIDTH = 0xe, SKIP = 2, HAS_PIXELS = 8, POINTER = 6 };
    frame_enter(0xc);
    PUSH(BX);
    PUSH(DX);
    PUSH(AX);
    PUSH(DI);
    PUSH(SI);
    uint16_t x = AX, y = DX;
    BX = (uint16_t)(frame_arg(4) - BX);
    set_local_word(SKIP, BX);
    set_local_word(0xa, x);
    set_local_word(0xc, y);
    CX = frame_arg(6) | frame_arg(5);
    AX = CX ? 1 : 0;
    set_local_word(HAS_PIXELS, AX);
    if (AX) {
        BX = (uint16_t)(BP + 0xc);
        AX = x;
        DX = y;
        call_far_function(surface_pixel_address, 0);
        call_far_function_popping(far_pointer_normalize, 2, AX, DX);
        set_local_word(POINTER, AX);
        set_local_word(POINTER - 2, DX);
        DI = AX;
        ES = DX;
        AH = (uint8_t)frame_arg(1);
        AL = (uint8_t)frame_arg(0);
        SI = frame_arg(2);
        while (SI) {
            DX = local_word(WIDTH);
            CX = DX;
            uint32_t count = CX ? CX : 0x10000;
            for (uint32_t i = 0; i < count; i++) {
                BL = RB(ES, DI);
                if (BL == AH) {
                    WB(ES, DI, AL);
                    hd_recolour(&mem[LIN(ES, DI)], AH, AL);
                }
                DI++;
            }
            CX = 0;
            DI = (uint16_t)(DI + local_word(SKIP));
            if (DI & 0x8000) {
                DI = (uint16_t)(DI - 0x8000);
                CX = (uint16_t)(ES + 0x800);
                ES = CX;
            }
            SI--;
        }
    }
    AX = local_word(HAS_PIXELS);
    SI = POP();
    DI = POP();
    frame_leave();
}

/* The width of the text in the font: the widths of its characters (from the font's table at +2),
 * `spacing` added after each but the last (of those wider than 0). */
LIFTED_FAR_POPPING(font_text_width, 8) /* int (int spacing in AX, char far *text, Font far *font) */
{
    enum { WIDTH = 2, SPACING = 4 };
    frame_enter(2);
    PUSH(AX);
    PUSH(DI);
    PUSH(SI);
    FarPointer text = far_pointer(frame_arg(1), frame_arg(0));
    SI = text.offset;
    set_local_word(WIDTH, 0);
    if (RB(text.segment, SI)) {
        ES = frame_arg(3);
        do {
            AX = (uint16_t)(int8_t)RB(text.segment, SI);
            DI = (uint16_t)(AX - 1 + frame_arg(2));
            SI++;
            CX = RB(ES, (uint16_t)(DI + 2));
            if ((int16_t)CX > 0 && RB(text.segment, SI) != 0)
                CX = (uint16_t)(CX + local_word(SPACING));
            set_local_word(WIDTH, local_word(WIDTH) + CX);
        } while (RB(text.segment, SI));
    }
    AX = DATA_SEGMENT;
    DS = AX;
    AX = local_word(WIDTH);
    SI = POP();
    DI = POP();
    frame_leave();
}
