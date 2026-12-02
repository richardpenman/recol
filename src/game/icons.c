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
        call_far_function(crt_itoa, 3, frame_arg(0), local_address(TEXT), 10);
        AX = 0;
        int16_t width = (int16_t)(call_far_function_popping(font_text_width, 4, local_address(TEXT), SS, data_word(TINY_FONT),
                                                            data_word(TINY_FONT + 2)) - 1);
        set_local_word(TEXT_WIDTH, width);
        if (frame_arg(4))
            surface_fill_rectangle(SCREEN_SURFACE, frame_int(1), frame_int(2), (int16_t)(width + 2), 7, 0);
        AX = 0xffff;
        DX = BX = frame_arg(3);
        call_far_function_popping(font_set_colors, 1, frame_arg(3));
        AX = (uint16_t)(frame_arg(1) + 1);
        DX = (uint16_t)(frame_arg(2) + 1);
        BX = SCREEN_SURFACE;
        call_far_function_popping(font_draw_text, 5, 0, local_address(TEXT), SS, data_word(TINY_FONT), data_word(TINY_FONT + 2));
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
    set_local_word(CROSS_X, 0);
    set_local_word(SPACING, call_far_function_popping(icon_row_spacing, 7, ARG(FLAGS), local_address(SHIFT), local_address(LEFTOVER),
                                           ARG(CENTRE_WIDTH), ARG(WIDTH), ARG(Y), (uint16_t)(BP + X)));
    if (local_word(SPACING)) {
        set_local_word(ACCUMULATED, 0);
        set_local_word(DEFICIT, ARG(DEFICIT_ARGUMENT));
        set_local_word(PLAIN_SHIFTED, local_word(COUNT) - local_word(DEFICIT));
        set_local_word(PLAIN, local_word(PLAIN_SHIFTED));
        uint8_t shift = (uint8_t)local_word(SHIFT);
        SET_ARG(DEFICIT_ARGUMENT, shift_right((int16_t)ARG(DEFICIT_ARGUMENT), shift));
        set_local_word(PLAIN_SHIFTED, shift_right(local_int(PLAIN_SHIFTED), shift));
        set_local_word(SPREAD, shift_right(local_int(SPACING_COUNT), shift));
        set_local_word(SHIFTED_COUNT, shift_right(local_int(COUNT), shift));
        /* (halved: an odd number of each counts the half one with the plain icons) */
        if (local_word(SHIFT) && (local_word(DEFICIT) & local_word(PLAIN) & 1))
            set_local_word(PLAIN, local_word(PLAIN) + 1);
        set_local_word(START_X, ARG(X));
        for (set_local_word(I, 0); local_int(I) < local_int(SHIFTED_COUNT); set_local_word(I, local_word(I) + 1)) {
            int16_t y = (int16_t)(ARG(Y) + 1);
            if (ARG(FLAGS) & ICON_ROW_SHADOWED) {
                AX = local_word(ICON);
                DX = ARG(X);
                BX = U16(y);
                call_far_function_popping(icon_draw_with_shadow, 1, 3);
            } else {
                draw_icon(local_word(ICON), (int16_t)ARG(X), y);
            }
            if (local_int(PLAIN_SHIFTED) == local_int(I))
                set_local_word(CROSS_X, ARG(X));
            if (local_int(PLAIN_SHIFTED) <= local_int(I))
                draw_icon(ICON_CROSS, (int16_t)ARG(X), y);
            SET_ARG(X, ARG(X) + local_word(SPACING));
            if (ARG(FLAGS) & ICON_ROW_SPREAD) {
                set_local_word(ACCUMULATED, local_word(ACCUMULATED) + local_word(LEFTOVER));
                while (local_int(ACCUMULATED) >= local_int(SPREAD)) {
                    set_local_word(ACCUMULATED, local_word(ACCUMULATED) - local_word(SPREAD));
                    SET_ARG(X, ARG(X) + 1);
                }
            }
        }
        set_local_word(SHOW, data_word(ICON_ROW_SHOW_NUMBERS));
        if (local_word(SPACING) == 1 && local_int(COUNT) > 1)
            set_local_word(SHOW, 1);
        if (local_word(SHOW)) {
            call_far_function(icon_row_draw_number, 5, local_word(PLAIN), (uint16_t)(local_word(START_X) + 2), ARG(Y), 0xf, 1);
            call_far_function(icon_row_draw_number, 5, local_word(DEFICIT), (uint16_t)(local_word(CROSS_X) + 2), ARG(Y), 0xc, 1);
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
    int16_t spacing = (int16_t)call_far_function_popping(icon_row_spacing, 7, flags, local_address(SHIFT), 0, frame_arg(1),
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

/* ---- a unit, a village, a colony drawn on the map (segment 012b) ----
 * Register routines that remove their stack arguments: unit_draw, village_draw and colony_draw
 * are replaced in zoom.c (drawn reduced at the resizable screen's fine sizes), which calls these
 * otherwise. Each runs with the state of the call and does all but the return (retf n); the
 * *_plain functions add the return, for calls as a function of the program. */

enum {
    UNIT_DRAW_STACKED = 0x80,       /* unit_draw's flags (DX): the flag doubled when more units are on
                                       the tile */
    UNIT_DRAW_SHIPS_FIRST = 0x40,   /* the tile's first ship shown (unit_stack_display_icon) */
    UNIT_DRAW_NO_LETTER = 0x20,     /* (cleared at the entry: the flag's letter is always drawn) */
    DEBUG_SHOW_VILLAGE_ALARM = 0x01,    /* DEBUG_FLAGS bits: a village's alarm as a number */
    DEBUG_SHOW_UNIT_PLANS = 0x08,       /* with the cheat mode, a computer player's unit's UNIT_AI_PLAN */
    VILLAGE_SPRITE = 0x0b,          /* ICONS.SS: a village, + its tribe's level (0 to 3) */
    VILLAGE_CAPITAL_SPRITE = 0x12,  /* drawn over a capital */
    COLONY_SPRITE = 0x01,           /* a colony, + 0 with a stockade, 1 a fort, 2 a fortress, 3 none */
    COLONY_FLAG_SPRITE = 0x77,      /* + the nation: its flag */
    REBEL_FLAG_SPRITE = 0x83,       /* the rebels' flag (the player's colonies after independence) */
};

/* Where unit_draw puts the flag (a box with a letter) against the unit's icon. */
enum {
    FLAG_RIGHT_BOTTOM,  /* right of it, at its bottom (the icon drawn over it) */
    FLAG_RIGHT_TOP,     /* right of it, at its top (the icon drawn over it): the large ships */
    FLAG_MIDDLE_TOP,    /* at its middle: wagon trains, treasure, artillery */
    FLAG_LEFT,          /* left of it, the icon moved right: the mounted units and the small ships */
    FLAG_MIDDLE_LOWER,  /* at its middle, 2 pixels lower: damaged artillery */
};

/* A rectangle filled on the surface record at SS:record (one passed by value to the caller). */
static void fill_on_surface(uint16_t record, int16_t x, int16_t y, int16_t width, int16_t height, uint8_t colour)
{
    AX = U16(x);
    DX = U16(y);
    BX = U16(width);
    call_far_function_popping(fill_rectangle, 6, colour, U16(height), RW(SS, record), RW(SS, (uint16_t)(record + 2)),
                              RW(SS, (uint16_t)(record + 4)), RW(SS, (uint16_t)(record + 6)));
}

static void icon_with_shadow(uint16_t icon, int16_t x, int16_t y, uint16_t flags)
{
    AX = icon;
    DX = U16(x);
    BX = U16(y);
    call_far_function_popping(icon_draw_with_shadow, 1, flags);
}

/* An ICONS.SS sprite scaled, centred on x, its bottom row at y, on the surface record at `surface`. */
static void draw_scaled(uint16_t sprite, int16_t x, uint16_t surface, int16_t scale, int16_t y)
{
    FarPointer sheet = data_far_pointer(ICON_SPRITES);
    AX = sprite;
    DX = U16(x);
    BX = surface;
    call_far_function_popping(sprite_draw_scaled, 4, U16(scale), U16(y), sheet.offset, sheet.segment);
}

/* A unit (AX; with UNIT_DRAW_SHIPS_FIRST the tile's first ship instead) on the screen surface at
 * (x, y), its icon centred in the width, with its flag: at full scale a box of the nation's colour
 * with a letter (the orders' key; a foreign ship's holds in use, a hidden privateer's X on black; a
 * damaged ship's digit, a cross over it), doubled for a stack; at half scale the icon and a 2x2 box
 * of the colour; at other scales the box alone. */
void unit_draw_body(void) /* void (int unit in AX, int flags in DX, int x in BX, int scale, int width, int y) */
{
    enum { LETTER = 0x32, LETTER_END = 0x31, SHOWN = 0x2a, RECTANGLE = 0x3e, RECTANGLE_WIDTH = 0x36,
           RECTANGLE_HEIGHT = 0x34, FLAGS = 0x4a, X = 0x48 };
    uint16_t unit = AX;
    frame_enter(0x46);
    PUSH(BX);
    PUSH(DX);
    PUSH(AX);
    PUSH(DI);
    PUSH(SI);
    int16_t x = local_int(X), scale = frame_int(0), width = frame_int(1), y = frame_int(2);
    FarPointer sheet = data_far_pointer(ICON_SPRITES), tiny = data_far_pointer(TINY_FONT);
    set_local_byte(FLAGS, local_signed_byte(FLAGS) & ~UNIT_DRAW_NO_LETTER);
    uint16_t flags = local_word(FLAGS);
    AX = unit;
    DX = flags & UNIT_DRAW_SHIPS_FIRST;
    BX = local_address(SHOWN);
    uint16_t icon = call_far_function(unit_stack_display_icon, 0);
    int stacked = 0;
    if (flags & UNIT_DRAW_STACKED) {
        AX = unit;
        AX = call_far_function(unit_first_on_tile, 0);
        stacked = (int16_t)call_far_function(unit_next_on_tile, 0) >= 0;
    }
    uint16_t record = (uint16_t)(UNITS + local_word(SHOWN) * UNIT_SIZE);
    uint8_t type = data_byte((uint16_t)(record + UNIT_TYPE));
    int ship = type >= CARAVEL && type <= MAN_O_WAR;
    int kind = FLAG_RIGHT_BOTTOM;
    switch (type) {
    case GALLEON: case PRIVATEER: case FRIGATE: case MAN_O_WAR:
        kind = FLAG_RIGHT_TOP;
        break;
    case CARAVEL: case MERCHANTMAN: case DRAGOON: case SCOUT: case CONTINENTAL_CAVALRY: case CAVALRY:
    case MOUNTED_BRAVE: case MOUNTED_WARRIOR:
        kind = FLAG_LEFT;
        break;
    case TREASURE: case WAGON_TRAIN:
        kind = FLAG_MIDDLE_TOP;
        break;
    case ARTILLERY:
        kind = (data_byte((uint16_t)(record + UNIT_STATUS)) & UNIT_STATUS_DAMAGED) ? FLAG_MIDDLE_LOWER : FLAG_MIDDLE_TOP;
        break;
    }
    /* the letter: the orders' key (the natives' none) */
    int16_t nation = data_byte((uint16_t)(record + UNIT_NATION)) & 0x0f;
    uint16_t orders = nation >= EUROPEAN_NATION_COUNT ? 0 : data_byte((uint16_t)(record + UNIT_ORDERS));
    uint8_t letter = data_byte((uint16_t)(ORDER_LETTERS + orders));
    int privateer_hidden = 0;
    if (ship && data_word(VIEWING_NATION) != U16(nation)) {
        letter = (uint8_t)(data_byte((uint16_t)(record + UNIT_CARGO_COUNT)) + '0');
        if (type == PRIVATEER && !data_word(REVEAL_MAP)) {
            privateer_hidden = 1;
            letter = 'X';
        }
    }
    if (nation < EUROPEAN_NATION_COUNT &&
        data_byte((uint16_t)(PLAYERS + nation * PLAYER_SIZE + PLAYER_CONTROL)) != 0 &&
        (data_byte(HEADER_FLAGS_HIGH) & HEADER_FLAG_CHEAT_MODE) && (data_byte(DEBUG_FLAGS) & DEBUG_SHOW_UNIT_PLANS)) {
        letter = data_byte((uint16_t)(record + UNIT_AI_PLAN));
        if (letter >= 0x80)
            letter = 'E';
    }
    uint8_t text_colour = data_byte((uint16_t)(NATION_COLORS + nation));
    uint8_t box_colour = privateer_hidden ? 0 : text_colour;
    /* a damaged ship (damaged artillery has its own icon): a digit, the type's UNIT_TYPE_COMBAT
     * byte less its UNIT_WORK_TURNS, halved (rounded up) off the map's edge; '+' from 10 */
    int damaged = (data_byte((uint16_t)(record + UNIT_STATUS)) & UNIT_STATUS_DAMAGED) && type != ARTILLERY;
    if (damaged) {
        int16_t turns = (int16_t)(data_byte((uint16_t)(UNIT_TYPES + type * UNIT_TYPE_SIZE + UNIT_TYPE_COMBAT)) -
                                  data_byte((uint16_t)(record + UNIT_WORK_TURNS)));
        if (call_far_function(map_is_inner_tile, 2, data_byte((uint16_t)(record + UNIT_X)),
                              data_byte((uint16_t)(record + UNIT_Y))))
            turns = (int16_t)((int16_t)(turns + 1) >> 1);
        letter = turns < 10 ? (uint8_t)(turns + '0') : '+';
    }
    set_local_byte(LETTER, letter);
    set_local_byte(LETTER_END, 0);
    AX = 0;
    int16_t box_width = (int16_t)(call_far_function_popping(font_text_width, 4, local_address(LETTER), SS, tiny.offset,
                                                            tiny.segment) + 3);
    int16_t box_height = (int16_t)(far_byte(tiny, 0) + 3);
    int16_t icon_w = icon_width((int16_t)icon), drawn_width, height;
    if (scale == 100) {
        drawn_width = (int16_t)(box_width + icon_w);
        height = icon_height((int16_t)icon);
    } else {
        AX = icon;
        DX = U16(x);
        BX = U16(y);
        call_far_function_popping(sprite_scaled_rectangle, 5, local_address(RECTANGLE), SS, U16(scale), sheet.offset,
                                  sheet.segment);
        drawn_width = local_int(RECTANGLE_WIDTH);
        height = local_int(RECTANGLE_HEIGHT);
    }
    int16_t left = x;
    if (width > drawn_width)
        left = (int16_t)(left + ((int16_t)(width - drawn_width) >> 1));

    if (scale != 100) {
        int16_t box_x = x, box_y = y;
        if (scale == 25) {
            box_x = (int16_t)(x + 1);
            box_y = (int16_t)(y + 1);
        } else if (scale == 50) {
            box_x = (int16_t)(x + 5);
            box_y = (int16_t)(y + 5);
            draw_scaled(icon, (int16_t)((drawn_width >> 1) + left), SCREEN_SURFACE, scale, (int16_t)(y + height - 1));
        }
        surface_fill_rectangle(SCREEN_SURFACE, box_x, box_y, 2, 2, box_colour);
    } else {
        int16_t icon_x = left, right = (int16_t)(left + icon_w), total = (int16_t)(box_width + icon_w);
        int16_t box_x, box_y, behind_x, behind_y;   /* the flag, and the one behind it (a stack) */
        if (total > 16)
            right = (int16_t)(right - (total - 16));
        int icon_first = 1;
        switch (kind) {
        case FLAG_RIGHT_TOP:
            box_x = right;
            box_y = y;
            behind_x = (int16_t)(right - 2);
            behind_y = (int16_t)(y + 2);
            icon_first = 0;
            break;
        case FLAG_MIDDLE_TOP:
        case FLAG_MIDDLE_LOWER:
            box_x = (int16_t)(left - (box_width >> 1) + 9);
            box_y = kind == FLAG_MIDDLE_LOWER ? (int16_t)(y + 2) : y;
            behind_x = (int16_t)(box_x - 2);
            behind_y = (int16_t)(box_y + 2);
            break;
        case FLAG_LEFT:
            box_x = left;
            box_y = y;
            behind_x = (int16_t)(left + 2);
            behind_y = (int16_t)(y + 2);
            icon_x = (int16_t)(left + box_width);
            if (total + 2 > 16)
                icon_x = (int16_t)(icon_x - (total - 14));
            break;
        default:
            box_x = right;
            box_y = (int16_t)(y - box_height + height);
            behind_x = (int16_t)(right - 2);
            behind_y = (int16_t)(box_y - 2);
            icon_first = 0;
            break;
        }
        if (icon_first)
            icon_with_shadow(icon, icon_x, y, 1);
        if (stacked) {
            surface_fill_rectangle(SCREEN_SURFACE, behind_x, behind_y, box_width, box_height, 0);
            surface_fill_rectangle(SCREEN_SURFACE, (int16_t)(behind_x + 1), (int16_t)(behind_y + 1),
                                   (int16_t)(box_width - 2), (int16_t)(box_height - 2), box_colour);
        }
        surface_fill_rectangle(SCREEN_SURFACE, box_x, box_y, box_width, box_height, 0);
        surface_fill_rectangle(SCREEN_SURFACE, (int16_t)(box_x + 1), (int16_t)(box_y + 1), (int16_t)(box_width - 2),
                               (int16_t)(box_height - 2), box_colour);
        if (!icon_first)
            icon_with_shadow(icon, icon_x, y, 1);
        icon_with_shadow(icon, icon_x, y, 2);
        /* the letter: black, or the nation's darker colour when sentried or fortified */
        if (orders == ORDERS_SENTRY || orders == ORDERS_FORTIFIED)
            text_colour = nation < EUROPEAN_NATION_COUNT ? (uint8_t)(text_colour - 8) : 8;
        else
            text_colour = 0;
        if (privateer_hidden)
            text_colour = 0x0f;
        if (damaged)
            text_colour = nation == 2 ? 0x0c : 0x0f;
        AX = 0xffff;
        DX = BX = text_colour;
        call_far_function_popping(font_set_colors, 1, text_colour);
        AX = U16(box_x + 2);
        DX = U16(box_y + 2);
        BX = SCREEN_SURFACE;
        call_far_function_popping(font_draw_text, 5, 0, local_address(LETTER), SS, tiny.offset, tiny.segment);
        if (damaged)
            draw_icon(ICON_CROSS, (int16_t)(icon_x + 4), (int16_t)(y + 4));
    }
    SI = POP();
    DI = POP();
    frame_leave();
}

void unit_draw_plain(void)
{
    unit_draw_body();
    RET_FAR(6);
}

/* A village (AX) at (x, y) on the surface (by value): its tribe's level's sprite, a capital's
 * mark; at full and half scale the nomads' and the second level's dots of people (the tribe's
 * colour); at full scale the bars of the most threatening European nation's alarm (the viewing
 * nation's own: green, blue, yellow, red as it grows), the mission's cross and, with the debug
 * flag, the viewing nation's alarm as a number; at 25 or less the tile in the tribe's colour. */
void village_draw_body(void) /* void (int village in AX, int x in DX, int y in BX, int scale, Surface) */
{
    enum { THREAT = 0x0e, TEXT = 0x5e };
    static const int8_t dots[2][2][3][3] = {    /* x, y, width (0: none), by scale and level */
        {{{3, 4, 1}, {12, 4, 1}, {9, 6, 1}}, {{4, 9, 2}, {9, 11, 3}, {0, 0, 0}}},  /* full scale */
        {{{2, 2, 1}, {6, 2, 1}, {5, 3, 1}}, {{2, 4, 1}, {5, 5, 1}, {0, 0, 0}}},    /* half */
    };
    uint16_t village = AX;
    int16_t x = (int16_t)DX, y = (int16_t)BX;
    frame_enter(0x60);
    PUSH(BX);
    PUSH(DX);
    PUSH(AX);
    PUSH(DI);
    PUSH(SI);
    int16_t scale = frame_int(0);
    uint16_t surface = (uint16_t)(BP + 8);  /* the surface record (arguments 1 to 4) */
    uint16_t record = (uint16_t)(VILLAGES + village * VILLAGE_SIZE);
    int16_t tribe = (int16_t)(data_byte((uint16_t)(record + VILLAGE_NATION)) - 4);
    uint8_t level = data_byte((uint16_t)(TRIBES + tribe * TRIBE_SIZE + TRIBE_LEVEL));
    int16_t tile = 16;
    if (scale < 100) {
        x = (int16_t)(x - shift_right(2, data_byte(VIEW_ZOOM)));
        tile = (int16_t)data_word(VIEW_TILE_PIXELS_COPY);
    }
    int16_t bottom = (int16_t)(y + tile - 1), centre = (int16_t)((tile >> 1) + x);
    draw_scaled((uint16_t)((level > 3 ? 3 : level) + VILLAGE_SPRITE), centre, surface, scale, bottom);
    uint8_t colour = data_byte((uint16_t)(NATION_COLORS + 4 + tribe));
    if ((scale == 100 || scale == 50) && level < 2)
        for (int i = 0; i < 3 && dots[scale == 50][level][i][2]; i++) {
            const int8_t *dot = dots[scale == 50][level][i];
            fill_on_surface(surface, (int16_t)(x + dot[0]), (int16_t)(y + dot[1]), dot[2], 1, colour);
        }
    if (data_byte((uint16_t)(record + VILLAGE_FLAGS)) & VILLAGE_FLAGS_CAPITAL)
        draw_scaled(VILLAGE_CAPITAL_SPRITE, centre, surface, scale, bottom);
    if (scale == 100) {
        int16_t bar_x = (int16_t)(x + 6);
        int16_t nation = (int16_t)call_far_function(village_most_threatening_nation, 2, village, local_address(THREAT));
        int16_t bars = local_int(THREAT);
        if (nation >= 0) {
            uint8_t inside, edge;
            if (data_word(VIEWING_NATION) == U16(nation)) {
                uint16_t alarm_at = (uint16_t)(VILLAGES + VILLAGE_ALARM + (village * 9 + nation) * 2);
                int16_t alarm = (int16_t)data_word(alarm_at);
                if (alarm < 0)
                    alarm = 0;
                set_data_word(alarm_at, U16(alarm));
                int16_t step = (int16_t)(alarm >> 5);
                if (step > 3)
                    step = 3;
                if ((int16_t)call_far_function(tribe_alarm, 2, U16(tribe), U16(nation)) >= 75)
                    step = 3;
                inside = step == 0 ? 0x0a : step == 1 ? 0x0b : step == 2 ? 0x0e : 0x0c;
                edge = 0;
            } else {
                bars = 1;
                inside = edge = data_byte((uint16_t)(NATION_COLORS + nation));
            }
            if (bars >= 0) {
                int16_t bar_y = (int16_t)(y + 4);
                do {
                    if (bars <= 2)
                        inside = (uint8_t)(inside - 8);
                    fill_on_surface(surface, bar_x, bar_y, 3, 7, edge);
                    fill_on_surface(surface, (int16_t)(bar_x + 1), (int16_t)(bar_y + 1), 1, 5, inside);
                    fill_on_surface(surface, (int16_t)(bar_x + 1), (int16_t)(bar_y + 4), 1, 1, edge);
                    bar_x = (int16_t)(bar_x + 2);
                    bars = (int16_t)(bars - 4);
                } while (bars >= 0);
            }
            bar_x = (int16_t)(bar_x + 2);
        }
        /* the mission: a cross of its nation's colour (darker without bit 0x10) on black */
        int8_t mission = (int8_t)data_byte((uint16_t)(record + VILLAGE_MISSION));
        if (mission >= 0) {
            uint8_t cross = (uint8_t)(data_byte((uint16_t)(NATION_COLORS + (mission & 0x0f))) +
                                      ((mission & 0x10) ? 0 : 0xf8));
            fill_on_surface(surface, bar_x, (int16_t)(y + 5), 5, 6, 0);
            fill_on_surface(surface, (int16_t)(bar_x + 2), (int16_t)(y + 6), 1, 4, cross);
            fill_on_surface(surface, (int16_t)(bar_x + 1), (int16_t)(y + 7), 3, 1, cross);
        }
        if (data_byte(DEBUG_FLAGS) & DEBUG_SHOW_VILLAGE_ALARM) {
            FarPointer tiny = data_far_pointer(TINY_FONT);
            call_far_function(crt_itoa, 3,
                              data_word((uint16_t)(VILLAGES + VILLAGE_ALARM +
                                                   (village * 9 + data_word(VIEWING_NATION)) * 2)),
                              local_address(TEXT), 10);
            AX = 0;
            int16_t text_width = (int16_t)(call_far_function_popping(font_text_width, 4, local_address(TEXT), SS, tiny.offset,
                                                                     tiny.segment) - 1);
            fill_on_surface(surface, (int16_t)(x + 2), (int16_t)(y + 9), (int16_t)(text_width + 2),
                            (int16_t)(far_byte(tiny, 0) + 1), 0);
            AX = 0xffff;
            DX = BX = 0x0f;
            call_far_function_popping(font_set_colors, 1, 0x0f);
            AX = U16(x + 3);
            DX = U16(y + 10);
            BX = surface;
            call_far_function_popping(font_draw_text, 5, 0, local_address(TEXT), SS, tiny.offset, tiny.segment);
        }
    }
    if (scale <= 25)
        fill_on_surface(surface, x, y, tile, tile, data_byte((uint16_t)(NATION_COLORS + 4 + tribe)));
    SI = POP();
    DI = POP();
    frame_leave();
}

void village_draw_plain(void)
{
    village_draw_body();
    RET_FAR(10);
}

/* A colony (AX) at (x, y) on the surface (by value): its stockade's sprite (another nation's as
 * the viewing nation last saw it), the owner's flag (after independence the player's the rebels',
 * the Tories' the player's); at full scale its population (another nation's as last seen; white,
 * green with a rebel majority, blue when unanimous) and its name below, each when asked; at 25 or
 * less the tile in the owner's colour. */
void colony_draw_body(void) /* void (int colony in AX, int x in DX, int y in BX, int named, int numbered,
                               int scale, Surface) */
{
    enum { TEXT = 0x24 };
    uint16_t colony = AX;
    int16_t x = (int16_t)DX, y = (int16_t)BX;
    frame_enter(0x26);
    PUSH(BX);
    PUSH(DX);
    PUSH(AX);
    PUSH(DI);
    PUSH(SI);
    int16_t scale = frame_int(2);
    uint16_t surface = (uint16_t)(BP + 0xc);    /* the surface record (arguments 3 to 6) */
    uint16_t record = (uint16_t)(COLONIES + colony * COLONY_SIZE);
    uint16_t owner = data_byte((uint16_t)(record + COLONY_NATION));
    int16_t population = (int8_t)data_byte((uint16_t)(record + COLONY_POPULATION));
    uint16_t stockade = 0;
    if (call_far_function(colony_has_building, 2, colony, STOCKADE))
        stockade = 1;
    if (call_far_function(colony_has_building, 2, colony, FORT))
        stockade++;
    if (call_far_function(colony_has_building, 2, colony, FORTRESS))
        stockade++;
    uint16_t viewer = data_word(VIEWING_NATION);
    if (owner != viewer && !data_word(REVEAL_MAP)) {
        uint16_t seen = (uint16_t)(record + viewer);
        stockade = data_byte((uint16_t)(seen + COLONY_STOCKADE_SEEN));
        population = data_byte((uint16_t)(seen + COLONY_POPULATION_SEEN));
        if (!population) {
            population = 1;
            set_data_byte((uint16_t)(seen + COLONY_POPULATION_SEEN), 1);
        }
    }
    uint16_t sprite = (uint8_t)(stockade - 1) & 3;
    int16_t tile = 16;
    if (scale < 100) {
        x = (int16_t)(x - shift_right(2, data_byte(VIEW_ZOOM)));
        tile = (int16_t)data_word(VIEW_TILE_PIXELS_COPY);
    }
    int16_t centre = (int16_t)((tile >> 1) + x), bottom = (int16_t)(tile + y - 1);
    int16_t flag_x = (int16_t)(x + 3), flag_y = (int16_t)(y + 2);
    if (scale == 100) {
        flag_x = (int16_t)(x + 6);
        flag_y = (int16_t)(y + 4);
    }
    draw_scaled((uint16_t)(sprite + COLONY_SPRITE), centre, surface, scale, bottom);
    int independence = data_byte(HEADER_FLAGS) & HEADER_FLAG_INDEPENDENCE;
    uint16_t flag_nation = owner;
    if (independence && data_word(TORY_NATION) == owner)
        flag_nation = data_word(PLAYER_NATION);
    uint16_t flag = (uint16_t)(flag_nation + COLONY_FLAG_SPRITE);
    if (independence && data_word(PLAYER_NATION) == owner)
        flag = REBEL_FLAG_SPRITE;
    draw_scaled(flag, flag_x, surface, scale, flag_y);
    if (scale == 100) {
        uint8_t colour = 0x0f, colony_flags = data_byte((uint16_t)(record + COLONY_FLAGS));
        if (colony_flags & COLONY_FLAG_REBEL_MAJORITY) {
            colour = 0x0a;
            if (colony_flags & COLONY_FLAG_REBELS_UNANIMOUS)
                colour = 0x0b;
        }
        AX = 0xffff;
        DX = BX = colour;
        call_far_function_popping(font_set_colors, 1, colour);
        if (frame_arg(1)) {
            FarPointer tiny = data_far_pointer(TINY_FONT);
            call_far_function(crt_itoa, 3, U16(population), local_address(TEXT), 10);
            AX = U16(x + 7);
            DX = U16(y + 7);
            BX = surface;
            call_far_function_popping(font_draw_text, 5, 0, local_address(TEXT), SS, tiny.offset, tiny.segment);
        }
        if (frame_arg(0)) {
            FarPointer large = data_far_pointer(LARGE_FONT);
            AX = 0xffff;
            DX = 0x0f;
            BX = 0;
            call_far_function_popping(font_set_colors, 1, 0);
            AX = U16(x + 2);
            DX = U16(y + 16);
            BX = surface;
            call_far_function_popping(font_draw_text, 5, 0, (uint16_t)(record + COLONY_NAME), DS, large.offset,
                                      large.segment);
        }
    }
    if (scale <= 25)
        fill_on_surface(surface, x, y, (int16_t)data_word(VIEW_TILE_PIXELS_COPY), (int16_t)data_word(VIEW_TILE_PIXELS),
                        data_byte((uint16_t)(NATION_COLORS + owner)));
    SI = POP();
    DI = POP();
    frame_leave();
}

void colony_draw_plain(void)
{
    colony_draw_body();
    RET_FAR(14);
}
