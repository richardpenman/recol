/* Rows of icons (segment 0097) and the units' icons (segment 012b).
 *
 * An icon row shows an amount as that many ICONS.SS sprites side by side in a given width
 * (closer together, or halved as often as needed, when they do not fit), the icons past a number
 * crossed out (a deficit), optionally with the amounts as numbers: the colony screen's production,
 * the reports. The icon rows (icon_rows_add) put several such entries one after the other. Most of
 * these routines take their first arguments in registers and remove their stack arguments. */
#include "frame.h"
#include "colony_screen.h"

/* Icons of ICONS.SS used by the rows. */
enum {
    ICON_CROSS = 0x38,          /* drawn over an icon in deficit */
    ICON_CROSSED_OUT = 0x3a,    /* drawn instead of an icon (entries flagged ICON_ROWS_SHOW_LACK) */
    ICON_ROW_SHADOWED = 2,      /* icon_row_draw's flags: icons with a shadow (2 pixels wider) */
    ICON_ROW_SPREAD = 1,        /* ... the pixels left over spread between the icons */
};

static void draw_icon(uint16_t icon, int16_t x, int16_t y)
{
    AX = icon;
    BX = SCREEN_SURFACE;
    DX = U16(x);
    call_far_function_popping(sprite_draw, 3, U16(y), data_word(ICON_SPRITES), data_word(ICON_SPRITES + 2));
}

static int16_t shift_right(int16_t value, uint16_t count)
{
    count &= 0x1f;
    return count > 15 ? (int16_t)(value < 0 ? -1 : 0) : (int16_t)(value >> count);
}

/* How far apart `count` icons (AX the icon, DX the count; BX 0 for none) are put to fit in the
 * width: at most the icon's width + 1, at least 1; and by how much the row is halved (*shift) when
 * even that does not fit. *leftover gets the pixels left over; with a centring width the x (a near
 * pointer) moves by half of them. */
LIFTED_FAR_POPPING(icon_row_spacing, 0xe) /* int (int icon in AX, int count in DX, int shown in BX, int flags,
                                             int *shift, int *leftover, int centre_width, int width, int y,
                                             int *x) */
{
    int16_t icon = (int16_t)AX, count = (int16_t)DX;
    uint16_t flags = arg_far(0), shift = arg_far(1), leftover_pointer = arg_far(2);
    int16_t centre_width = (int16_t)arg_far(3), width = (int16_t)arg_far(4);
    uint16_t x_pointer = arg_far(6);
    int16_t spacing = 0;
    if (count && BX) {
        WW(DS, shift, 0);
        int16_t icon_size = icon_width(icon);
        if (flags & ICON_ROW_SHADOWED)
            icon_size = (int16_t)(icon_size + 2);
        int16_t room = (int16_t)(width - icon_size);
        if (count > 1) {
            spacing = (int16_t)(room / (count - 1));
            if (spacing > icon_size + 1)
                spacing = (int16_t)(icon_size + 1);
            if (spacing < 1)
                spacing = 1;
        } else {
            spacing = 1;
        }
        int16_t length = (int16_t)((count - 1) * spacing), end;
        for (;;) {
            end = (int16_t)(shift_right(length, RB(DS, shift)) + icon_size);
            if (shift_right(length, RB(DS, shift)) <= room)
                break;
            WW(DS, shift, (uint16_t)(RW(DS, shift) + 1));
        }
        int16_t leftover = (int16_t)((centre_width - 1 > end ? centre_width : width) - end);
        if (leftover_pointer)
            WW(DS, leftover_pointer, U16(leftover));
        if (centre_width)
            WW(DS, x_pointer, (uint16_t)(RW(DS, x_pointer) + (leftover >> 1)));
    }
    result_word(U16(spacing));
}

/* An amount as a number in the tiny font at (x + 1, y + 3), on a black box when `boxed`; nothing
 * for 0 or less. */
LIFTED_FAR(icon_row_draw_number) /* void (int number, int x, int y, int colour, int boxed) */
{
    enum { TEXT = 0x16, TEXT_WIDTH = 2 };
    frame_enter(0x16);
    if (frame_int(0) > 0) {
        WW(SS, (uint16_t)(BP + 0xa), (uint16_t)(frame_arg(2) + 2));
        call_far_function(crt_itoa, 3, frame_arg(0), lea(TEXT), 10);
        AX = 0;
        int16_t width = (int16_t)(call_far_function_popping(font_text_width, 4, lea(TEXT), SS, data_word(TINY_FONT),
                                                            data_word(TINY_FONT + 2)) - 1);
        slw(TEXT_WIDTH, width);
        if (frame_arg(4))
            surface_fill_rectangle(SCREEN_SURFACE, frame_int(1), frame_int(2), (int16_t)(width + 2), 7, 0);
        AX = 0xffff;
        DX = BX = frame_arg(3);
        call_far_function_popping(font_set_colors, 1, frame_arg(3));
        AX = (uint16_t)(frame_arg(1) + 1);
        DX = (uint16_t)(frame_arg(2) + 1);
        BX = SCREEN_SURFACE;
        call_far_function_popping(font_draw_text, 5, 0, lea(TEXT), SS, data_word(TINY_FONT), data_word(TINY_FONT + 2));
    }
    frame_leave();
    result_none();
}

/* A row of `count` icons (AX the icon; DX the count the spacing is worked out for, BX the count
 * drawn), the last `deficit` of them crossed out, from x (the argument moves along), with the
 * numbers when ICON_ROW_SHOW_NUMBERS is set or the icons are only a pixel apart. */
LIFTED_FAR_POPPING(icon_row_draw, 0xc) /* void (int icon in AX, int count in DX, int shown in BX, int flags,
                                         int deficit, int centre_width, int width, int y, int x) */
{
    enum {
        ICON = 0x20, SPACING_COUNT = 0x1e, COUNT = 0x1c, SHIFTED_COUNT = 0x1a, PLAIN_SHIFTED = 0x18,
        SPACING = 0x16, SHIFT = 0x14, CROSS_X = 0x12, I = 0x10, START_X = 0xe, SPREAD = 0xc,
        DEFICIT = 0xa, ACCUMULATED = 8, PLAIN = 6, LEFTOVER = 4, SHOW = 2,
    };
    enum { FLAGS = 6, DEFICIT_ARGUMENT = 8, CENTRE_WIDTH = 0xa, WIDTH = 0xc, Y = 0xe, X = 0x10 };
    frame_enter(0x1a);
    PUSH(BX);
    PUSH(DX);
    PUSH(AX);
#define ARG(offset) RW(SS, (uint16_t)(BP + (offset)))
#define SET_ARG(offset, value) WW(SS, (uint16_t)(BP + (offset)), (uint16_t)(value))
    slw(CROSS_X, 0);
    slw(SPACING, call_far_function_popping(icon_row_spacing, 7, ARG(FLAGS), lea(SHIFT), lea(LEFTOVER),
                                           ARG(CENTRE_WIDTH), ARG(WIDTH), ARG(Y), (uint16_t)(BP + X)));
    if (lw(SPACING)) {
        slw(ACCUMULATED, 0);
        slw(DEFICIT, ARG(DEFICIT_ARGUMENT));
        slw(PLAIN_SHIFTED, lw(COUNT) - lw(DEFICIT));
        slw(PLAIN, lw(PLAIN_SHIFTED));
        uint8_t shift = (uint8_t)lw(SHIFT);
        SET_ARG(DEFICIT_ARGUMENT, shift_right((int16_t)ARG(DEFICIT_ARGUMENT), shift));
        slw(PLAIN_SHIFTED, shift_right(li(PLAIN_SHIFTED), shift));
        slw(SPREAD, shift_right(li(SPACING_COUNT), shift));
        slw(SHIFTED_COUNT, shift_right(li(COUNT), shift));
        /* (halved: an odd number of each counts the half one with the plain icons) */
        if (lw(SHIFT) && (lw(DEFICIT) & lw(PLAIN) & 1))
            slw(PLAIN, lw(PLAIN) + 1);
        slw(START_X, ARG(X));
        for (slw(I, 0); li(I) < li(SHIFTED_COUNT); slw(I, lw(I) + 1)) {
            int16_t y = (int16_t)(ARG(Y) + 1);
            if (ARG(FLAGS) & ICON_ROW_SHADOWED) {
                AX = lw(ICON);
                DX = ARG(X);
                BX = U16(y);
                call_far_function_popping(icon_draw_with_shadow, 1, 3);
            } else {
                draw_icon(lw(ICON), (int16_t)ARG(X), y);
            }
            if (li(PLAIN_SHIFTED) == li(I))
                slw(CROSS_X, ARG(X));
            if (li(PLAIN_SHIFTED) <= li(I))
                draw_icon(ICON_CROSS, (int16_t)ARG(X), y);
            SET_ARG(X, ARG(X) + lw(SPACING));
            if (ARG(FLAGS) & ICON_ROW_SPREAD) {
                slw(ACCUMULATED, lw(ACCUMULATED) + lw(LEFTOVER));
                while (li(ACCUMULATED) >= li(SPREAD)) {
                    slw(ACCUMULATED, lw(ACCUMULATED) - lw(SPREAD));
                    SET_ARG(X, ARG(X) + 1);
                }
            }
        }
        slw(SHOW, data_word(ICON_ROW_SHOW_NUMBERS));
        if (lw(SPACING) == 1 && li(COUNT) > 1)
            slw(SHOW, 1);
        if (lw(SHOW)) {
            call_far_function(icon_row_draw_number, 5, lw(PLAIN), (uint16_t)(lw(START_X) + 2), ARG(Y), 0xf, 1);
            call_far_function(icon_row_draw_number, 5, lw(DEFICIT), (uint16_t)(lw(CROSS_X) + 2), ARG(Y), 0xc, 1);
        }
    }
#undef ARG
#undef SET_ARG
    frame_leave();
    result_none();
}

/* Which icon of a row (laid out as icon_row_draw does) the mouse is on, or -1. */
LIFTED_FAR_POPPING(icon_row_icon_at, 0xa) /* int (int icon in AX, int count in DX, int shown in BX, int flags,
                                            int centre_width, int width, int y, int x) */
{
    enum { SHIFT = 6 };
    int16_t icon = (int16_t)AX, count = (int16_t)DX;
    uint16_t flags = arg_far(0);
    int16_t y = (int16_t)arg_far(3);
    uint16_t x_argument = (uint16_t)(SP + 4 + 2 * 4);
    frame_enter(0xc);
    int16_t found = -1;
    int16_t spacing = (int16_t)call_far_function_popping(icon_row_spacing, 7, flags, lea(SHIFT), 0, frame_arg(1),
                                                         frame_arg(2), U16(y), x_argument);
    if (spacing) {
        int16_t width = icon_width(icon);
        if (flags & ICON_ROW_SHADOWED)
            width = (int16_t)(width + 2);
        int16_t height = icon_height(icon);
        int16_t x = (int16_t)(RW(SS, x_argument) + (count - 1) * spacing);
        for (int16_t i = (int16_t)(count - 1); found < 0 && i >= 0; i--) {
            AX = U16(x);
            DX = U16(y + 1);
            BX = U16(x + width - 1);
            if (call_far_function_popping(mouse_within_bounds, 1, U16(y + height)))
                found = i;
            x = (int16_t)(x - spacing);
        }
        WW(SS, x_argument, U16(x));
    }
    frame_leave();
    result_word(U16(found));
}

/* The icon rows' entries, side by side from x (AX; y in DX) in the width (BX), `gap` pixels apart
 * (less, down to 0, and the icons overlapping, when they do not fit): each entry's amount of
 * icons, those in deficit crossed (ICON_ROWS_ICONS' flags: 0x8000 all crossed, 0x4000 shown as
 * lacking), with the numbers as icon_row_draw shows them. */
LIFTED_FAR_POPPING(icon_rows_draw, 2) /* void (int x in AX, int y in DX, int width in BX, int gap) */
{
    int16_t x = (int16_t)AX, y = (int16_t)DX, width = (int16_t)BX;
    uint16_t gap_argument = (uint16_t)(SP + 4);
    int16_t gap = (int16_t)RW(SS, gap_argument);
    int16_t count = (int16_t)data_word(ICON_ROWS_COUNT);
#define AMOUNT(i) ((int16_t)data_word((uint16_t)(ICON_ROWS_AMOUNTS + 2 * (i))))
#define DEFICIT(i) ((int16_t)data_word((uint16_t)(ICON_ROWS_DEFICITS + 2 * (i))))
#define ICON(i) data_word((uint16_t)(ICON_ROWS_ICONS + 2 * (i)))
    int16_t step = 0, shift = 0, rows_of_several = 0, extra = 0;
    for (int16_t i = 0; i < count; i++) {
        int16_t amount = AMOUNT(i);
        if (amount > 1) {
            rows_of_several++;
            extra = (int16_t)(extra + amount - 1);
        }
    }
    int16_t widths = 0;
    for (int16_t i = 0; i < count; i++)
        widths = (int16_t)(widths + icon_width((int16_t)(ICON(i) & 0xfff)));
    /* Room for the icons past the first of each entry: closing the gaps first, then overlapping
     * the first icons. */
    int16_t overlap = 0, room;
    do {
        int16_t first_icons = (int16_t)(widths - count * overlap);
        if (first_icons < 0)
            first_icons = 0;
        room = (int16_t)((1 - count) * gap - first_icons + width);
        if (room < rows_of_several) {
            if (gap > 0)
                gap--;
            else if (first_icons > 0)
                overlap++;
            else
                room = rows_of_several;
        }
    } while (rows_of_several > room);
    WW(SS, gap_argument, U16(gap));
    if (extra) {
        step = (int16_t)(room / extra);
        if (step == 0)
            do
                shift++;
            while (shift_right(extra, (uint16_t)shift) > room);
    }
    for (int16_t i = 0; i < count; i++) {
        int16_t spacing = 1;
        if (step) {
            spacing = (int16_t)(icon_width((int16_t)(ICON(i) & 0xfff)) + 1);
            if (spacing > step)
                spacing = step;
        }
        int16_t plain = (int16_t)(AMOUNT(i) - DEFICIT(i));
        int16_t first_crossed = shift_right(plain, (uint16_t)shift);
        int16_t start_x = x, cross_x = -1;
        for (int16_t j = 0; shift_right(AMOUNT(i), (uint16_t)shift) > j; j++) {
            if (j == first_crossed)
                cross_x = x;
            uint16_t flags = ICON(i);
            if ((flags & 0x4000) && j < first_crossed) {
                draw_icon(ICON_CROSSED_OUT, x, y);
            } else {
                draw_icon(flags & 0x0fff, x, y);
                if ((flags & 0x8000) || (j >= first_crossed && !(flags & 0x4000)))
                    draw_icon(ICON_CROSS, x, y);
            }
            if (shift_right(AMOUNT(i), (uint16_t)shift) - 1 > j)
                x = (int16_t)(x + spacing);
        }
        int show = data_word(ICON_ROW_SHOW_NUMBERS) || (spacing == 1 && AMOUNT(i) > 1);
        if (show) {
            int16_t crossed = DEFICIT(i);
            if (ICON(i) & 0x4000) {
                plain = (int16_t)(plain + crossed);
                crossed = 0;
            }
            call_far_function(icon_row_draw_number, 5, U16(plain), U16(start_x + 2), U16(y),
                              (ICON(i) & 0x8000) ? 0xc : 0xf, 1);
            call_far_function(icon_row_draw_number, 5, U16(crossed), U16(cross_x + 2), U16(y),
                              (ICON(i) & 0x4000) ? 0xf : 0xc, 1);
        }
        x = (int16_t)(x + icon_width((int16_t)(ICON(i) & 0xfff)) - overlap + gap);
    }
#undef AMOUNT
#undef DEFICIT
#undef ICON
    result_none();
}

LIFTED_FAR(icon_rows_clear) /* void (void) */
{
    set_data_word(ICON_ROWS_COUNT, 0);
    return_nothing();
}

/* Adds an entry to the icon rows: AX the icon (and flags), DX the amount, BX the deficit; none
 * when both are 0. */
LIFTED_FAR(icon_rows_add) /* void (int icon in AX, int amount in DX, int deficit in BX) */
{
    if (DX || BX) {
        uint16_t entry = (uint16_t)(2 * data_word(ICON_ROWS_COUNT));
        set_data_word((uint16_t)(ICON_ROWS_ICONS + entry), AX);
        set_data_word((uint16_t)(ICON_ROWS_AMOUNTS + entry), DX);
        set_data_word((uint16_t)(ICON_ROWS_DEFICITS + entry), BX);
        set_data_word(ICON_ROWS_COUNT, (uint16_t)(data_word(ICON_ROWS_COUNT) + 1));
        AX = BX;
    }
    return_nothing();
}

/* ---- the units' icons (segment 012b) ---- */

/* A colonist's icon by specialty (AX): the experts of the jobs past the 19 skills have their own;
 * the others the free colonist's numbering (specialty + 0x52). */
LIFTED_FAR(specialty_icon) /* int (int specialty in AX) */
{
    static const uint8_t icons[] = {0x65, 0x3b, 0x3c, 0x3d, 0, 0x3e, 0x6b, 0x6c, 0x43, 0x65};
    uint16_t specialty = AX;
    uint16_t index = (uint16_t)(specialty - FREE_COLONIST);
    uint16_t icon = index < 10 && icons[index] ? icons[index] : (uint16_t)(specialty + 0x52);
    CX = specialty;
    AX = DX = icon;
}

/* A unit's icon (AX the unit): its type's, a colonist's by specialty; soldiers, pioneers,
 * missionaries, dragoons and scouts who are not experts have their own; damaged artillery too. */
LIFTED_FAR(unit_icon) /* int (int unit in AX) */
{
    uint16_t record = (uint16_t)(UNITS + AX * UNIT_SIZE);
    uint8_t type = data_byte((uint16_t)(record + UNIT_TYPE));
    int16_t icon = data_byte((uint16_t)(UNIT_TYPES + type * UNIT_TYPE_SIZE + UNIT_TYPE_ICON));
    int16_t specialty = (int8_t)data_byte((uint16_t)(record + UNIT_SPECIALTY));
    if (type == COLONIST) {
        AX = U16(specialty);
        icon = (int16_t)call_far_function(specialty_icon, 0);
    }
    if (type == PIONEER && specialty != HARDY_PIONEER)
        icon = 0x4a;
    if (type == SOLDIER && specialty != VETERAN_SOLDIER)
        icon = 0x4b;
    if (type == DRAGOON && specialty != VETERAN_SOLDIER)
        icon = 0x4d;
    if (type == SCOUT && specialty != SEASONED_SCOUT)
        icon = 0x4c;
    if (type == MISSIONARY && specialty != JESUIT_MISSIONARY)
        icon = 0x4e;
    if (type == ARTILLERY && (data_byte((uint16_t)(record + UNIT_STATUS)) & UNIT_STATUS_DAMAGED))
        icon = 0x42;
    result_word(U16(icon));
}

/* The icon shown for a unit (AX) on the map: with DX set, the first ship on its tile instead
 * when there is one. The unit shown goes to the near pointer in BX. */
LIFTED_FAR(unit_stack_display_icon) /* int (int unit in AX, int ships_first in DX, int *shown in BX) */
{
    uint16_t unit = AX, shown_pointer = BX;
    int16_t shown = -1;
    if (DX) {
        for (int16_t other = (int16_t)call_far_function(unit_first_on_tile, 0); other >= 0;) {
            uint8_t type = data_byte((uint16_t)(UNITS + other * UNIT_SIZE + UNIT_TYPE));
            if (type >= CARAVEL && type <= MAN_O_WAR)
                shown = other;
            AX = U16(other);
            other = (int16_t)call_far_function(unit_next_on_tile, 0);
            if (shown >= 0)
                break;
        }
    }
    if (shown < 0)
        shown = (int16_t)unit;
    WW(DS, shown_pointer, U16(shown));
    AX = U16(shown);
    result_word(call_far_function(unit_icon, 0));
}

/* An icon (AX) at (DX, BX): flags 1 its silhouette (black, or 0x5f with flag 4), 2 the icon
 * itself 2 pixels to the right. */
LIFTED_FAR_POPPING(icon_draw_with_shadow, 2) /* void (int icon in AX, int x in DX, int y in BX, int flags) */
{
    uint16_t icon = AX, x = DX, y = BX, flags = arg_far(0);
    if (flags & 1) {
        AX = icon;
        BX = SCREEN_SURFACE;
        DX = x;
        call_far_function_popping(sprite_draw_silhouette, 4, (flags & 4) ? 0x5f : 0, y, data_word(ICON_SPRITES),
                                  data_word(ICON_SPRITES + 2));
    }
    if (flags & 2)
        draw_icon(icon, (int16_t)(x + 2), (int16_t)y);
    result_none();
}
