/* A colour replaced in a rectangle of a surface (segment 0ce4) and the width of a text in a font
 * (segment 0d3a). */
#include "frame.h"
#include "hd.h"

/* In the rectangle (x, y, width x rows) of the surface, the pixels of colour `from` set to `to`;
 * whether the surface has pixels. The pointer moves on by rows, the offset kept below 0x8000
 * (0x800 added to the segment), as the original's. */
/* (The surface's record is read in the call's frame, BP + 0xc.) */
NATIVE_FAR_POPPING(AX, DX, BX) uint16_t surface_replace_color_native(int16_t x, int16_t y, uint16_t width, uint16_t to, uint16_t from, uint16_t rows, Surface surface)
{
    enum { WIDTH = 0xe, SKIP = 2, HAS_PIXELS = 8, POINTER = 6 };
    frame_enter(0xc);
    PUSH(width);
    PUSH((uint16_t)y);
    PUSH((uint16_t)x);
    PUSH(DI);
    PUSH(SI);
    BX = (uint16_t)(surface.width - width);
    set_local_word(SKIP, BX);
    set_local_word(0xa, (uint16_t)x);
    set_local_word(0xc, (uint16_t)y);
    CX = surface.segment | surface.offset;
    AX = CX ? 1 : 0;
    set_local_word(HAS_PIXELS, AX);
    if (AX) {
        FarPointer pixel = c_far_pointer_normalize(c_surface_pixel_address(x, y, (uint16_t)(BP + 0xc)));
        set_local_word(POINTER, pixel.offset);
        set_local_word(POINTER - 2, pixel.segment);
        DI = pixel.offset;
        ES = pixel.segment;
        AH = (uint8_t)from;
        AL = (uint8_t)to;
        SI = rows;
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
    uint16_t has_pixels = local_word(HAS_PIXELS);
    SI = POP();
    DI = POP();
    frame_leave();
    return has_pixels;
}

/* The width of the text in the font: the widths of its characters (from the font's table at +2),
 * `spacing` added after each but the last (of those wider than 0). */
NATIVE_FAR_POPPING(AX) uint16_t font_text_width_native(uint16_t spacing, FarPointer text, FarPointer font)
{
    enum { WIDTH = 2, SPACING = 4 };
    frame_enter(2);
    PUSH(spacing);
    PUSH(DI);
    PUSH(SI);
    SI = text.offset;
    set_local_word(WIDTH, 0);
    if (RB(text.segment, SI)) {
        ES = font.segment;
        do {
            AX = (uint16_t)(int8_t)RB(text.segment, SI);
            DI = (uint16_t)(AX - 1 + font.offset);
            SI++;
            CX = RB(ES, (uint16_t)(DI + 2));
            if ((int16_t)CX > 0 && RB(text.segment, SI) != 0)
                CX = (uint16_t)(CX + local_word(SPACING));
            set_local_word(WIDTH, local_word(WIDTH) + CX);
        } while (RB(text.segment, SI));
    }
    DS = DATA_SEGMENT;
    uint16_t width = local_word(WIDTH);
    SI = POP();
    DI = POP();
    frame_leave();
    return width;
}
