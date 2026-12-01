/* The menu bar (overlay 10): a form is the bar, its items the pull-down menus named on it, and
 * their options the entries of each menu. The form, its items, options and their texts are in
 * one block (form_create): the form's record, then an arena the rest is taken from. A '~' in a
 * text marks its hotkey (the letter after it; "~F~1" style marks a function key). */
#include "game.h"
#include "lift.h"

/* The form's record. */
enum {
    FORM_RESULT = 0x00,         /* word: the option chosen (form_check_option_hotkey), else 0 */
    FORM_ITEM_COUNT = 0x02,     /* word */
    FORM_TOP = 0x04,            /* word: the bar's y */
    FORM_LEFT_MARGIN = 0x06,    /* word: before the first item (12) */
    FORM_08 = 0x08,             /* word: 3 */
    FORM_ITEM_PADDING = 0x0a,   /* word: on either side of an item's text (1) */
    FORM_OPTION_PADDING = 0x0c, /* word: on either side of an option's text (4) */
    FORM_BAR_COLOR = 0x0e,      /* words: MENU_COLORS copied */
    FORM_COLORS = 0x10,
    FORM_MENU_COLOR = 0x12,     /* words: a menu's background (2), the highlighted option's (2) */
    FORM_MENU_FRAME_COLOR = 0x1e,   /* word */
    FORM_ITEM_STYLE = 0x20,     /* the items' text style (TextStyle below) */
    FORM_OPTION_STYLE = 0x2c,   /* the options' */
    FORM_FIRST_ITEM = 0x38,     /* far pointer */
    FORM_ARENA = 0x3c,          /* an arena record (memory.c) */
    FORM_SIZE = 0x4e,           /* the arena's space follows */
    FORM_ARENA_ID = 0x28,
};

/* A text style: 4 colour words, then the font. */
enum { STYLE_FONT = 0x08 };

/* An item: a menu on the bar. */
enum {
    ITEM_OPTION_COUNT = 0x00,   /* word */
    ITEM_X = 0x02,              /* words: its place on the bar */
    ITEM_WIDTH = 0x04,
    ITEM_MENU_WIDTH = 0x06,     /* word: its menu's (the widest option, at least 10) */
    ITEM_HOTKEY = 0x08,         /* word */
    ITEM_ID = 0x0a,             /* word */
    ITEM_FLAGS = 0x0c,          /* byte: ITEM_HIDDEN */
    ITEM_TEXT = 0x0e,           /* far pointer */
    ITEM_FORM = 0x12,           /* far pointer */
    ITEM_NEXT = 0x16,           /* far pointers */
    ITEM_PREVIOUS = 0x1a,
    ITEM_FIRST_OPTION = 0x1e,
    ITEM_SIZE = 0x22,
    ITEM_HIDDEN = 0x01,
};

/* An option: an entry of a menu. */
enum {
    OPTION_FLAGS = 0x00,        /* byte: OPTION_DISABLED, OPTION_HIDDEN */
    OPTION_HOTKEY = 0x02,       /* word */
    OPTION_ID = 0x04,           /* word */
    OPTION_TEXT = 0x06,         /* far pointer */
    OPTION_NEXT = 0x0e,         /* far pointers */
    OPTION_PREVIOUS = 0x12,
    OPTION_SIZE = 0x16,
    OPTION_DISABLED = 0x01,     /* (an empty text: a separator) */
    OPTION_HIDDEN = 0x02,
};

enum {
    MENU_COLORS_SHEET_NAME = 0x14bc,    /* "MENUCOLR" */
    MENU_COLOR_COUNT = 7,
    KEY_F1 = 0x13b,                     /* key_read's codes */
    KEY_SHIFT_F1 = 0x154,
    KEY_CTRL_F1 = 0x15e,
    SCREEN_WIDTH = 320,
};

/* The colours of MENU_COLORS: a word each. */
enum {
    MENU_BAR_COLOR = MENU_COLORS + 0x00, MENU_BAR_COLOR_2 = MENU_COLORS + 0x02,
    MENU_COLOR_04 = MENU_COLORS + 0x04, MENU_COLOR_06 = MENU_COLORS + 0x06, MENU_COLOR_08 = MENU_COLORS + 0x08,
    MENU_COLOR_0A = MENU_COLORS + 0x0a, MENU_COLOR_0C = MENU_COLORS + 0x0c, MENU_COLOR_0E = MENU_COLORS + 0x0e,
    MENU_COLOR_10 = MENU_COLORS + 0x10, MENU_COLOR_12 = MENU_COLORS + 0x12, MENU_COLOR_14 = MENU_COLORS + 0x14,
    MENU_COLOR_16 = MENU_COLORS + 0x16, MENU_COLOR_18 = MENU_COLORS + 0x18, MENU_COLOR_1A = MENU_COLORS + 0x1a,
    MENU_COLOR_1C = MENU_COLORS + 0x1c,
};

static FarPointer far_argument(int n) { return arg_far_pointer(n); }
/* The arguments of a far function whose SP was `entry` at its start. */
static uint16_t arg_far_at(uint16_t entry, int n) { return RW(SS, (uint16_t)(entry + 4 + 2 * n)); }
static void set_arg_far_at(uint16_t entry, int n, uint16_t v) { WW(SS, (uint16_t)(entry + 4 + 2 * n), v); }

/* The font's height (its first byte), 6 counted as 5. */
static uint16_t font_height(FarPointer font)
{
    uint16_t height = far_byte(font, 0);
    return height == 6 ? 5 : height;
}

LIFTED_NEAR(form_font_height) /* int (Font far *font) */
{
    AX = font_height(far_pointer(arg_near(1), arg_near(0)));
}

static void text_style_init(FarPointer style, FarPointer font, uint16_t color0, uint16_t color1, uint16_t color2,
                            uint16_t color3)
{
    set_far_word(style, 0, color0);
    set_far_word(style, 2, color1);
    set_far_word(style, 4, color2);
    set_far_word(style, 6, color3);
    set_far_pointer_at(style, STYLE_FONT, font);
}

LIFTED_FAR(form_text_style_init) /* Font far *(TextStyle far *style, Font far *font, int colours[4]) */
{
    FarPointer font = far_argument(2);
    text_style_init(far_argument(0), font, arg_far(4), arg_far(5), arg_far(6), arg_far(7));
    return_far(font);
}

/* A rectangle filled with a colour, or with the status line's background pattern when there is
 * one and the colour is 7. */
LIFTED_NEAR_POPPING(form_fill_rectangle, 0x18) /* int (int x in AX, int y in DX, int width in BX, ...,
                                                  char colour (3), int origin_y (5), int origin_x (6),
                                                  int height (7), Surface (8)) */
{
    uint16_t x = AX, y = DX, width = BX;
    uint16_t background = data_word(STATUS_BACKGROUND);
    if (background && (uint8_t)arg_near(3) == 7) {
        call_far_function(surface_blit_tiled, 14, arg_near(8), arg_near(9), arg_near(10), arg_near(11),
                          data_word(background), data_word((uint16_t)(background + 2)),
                          data_word((uint16_t)(background + 4)), data_word((uint16_t)(background + 6)), x, y, width,
                          arg_near(7), arg_near(6), arg_near(5));
        return;
    }
    AX = x;
    call_far_function_popping(fill_rectangle, 6, (uint16_t)((x & 0xff00) | (uint8_t)arg_near(3)), arg_near(7),
                              arg_near(8), arg_near(9), arg_near(10), arg_near(11));
}

/* The text's width in the style's font, its '~' left out. */
static uint16_t text_width(FarPointer style, FarPointer text)
{
    uint16_t entry = SP;
    SP = (uint16_t)(SP - 0x56);
    uint16_t buffer = (uint16_t)(entry - 0x52);
    far_string_copy(far_pointer(SS, buffer), text);
    for (uint16_t i = 0; RB(SS, (uint16_t)(buffer + i)); i++)
        if (RB(SS, (uint16_t)(buffer + i)) == '~') {
            far_string_copy(far_pointer(SS, (uint16_t)(buffer + i)), far_pointer(SS, (uint16_t)(buffer + i + 1)));
            break;
        }
    FarPointer font = far_pointer_at(style, STYLE_FONT);
    AX = far_word(style, 0);
    uint16_t width = call_far_function_popping(font_text_width, 4, buffer, SS, font.offset, font.segment);
    SP = entry;
    return width;
}

LIFTED_FAR(form_text_width) /* int (TextStyle far *style, char far *text) */
{
    text_width(far_argument(0), far_argument(2));
}

/* The style's colour (a word of it) as the font's text and shadow colour. */
static void set_font_color(FarPointer style, uint16_t index)
{
    uint16_t color = far_word(style, index);
    AX = 0xffff;
    DX = color;
    BX = color;
    call_far_function_popping(font_set_colors, 1, color);
}

/* The text drawn on the screen surface at x, y: as it is in the style's third colour (`plain`), or
 * in its first with the letter after '~' in its second. The x after it (also left in the x
 * argument, as the original does). */
LIFTED_FAR(form_draw_text) /* int (TextStyle far *style, char far *text, int x, int y, int plain) */
{
    enum { ARG_X = 4, ARG_Y = 5, STYLE_NORMAL = 2, STYLE_HOTKEY = 6, STYLE_PLAIN = 4 };
    FarPointer style = far_argument(0), text = far_argument(2);
    FarPointer font = far_pointer_at(style, STYLE_FONT);
    uint16_t entry = SP;
    if (arg_far(6)) {
        set_font_color(style, STYLE_PLAIN);
        AX = arg_far(ARG_X);
        DX = arg_far(ARG_Y);
        BX = SCREEN_SURFACE;
        uint16_t x = call_far_function_popping(font_draw_text, 5, far_word(style, 0), text.offset, text.segment,
                                               font.offset, font.segment);
        set_arg_far(ARG_X, (uint16_t)(x + far_word(style, 0)));
        AX = arg_far(ARG_X);
        return;
    }
    uint16_t character = (uint16_t)(entry - 8);     /* a one-letter string where the original has it */
    SP = (uint16_t)(entry - 0x14);
    WB(SS, (uint16_t)(character + 1), 0);
    set_font_color(style, STYLE_NORMAL);
    if (far_byte(text, 0)) {
        do {
            int hotkey = far_byte(text, 0) == '~';
            if (hotkey) {
                set_font_color(style, STYLE_HOTKEY);
                text = far_pointer_add(text, 1);
            }
            WB(SS, character, far_byte(text, 0));
            AX = arg_far_at(entry, ARG_X);
            DX = arg_far_at(entry, ARG_Y);
            BX = SCREEN_SURFACE;
            uint16_t x = call_far_function_popping(font_draw_text, 5, far_word(style, 0), character, SS, font.offset,
                                                   font.segment);
            set_arg_far_at(entry, ARG_X, (uint16_t)(x + far_word(style, 0)));
            if (hotkey)
                set_font_color(style, STYLE_NORMAL);
            text = far_pointer_add(text, 1);
        } while (far_byte(text, 0));
    }
    SP = entry;
    AX = arg_far(ARG_X);
}

/* Where an item's menu goes: its box (x, y, width, height) below the bar, moved left and up to
 * stay on the screen, and where its first option is (inner x, y). Reported if it does not fit. */
LIFTED_FAR(form_item_dropdown_rectangle) /* int (MenuItem far *item, int *x, int *y, int *width, int *height,
                                            int *inner_x, int *inner_y) */
{
    FarPointer item = far_argument(0);
    uint16_t x_at = arg_far(2), y_at = arg_far(3);
    FarPointer form = far_pointer_at(item, ITEM_FORM);
    set_data_word(x_at, far_word(item, ITEM_X));
    set_data_word(y_at, (uint16_t)(font_height(far_pointer_at(form, FORM_ITEM_STYLE + STYLE_FONT)) +
                                   far_word(form, FORM_TOP) + 3));
    uint16_t shown = 0;
    for (FarPointer option = far_pointer_at(item, ITEM_FIRST_OPTION); !far_pointer_is_null(option);
         option = far_pointer_at(option, OPTION_NEXT))
        if (!(far_byte(option, OPTION_FLAGS) & OPTION_HIDDEN))
            shown++;
    uint16_t width = (uint16_t)(far_word(item, ITEM_MENU_WIDTH) + 2);
    set_data_word(arg_far(4), width);
    int16_t right = (int16_t)(width + data_word(x_at) - 1);
    uint16_t spacing = far_word(form, FORM_08);
    uint16_t height = (uint16_t)((uint16_t)((font_height(far_pointer_at(form, FORM_OPTION_STYLE + STYLE_FONT)) +
                                             spacing) * shown) + spacing + 2);
    set_data_word(arg_far(5), height);
    int16_t bottom = (int16_t)(height + data_word(y_at) - 1);
    /* (on the resizable screen's real size) */
    int16_t screen_width = (int16_t)wide_screen_width(), screen_height = (int16_t)wide_screen_height();
    if (right >= screen_width - 2)
        set_data_word(x_at, (uint16_t)(data_word(x_at) + (screen_width - 3 - right)));
    if (bottom >= screen_height - 2)
        set_data_word(y_at, (uint16_t)(data_word(y_at) + (screen_height - 1 - bottom)));
    set_data_word(arg_far(6), (uint16_t)(data_word(x_at) + 1));
    AX = (uint16_t)(spacing + data_word(y_at) + 1);
    set_data_word(arg_far(7), AX);
    int16_t x = (int16_t)data_word(x_at), y = (int16_t)data_word(y_at);
    if (x < 0 || y < 0) {
        AX = 0xffb0;
        DX = 2;
        BX = 0x28;
        call_far_function_popping(error_report, 4, (uint16_t)y, (uint16_t)(y >> 15), (uint16_t)x, (uint16_t)(x >> 15));
    }
}

/* The key that chooses the text: the letter after its last '~' (upper case), or a function key when
 * the first '~' marks an F and the last a digit ("~F~1" F1, "~F1~0" F10; a '0' 2 and 4 after the
 * first: Shift, Ctrl), 0 without a '~'. */
static uint16_t text_hotkey(FarPointer text)
{
    FarPointer last = far_pointer(0, 0), first = far_pointer(0, 0);
    for (uint16_t i = 0;; i++) {
        uint8_t c = far_byte(text, i);
        if (c == '~') {
            if (far_pointer_is_null(first))
                first = far_pointer_add(text, i);
            last = far_pointer_add(text, i);
        }
        if (!c)
            break;
    }
    uint8_t after_last = far_byte(last, 1);
    if ((first.offset != last.offset || first.segment != last.segment) && far_byte(first, 1) == 'F' &&
        (data_byte((uint16_t)(CTYPE_CLASSES + after_last)) & CTYPE_NUMERAL)) {
        uint16_t key = KEY_F1;
        if (far_byte(first, 3) == '0') {
            key = KEY_SHIFT_F1;
            if (far_byte(first, 5) == '0')
                key = KEY_CTRL_F1;
        }
        if (RB(last.segment, (uint16_t)(last.offset - 1)) == '1')
            return (uint16_t)(key + 9);
        return (uint16_t)(key + after_last - '1');
    }
    if (far_pointer_is_null(last))
        return 0;
    if (data_byte((uint16_t)(CTYPE_CLASSES + after_last)) & CTYPE_LOWER)
        return (uint16_t)(after_last - 0x20);
    return after_last;
}

LIFTED_FAR(form_text_hotkey) /* int (char far *text) */
{
    AX = text_hotkey(far_argument(0));
}

/* A new form (the bar) with room for `size` bytes of items, options and texts. */
LIFTED_FAR(form_create) /* Form far *(int size, Font far *font) */
{
    int16_t size = (int16_t)arg_far(0);
    FarPointer font = far_argument(1);
    int32_t block_size = (int16_t)(size + FORM_SIZE);     /* (a 16-bit sum) */
    AX = (uint16_t)block_size;
    DX = (uint16_t)((uint32_t)block_size >> 16);
    call_far_function(memory_allocate, 0);
    FarPointer form = far_pointer_result();
    if (far_pointer_is_null(form)) {
        return_far(form);
        return;
    }
    AX = FORM_ARENA_ID;
    call_far_function_popping(arena_init, 6, (uint16_t)size, (uint16_t)((int32_t)size >> 16),
                              (uint16_t)(form.offset + FORM_SIZE), form.segment,
                              (uint16_t)(form.offset + FORM_ARENA), form.segment);
    set_far_pointer_at(form, FORM_FIRST_ITEM, far_pointer(0, 0));
    set_far_word(form, FORM_ITEM_COUNT, 0);
    set_far_word(form, FORM_LEFT_MARGIN, 0xc);
    set_far_word(form, FORM_08, 3);
    set_far_word(form, FORM_OPTION_PADDING, 4);
    set_far_word(form, FORM_TOP, 1);
    set_far_word(form, FORM_ITEM_PADDING, 1);
    set_far_word(form, FORM_BAR_COLOR, data_word(MENU_BAR_COLOR));
    set_far_word(form, 0x10, data_word(MENU_BAR_COLOR_2));
    text_style_init(far_pointer_add(form, FORM_ITEM_STYLE), font, 0, data_word(MENU_COLOR_18),
                    data_word(MENU_COLOR_1A), data_word(MENU_COLOR_1C));
    set_far_word(form, 0x1a, data_word(MENU_COLOR_0C));
    set_far_word(form, 0x1c, data_word(MENU_COLOR_0E));
    set_far_word(form, FORM_MENU_COLOR, data_word(MENU_COLOR_04));
    set_far_word(form, FORM_MENU_COLOR + 2, data_word(MENU_COLOR_06));
    set_far_word(form, FORM_MENU_COLOR + 4, data_word(MENU_COLOR_08));
    set_far_word(form, FORM_MENU_COLOR + 6, data_word(MENU_COLOR_0A));
    set_far_word(form, FORM_MENU_FRAME_COLOR, data_word(MENU_COLOR_10));
    text_style_init(far_pointer_add(form, FORM_OPTION_STYLE), font, 0, data_word(MENU_COLOR_12),
                    data_word(MENU_COLOR_14), data_word(MENU_COLOR_16));
    return_far(form);
}

static FarPointer find_item(FarPointer form, uint16_t id)
{
    for (FarPointer item = far_pointer_at(form, FORM_FIRST_ITEM); !far_pointer_is_null(item);
         item = far_pointer_at(item, ITEM_NEXT))
        if (far_word(item, ITEM_ID) == id)
            return item;
    return far_pointer(0, 0);
}

LIFTED_FAR(form_find_item) /* MenuItem far *(Form far *form, int id) */
{
    return_far(find_item(far_argument(0), arg_far(2)));
}

static FarPointer find_option(FarPointer form, uint16_t id)
{
    for (FarPointer item = far_pointer_at(form, FORM_FIRST_ITEM); !far_pointer_is_null(item);
         item = far_pointer_at(item, ITEM_NEXT))
        for (FarPointer option = far_pointer_at(item, ITEM_FIRST_OPTION); !far_pointer_is_null(option);
             option = far_pointer_at(option, OPTION_NEXT))
            if (far_word(option, OPTION_ID) == id)
                return option;
    return far_pointer(0, 0);
}

LIFTED_FAR(form_find_option) /* MenuOption far *(Form far *form, int id) */
{
    return_far(find_option(far_argument(0), arg_far(2)));
}

static void set_flag(FarPointer at, uint8_t flag, int on)
{
    set_far_byte(at, 0, on ? (uint8_t)(far_byte(at, 0) | flag) : (uint8_t)(far_byte(at, 0) & ~flag));
}

/* The resizable screen: the menu bar goes across the whole width, and an item at the right edge of
 * its first 320 pixels (COLONIZOPEDIA) would stand alone in the middle of it: it follows the items
 * shown before it instead, as they follow each other (placed again when one is hidden or shown). */
enum { FOLLOWING_MAX = 4 };
static struct {
    FarPointer form, item;
    uint16_t id;
} Following[FOLLOWING_MAX];

static int same_pointer(FarPointer a, FarPointer b) { return a.offset == b.offset && a.segment == b.segment; }

static void place_following_items(FarPointer form)
{
    for (int i = 0; i < FOLLOWING_MAX; i++) {
        FarPointer item = Following[i].item;
        if (far_pointer_is_null(item) || !same_pointer(Following[i].form, form) ||
            !same_pointer(far_pointer_at(item, ITEM_FORM), form) || far_word(item, ITEM_ID) != Following[i].id)
            continue;
        uint16_t x = 0;
        for (FarPointer before = far_pointer_at(form, FORM_FIRST_ITEM);
             !far_pointer_is_null(before) && !same_pointer(before, item); before = far_pointer_at(before, ITEM_NEXT))
            if (!(far_byte(before, ITEM_FLAGS) & ITEM_HIDDEN))
                x = (uint16_t)(far_word(before, ITEM_X) + far_word(before, ITEM_WIDTH));
        set_far_word(item, ITEM_X, (uint16_t)(x + far_word(form, FORM_LEFT_MARGIN)));
    }
}

static void follow_shown_items(FarPointer form, FarPointer item)
{
    if (!wide_enabled())
        return;
    int free_slot = 0;
    for (int i = 0; i < FOLLOWING_MAX; i++)
        if (same_pointer(Following[i].item, item) || far_pointer_is_null(Following[i].item)) {
            free_slot = i;
            break;
        }
    Following[free_slot].form = form;
    Following[free_slot].item = item;
    Following[free_slot].id = far_word(item, ITEM_ID);
    place_following_items(form);
}

/* (These leave the item or option found in DX:AX.) */
LIFTED_FAR(form_item_set_hidden) /* void (Form far *form, int id, int hidden) */
{
    FarPointer item = find_item(far_argument(0), arg_far(2));
    if (!far_pointer_is_null(item))
        set_flag(far_pointer_add(item, ITEM_FLAGS), ITEM_HIDDEN, arg_far(3));
    if (wide_enabled())
        place_following_items(far_argument(0));
    AX = item.offset;
    DX = item.segment;
}

/* (An option not found: the byte at 0000:0000 is changed, as in the original.) */
LIFTED_FAR(form_option_set_disabled) /* void (Form far *form, int id, int disabled) */
{
    FarPointer option = find_option(far_argument(0), arg_far(2));
    set_flag(option, OPTION_DISABLED, arg_far(3));
    AX = option.offset;
    DX = option.segment;
}

LIFTED_FAR(form_option_set_hidden) /* void (Form far *form, int id, int hidden) */
{
    FarPointer option = find_option(far_argument(0), arg_far(2));
    set_flag(option, OPTION_HIDDEN, arg_far(3));
    AX = option.offset;
    DX = option.segment;
}

static void clear_option_flag(FarPointer form, uint8_t flag)
{
    for (FarPointer item = far_pointer_at(form, FORM_FIRST_ITEM); !far_pointer_is_null(item);
         item = far_pointer_at(item, ITEM_NEXT))
        for (FarPointer option = far_pointer_at(item, ITEM_FIRST_OPTION); !far_pointer_is_null(option);
             option = far_pointer_at(option, OPTION_NEXT))
            set_flag(option, flag, 0);
    AX = 0;
}

LIFTED_FAR(form_enable_all_options) /* void (Form far *form) */
{
    clear_option_flag(far_argument(0), OPTION_DISABLED);
}

LIFTED_FAR(form_show_all_options) /* void (Form far *form) */
{
    clear_option_flag(far_argument(0), OPTION_HIDDEN);
}

/* A copy of the text in the form's arena. */
static FarPointer copy_text(FarPointer form, FarPointer text)
{
    AX = (uint16_t)(far_string_length(text) + 1);
    DX = 0;
    call_far_function_popping(arena_allocate, 2, (uint16_t)(form.offset + FORM_ARENA), form.segment);
    FarPointer copy = far_pointer_result();
    far_string_copy(copy, text);
    return copy;
}

static FarPointer arena_piece(FarPointer form, uint16_t size)
{
    AX = size;
    DX = 0;
    call_far_function_popping(arena_allocate, 2, (uint16_t)(form.offset + FORM_ARENA), form.segment);
    return far_pointer_result();
}

/* A menu added to the bar, after the others (at the right edge when `right`). */
LIFTED_FAR(form_add_item) /* MenuItem far *(Form far *form, char far *text, int id, int right) */
{
    FarPointer form = far_argument(0), text = far_argument(2);
    uint16_t id = arg_far(4), right = arg_far(5);
    uint16_t x = 0;
    FarPointer last = far_pointer(0, 0);
    for (FarPointer item = far_pointer_at(form, FORM_FIRST_ITEM); !far_pointer_is_null(item);
         item = far_pointer_at(item, ITEM_NEXT)) {
        x = (uint16_t)(far_word(item, ITEM_X) + far_word(item, ITEM_WIDTH));
        last = item;
    }
    x = (uint16_t)(x + far_word(form, FORM_LEFT_MARGIN));
    FarPointer item = arena_piece(form, ITEM_SIZE);
    if (!far_pointer_is_null(last))
        set_far_pointer_at(last, ITEM_NEXT, item);
    else
        set_far_pointer_at(form, FORM_FIRST_ITEM, item);
    set_far_pointer_at(item, ITEM_PREVIOUS, last);
    set_far_pointer_at(item, ITEM_NEXT, far_pointer(0, 0));
    set_far_pointer_at(item, ITEM_FIRST_OPTION, far_pointer(0, 0));
    set_far_word(item, ITEM_OPTION_COUNT, 0);
    set_far_pointer_at(item, ITEM_TEXT, copy_text(form, text));
    set_far_word(item, ITEM_HOTKEY, text_hotkey(text));
    set_far_word(item, ITEM_MENU_WIDTH, 0xa);
    set_far_word(item, ITEM_X, x);
    uint16_t width = (uint16_t)(text_width(far_pointer_add(form, FORM_ITEM_STYLE), text) +
                                2 * far_word(form, FORM_ITEM_PADDING));
    set_far_word(item, ITEM_WIDTH, width);
    if (right)
        set_far_word(item, ITEM_X, (uint16_t)(SCREEN_WIDTH - width - far_word(form, FORM_LEFT_MARGIN)));
    set_far_pointer_at(item, ITEM_FORM, form);
    set_far_word(item, ITEM_ID, id);
    set_far_word(item, ITEM_FLAGS, 0);
    set_far_word(form, FORM_ITEM_COUNT, (uint16_t)(far_word(form, FORM_ITEM_COUNT) + 1));
    if (right)
        follow_shown_items(form, item);
    return_far(item);
}

/* An option added at the end of a menu (the item `item_id`); none (0) if there is no such menu.
 * An empty text is a separator, disabled. */
LIFTED_FAR(form_add_option) /* MenuOption far *(Form far *form, int item_id, char far *text, int id) */
{
    FarPointer form = far_argument(0), text = far_argument(3);
    uint16_t id = arg_far(5);
    FarPointer item = find_item(form, arg_far(2));
    if (far_pointer_is_null(item)) {
        return_far(item);
        return;
    }
    FarPointer last = far_pointer(0, 0);
    for (FarPointer option = far_pointer_at(item, ITEM_FIRST_OPTION); !far_pointer_is_null(option);
         option = far_pointer_at(option, OPTION_NEXT))
        last = option;
    FarPointer option = arena_piece(form, OPTION_SIZE);
    if (!far_pointer_is_null(last))
        set_far_pointer_at(last, OPTION_NEXT, option);
    else
        set_far_pointer_at(item, ITEM_FIRST_OPTION, option);
    set_far_pointer_at(option, OPTION_PREVIOUS, last);
    set_far_pointer_at(option, OPTION_NEXT, far_pointer(0, 0));
    set_far_word(option, OPTION_FLAGS, 0);
    set_far_pointer_at(option, OPTION_TEXT, copy_text(form, text));
    if (!far_byte(text, 0))
        set_flag(option, OPTION_DISABLED, 1);
    set_far_word(option, OPTION_ID, id);
    set_far_word(option, OPTION_HOTKEY, text_hotkey(text));
    int16_t width = (int16_t)(text_width(far_pointer_add(form, FORM_OPTION_STYLE), text) +
                              2 * far_word(form, FORM_OPTION_PADDING));
    if (width < (int16_t)far_word(item, ITEM_MENU_WIDTH))
        width = (int16_t)far_word(item, ITEM_MENU_WIDTH);
    set_far_word(item, ITEM_MENU_WIDTH, (uint16_t)width);
    set_far_word(item, ITEM_OPTION_COUNT, (uint16_t)(far_word(item, ITEM_OPTION_COUNT) + 1));
    return_far(option);
}

/* An item's menu drawn and shown: its frame and background, its shown options (the highlighted
 * one on its own background, a separator as a line, a disabled one plain). */
LIFTED_FAR(form_item_draw_dropdown) /* void (MenuItem far *item, MenuOption far *highlighted) */
{
    FarPointer item = far_argument(0), highlighted = far_argument(2);
    FarPointer form = far_pointer_at(item, ITEM_FORM);
    uint16_t entry = SP;
    uint16_t frame = (uint16_t)(entry - 2);     /* the original's BP: the rectangle is there */
    uint16_t x_at = (uint16_t)(frame - 0x1c), y_at = (uint16_t)(frame - 0x1a), width_at = (uint16_t)(frame - 0x1e);
    uint16_t height_at = (uint16_t)(frame - 0x22), inner_x_at = (uint16_t)(frame - 0x20);
    uint16_t inner_y_at = (uint16_t)(frame - 0x24);
    SP = (uint16_t)(frame - 0x24 - 4);
    call_far_function(form_item_dropdown_rectangle, 8, item.offset, item.segment, x_at, y_at, width_at, height_at,
                      inner_x_at, inner_y_at);
    uint16_t x = RW(SS, x_at), y = RW(SS, y_at), width = RW(SS, width_at), height = RW(SS, height_at);
    uint16_t s[4];
    for (int i = 0; i < 4; i++)
        s[i] = data_word((uint16_t)(SCREEN_SURFACE + 2 * i));
    AX = x;
    DX = y;
    BX = (uint16_t)(x + width - 1);
    call_far_function_popping(draw_rectangle_outline, 6, far_byte(form, FORM_MENU_FRAME_COLOR),
                              (uint16_t)(y + height - 1), s[0], s[1], s[2], s[3]);
    uint16_t inner_x = (uint16_t)(x + 1), inner_y = (uint16_t)(y + 1);
    WW(SS, inner_x_at, inner_x);
    WW(SS, inner_y_at, inner_y);
    AX = inner_x;
    DX = inner_y;
    BX = (uint16_t)(width - 2);
    call_near_function_popping(form_fill_rectangle, 12, 0, 0, far_byte(form, FORM_MENU_COLOR + 2),
                               far_byte(form, FORM_MENU_COLOR), width, y, x, (uint16_t)(height - 2), s[0], s[1], s[2],
                               s[3]);
    uint16_t text_x = (uint16_t)(inner_x + far_word(form, FORM_OPTION_PADDING));
    uint16_t text_y = (uint16_t)(inner_y + far_word(form, FORM_08));
    FarPointer option_font = far_pointer_at(form, FORM_OPTION_STYLE + STYLE_FONT);
    for (FarPointer option = far_pointer_at(item, ITEM_FIRST_OPTION); !far_pointer_is_null(option);
         option = far_pointer_at(option, OPTION_NEXT)) {
        if (far_byte(option, OPTION_FLAGS) & OPTION_HIDDEN)
            continue;
        if (option.offset == highlighted.offset && option.segment == highlighted.segment) {
            AX = (uint16_t)(inner_x + 1);
            DX = (uint16_t)(text_y - 1);
            BX = (uint16_t)(far_word(item, ITEM_MENU_WIDTH) - 2);
            call_near_function_popping(form_fill_rectangle, 12, 0, 0, far_byte(form, FORM_MENU_COLOR + 6),
                                       far_byte(form, FORM_MENU_COLOR + 4), width, y, x,
                                       (uint16_t)(font_height(option_font) + 2), s[0], s[1], s[2], s[3]);
        }
        FarPointer text = far_pointer_at(option, OPTION_TEXT);
        if (!far_byte(text, 0)) {
            AX = inner_x;
            DX = (uint16_t)((font_height(option_font) >> 1) + text_y);
            BX = (uint16_t)(width - 2);
            call_far_function_popping(fill_rectangle, 6, far_byte(form, FORM_OPTION_STYLE + 2), 1, s[0], s[1], s[2],
                                      s[3]);
        } else {
            call_far_function(form_draw_text, 7, (uint16_t)(form.offset + FORM_OPTION_STYLE), form.segment, text.offset,
                              text.segment, text_x, text_y, far_byte(option, OPTION_FLAGS) & OPTION_DISABLED);
        }
        text_y = (uint16_t)(text_y + font_height(option_font) + far_word(form, FORM_08));
    }
    AX = x;
    DX = y;
    BX = x;
    call_far_function_popping(screen_show_rectangle, 3, height, width, y);
    SP = entry;
}

/* A click on the bar (the mouse pressed on it): 1 if on a menu, which is pulled down when AX is
 * set. Not checked: the menu pulled down waits for the player (the check holds the clock). */
LIFTED_FAR_UNCHECKED_POPPING(form_check_click, 4) /* int (int pull_down in AX, Form far *form) */
{
    uint16_t pull_down = AX;
    FarPointer form = far_argument(0);
    uint16_t found = 0;
    set_far_word(form, FORM_RESULT, 0);
    if (data_word(MOUSE_PRESSED) &&
        (int16_t)(far_word(form, FORM_TOP) +
                  font_height(far_pointer_at(form, (uint16_t)(FORM_ITEM_STYLE + STYLE_FONT))) + 1) >=
            (int16_t)data_word(MOUSE_Y)) {
        FarPointer item;
        for (item = far_pointer_at(form, FORM_FIRST_ITEM); !far_pointer_is_null(item);
             item = far_pointer_at(item, ITEM_NEXT))
            if ((int16_t)(far_word(item, ITEM_X) + far_word(item, ITEM_WIDTH)) >= (int16_t)data_word(MOUSE_X) &&
                !(far_byte(item, ITEM_FLAGS) & ITEM_HIDDEN))
                break;
        if (!far_pointer_is_null(item)) {
            found = 1;
            if (pull_down)
                call_far_function_popping(form_item_pull_down, 2, item.offset, item.segment);
        }
    }
    AX = found;
}

/* Alt and an item's hotkey pull its menu down: 1, else 0. Not checked (as form_check_click). */
LIFTED_FAR_UNCHECKED_POPPING(form_check_menu_hotkey, 4) /* int (int key in AX, Form far *form) */
{
    uint16_t key = AX;
    FarPointer form = far_argument(0);
    uint16_t found = 0;
    set_far_word(form, FORM_RESULT, 0);
    uint16_t letter = call_far_function(key_alt_to_letter, 0);
    if (letter != key) {
        for (FarPointer item = far_pointer_at(form, FORM_FIRST_ITEM); !far_pointer_is_null(item);
             item = far_pointer_at(item, ITEM_NEXT))
            if (far_word(item, ITEM_HOTKEY) == letter && !(far_byte(item, ITEM_FLAGS) & ITEM_HIDDEN)) {
                call_far_function_popping(form_item_pull_down, 2, item.offset, item.segment);
                found = 1;
                break;
            }
    }
    call_far_function(mouse_reset_events, 0);
    AX = found;
}

/* An option's hotkey (of a shown menu, the option enabled and shown): its id (also in
 * FORM_RESULT), else 0. */
LIFTED_FAR_POPPING(form_check_option_hotkey, 4) /* int (int key in AX, Form far *form) */
{
    uint16_t key = AX;
    FarPointer form = far_argument(0);
    uint16_t id = 0;
    set_far_word(form, FORM_RESULT, 0);
    for (FarPointer item = far_pointer_at(form, FORM_FIRST_ITEM); !far_pointer_is_null(item);
         item = far_pointer_at(item, ITEM_NEXT)) {
        if (far_byte(item, ITEM_FLAGS) & ITEM_HIDDEN)
            continue;
        for (FarPointer option = far_pointer_at(item, ITEM_FIRST_OPTION); !far_pointer_is_null(option);
             option = far_pointer_at(option, OPTION_NEXT))
            if (far_word(option, OPTION_HOTKEY) == key && !(far_byte(option, OPTION_FLAGS) & (OPTION_DISABLED | OPTION_HIDDEN))) {
                id = far_word(option, OPTION_ID);
                set_far_word(form, FORM_RESULT, id);
                AX = id;
                return;
            }
    }
    AX = id;
}

/* MENU_COLORS from the pixels of the sprites 1 to 7 of MENUCOLR.SS (each drawn onto a surface of
 * one pixel on the stack, as the original; a transparent pixel keeps the one before). */
LIFTED_FAR(form_load_colors) /* void (void) */
{
    static const uint16_t colors[MENU_COLOR_COUNT][2] = {
        {MENU_BAR_COLOR, MENU_COLOR_04},  {MENU_BAR_COLOR_2, MENU_COLOR_06}, {MENU_COLOR_0C, MENU_COLOR_08},
        {MENU_COLOR_0E, MENU_COLOR_0A},   {MENU_COLOR_18, MENU_COLOR_12},    {MENU_COLOR_1C, MENU_COLOR_16},
        {MENU_COLOR_18, MENU_COLOR_14},
    };
    uint16_t entry = SP;
    uint16_t frame = (uint16_t)(entry - 2);         /* the original's BP */
    SP = (uint16_t)(entry - 0x14);
    uint16_t surface = (uint16_t)(frame - 0xe), pixel = (uint16_t)(frame - 1);
    WW(SS, surface, 1);
    WW(SS, (uint16_t)(surface + 2), 1);
    WW(SS, (uint16_t)(surface + 4), pixel);
    WW(SS, (uint16_t)(surface + 6), SS);
    AX = 0;
    BX = MENU_COLORS_SHEET_NAME;
    call_far_function(sprite_sheet_load, 0);
    FarPointer sheet = far_pointer_result();
    if (!far_pointer_is_null(sheet)) {
        for (int i = 0; i < MENU_COLOR_COUNT; i++) {
            AX = (uint16_t)(i + 1);
            BX = surface;
            DX = 0;
            call_far_function_popping(sprite_draw, 3, 0, sheet.offset, sheet.segment);
            uint16_t color = RB(SS, pixel);
            set_data_word(colors[i][0], color);
            set_data_word(colors[i][1], color);
        }
        call_far_function_popping(memory_free, 2, sheet.offset, sheet.segment);
    }
    SP = entry;
    return_nothing();
}

/* ---- a pulled-down menu ---- */

enum { KEY_UP = 0x148, KEY_LEFT = 0x14b, KEY_RIGHT = 0x14d, KEY_DOWN = 0x150 };     /* key_read's codes */

static uint16_t style_font_height(FarPointer form, uint16_t style)
{
    return call_near_function(form_font_height, 2, far_word(form, (uint16_t)(style + STYLE_FONT)),
                              far_word(form, (uint16_t)(style + STYLE_FONT + 2)));
}
static int alt_down(void) { return RB(0x40, 0x17) & 8; }
static int option_usable(FarPointer option)
{
    return !(far_byte(option, OPTION_FLAGS) & (OPTION_DISABLED | OPTION_HIDDEN)) &&
           far_byte(far_pointer_at(option, OPTION_TEXT), 0) != 0;
}

/* The item's menu pulled down until an option is chosen (Enter, a click, its hotkey: the form's
 * FORM_RESULT its id, 0 for none: Escape, a click elsewhere, Alt pressed and released alone):
 * the arrows move the highlight (up and down, wrapping round once) or to the next item's menu
 * (left and right, the hidden ones skipped, as a click on another item does); the screen under
 * the menu saved and put back. Waits for the player: not checked. */
static void pull_down_body(void)
{
    enum { RECT_X = 0x1c, RECT_Y = 0x1e, RECT_WIDTH = 0x26, RECT_HEIGHT = 0x2c, TEXT_X = 0x10, TEXT_Y = 0x18 };
#define ITEM() far_pointer(RW(SS, (uint16_t)(BP + 8)), RW(SS, (uint16_t)(BP + 6)))
#define SET_ITEM(p) (WW(SS, (uint16_t)(BP + 6), (p).offset), WW(SS, (uint16_t)(BP + 8), (p).segment))
#define LOCAL(offset) ((int16_t)RW(SS, (uint16_t)(BP - (offset))))
    int alt_pressed_alone = 0, switch_item, redraw, found;
    FarPointer highlighted = far_pointer(0, 0);
    FarPointer form = far_pointer_at(ITEM(), ITEM_FORM);
    int running = 1;
    int alt_before = alt_down();
    uint16_t saved, buttons_held;
    int16_t option_height;
again:
    switch_item = 0;
    redraw = 1;
    if (far_pointer_is_null(far_pointer_at(ITEM(), ITEM_FIRST_OPTION)))
        goto done;
    call_far_function(form_draw_bar, 5, form.offset, form.segment, ITEM().offset, ITEM().segment, 1);
    call_far_function(form_item_dropdown_rectangle, 8, ITEM().offset, ITEM().segment, (uint16_t)(BP - RECT_X),
                      (uint16_t)(BP - RECT_Y), (uint16_t)(BP - RECT_WIDTH), (uint16_t)(BP - RECT_HEIGHT),
                      (uint16_t)(BP - TEXT_X), (uint16_t)(BP - TEXT_Y));
    option_height = (int16_t)(style_font_height(form, FORM_OPTION_STYLE) + far_word(form, FORM_08));
    AX = 0xfff8;
    DX = 0xffff;
    BX = SCREEN_SURFACE;
    saved = call_far_function_popping(surface_save_area, 4, (uint16_t)LOCAL(RECT_HEIGHT), (uint16_t)LOCAL(RECT_WIDTH),
                                      (uint16_t)LOCAL(RECT_Y), (uint16_t)LOCAL(RECT_X));
    buttons_held = data_word(MOUSE_PREVIOUS_BUTTONS);
    if (buttons_held == 0)
        highlighted = far_pointer_at(ITEM(), ITEM_FIRST_OPTION);
    for (;;) {
        call_far_function(music_update, 0);
        AX = 0;
        call_far_function(mouse_poll, 0);
        int16_t mx = (int16_t)data_word(MOUSE_X), my = (int16_t)data_word(MOUSE_Y);
        if (data_word(MOUSE_ACTIVE)) {
            found = 0;
            FarPointer other = far_pointer(0, 0);
            if ((int16_t)(style_font_height(form, FORM_ITEM_STYLE) + far_word(form, FORM_TOP) + 1) >= my) {
                /* on the bar: another item's menu */
                for (other = far_pointer_at(form, FORM_FIRST_ITEM); !far_pointer_is_null(other) && !found;) {
                    if ((int16_t)(far_word(other, ITEM_X) + far_word(other, ITEM_WIDTH)) >= mx &&
                        !(far_byte(other, ITEM_FLAGS) & ITEM_HIDDEN)) {
                        if (other.offset != ITEM().offset || other.segment != ITEM().segment)
                            found = 1;
                        else
                            other = far_pointer(0, 0);
                    } else
                        other = far_pointer_at(other, ITEM_NEXT);
                }
            }
            if (found) {
                SET_ITEM(other);
                switch_item = 1;
                alt_pressed_alone = 0;
            } else if (LOCAL(RECT_Y) <= my && LOCAL(RECT_Y) + LOCAL(RECT_HEIGHT) - 1 >= my && LOCAL(RECT_X) <= mx &&
                       LOCAL(RECT_X) + LOCAL(RECT_WIDTH) - 1 >= mx) {
                /* in the menu: the option under the pointer */
                int16_t y = LOCAL(TEXT_Y);
                found = 0;
                for (FarPointer option = far_pointer_at(ITEM(), ITEM_FIRST_OPTION); !found;) {
                    if (far_pointer_is_null(option))
                        break;
                    if (!(far_byte(option, OPTION_FLAGS) & OPTION_HIDDEN)) {
                        if (y - 1 <= my && option_height + y - 1 > my && !(far_byte(option, OPTION_FLAGS) & OPTION_DISABLED) &&
                            far_byte(far_pointer_at(option, OPTION_TEXT), 0)) {
                            highlighted = option;
                            found = 1;
                            redraw = 1;
                            alt_pressed_alone = 0;
                        }
                        y = (int16_t)(y + option_height);
                    }
                    option = far_pointer_at(option, OPTION_NEXT);
                }
            } else {
                redraw = 1;
                highlighted = far_pointer(0, 0);
                alt_pressed_alone = 0;
            }
        }
        if (call_far_function(key_available, 0) && running && !switch_item) {
            uint16_t key = call_far_function(key_read, 0);
            if (key < 0x100 && (data_byte((uint16_t)(CTYPE_CLASSES + key)) & CTYPE_LOWER))
                key = (uint16_t)(key - 0x20);
            alt_pressed_alone = 0;
            if (key == '8' || key == KEY_UP || key == '2' || key == KEY_DOWN) {
                int up = key == '8' || key == KEY_UP;
                int wrapped = 0, twice = 0;
                do {
                    if (!far_pointer_is_null(highlighted))
                        highlighted = far_pointer_at(highlighted, up ? OPTION_PREVIOUS : OPTION_NEXT);
                    if (far_pointer_is_null(highlighted)) {
                        highlighted = far_pointer_at(ITEM(), ITEM_FIRST_OPTION);
                        if (up)
                            while (!far_pointer_is_null(far_pointer_at(highlighted, OPTION_NEXT)))
                                highlighted = far_pointer_at(highlighted, OPTION_NEXT);
                        if (wrapped)
                            twice = 1;
                        wrapped = 1;
                    }
                } while (!option_usable(highlighted) && !twice);
                redraw = 1;
            } else if (key == '\r')
                running = 0;
            else if (key == 0x1b) {
                running = 0;
                highlighted = far_pointer(0, 0);
            } else if (key == KEY_LEFT || key == KEY_RIGHT) {
                FarPointer item = ITEM();
                do {
                    item = far_pointer_at(item, key == KEY_LEFT ? ITEM_PREVIOUS : ITEM_NEXT);
                    if (far_pointer_is_null(item)) {
                        item = far_pointer_at(form, FORM_FIRST_ITEM);
                        if (key == KEY_LEFT)
                            while (!far_pointer_is_null(far_pointer_at(item, ITEM_NEXT)))
                                item = far_pointer_at(item, ITEM_NEXT);
                    }
                    SET_ITEM(item);
                } while (far_byte(item, ITEM_FLAGS) & ITEM_HIDDEN);
                switch_item = 1;
            } else {
                /* an option's hotkey: chosen */
                FarPointer option = far_pointer_at(ITEM(), ITEM_FIRST_OPTION);
                found = 0;
                while (!found && !far_pointer_is_null(option)) {
                    if (far_word(option, OPTION_HOTKEY) == key && !(far_byte(option, OPTION_FLAGS) & (OPTION_DISABLED | OPTION_HIDDEN)))
                        found = 1;
                    else
                        option = far_pointer_at(option, OPTION_NEXT);
                }
                if (found) {
                    highlighted = option;
                    running = 0;
                    redraw = 1;
                }
            }
        }
        /* Alt pressed and released alone closes the menu */
        int alt = alt_down();
        if (alt_pressed_alone && !alt) {
            if (!alt_before)
                running = 0;
            alt_before = 0;
        }
        alt_pressed_alone = alt && !redraw && !switch_item;
        if (redraw && !switch_item) {
            call_far_function(form_item_draw_dropdown, 4, ITEM().offset, ITEM().segment, highlighted.offset,
                              highlighted.segment);
            redraw = 0;
        }
        if (data_word(MOUSE_RELEASED)) {
            if (!far_pointer_is_null(highlighted) || buttons_held == 0 ||
                (int16_t)(style_font_height(form, FORM_ITEM_STYLE) + far_word(form, FORM_TOP) + 1) < (int16_t)data_word(MOUSE_Y))
                running = 0;
            buttons_held = 0;
        }
        AX = 0;
        DX = (uint16_t)running;
        call_far_function(wait_for_next_tick, 0);
        if (!running || switch_item)
            break;
    }
    AX = saved;
    DX = 0xffff;
    BX = SCREEN_SURFACE;
    call_far_function_popping(surface_restore_area, 4, (uint16_t)LOCAL(RECT_HEIGHT), (uint16_t)LOCAL(RECT_WIDTH),
                              (uint16_t)LOCAL(RECT_Y), (uint16_t)LOCAL(RECT_X));
    AX = (uint16_t)LOCAL(RECT_X);
    DX = (uint16_t)LOCAL(RECT_Y);
    BX = AX;
    call_far_function_popping(screen_show_rectangle, 3, (uint16_t)LOCAL(RECT_HEIGHT), (uint16_t)LOCAL(RECT_WIDTH),
                              (uint16_t)LOCAL(RECT_Y));
    if (running)
        goto again;
    set_far_word(form, FORM_RESULT, far_pointer_is_null(highlighted) ? 0 : far_word(highlighted, OPTION_ID));
done:
    call_far_function(mouse_reset_events, 0);
    call_far_function(form_draw_bar, 5, form.offset, form.segment, 0, 0, 1);
#undef ITEM
#undef SET_ITEM
#undef LOCAL
}

LIFTED_FAR_UNCHECKED_POPPING(form_item_pull_down, 4) /* void (MenuItem far *item) */
{
    PUSH(BP);
    BP = SP;
    SP = (uint16_t)(SP - 0x3c);
    PUSH(SI);
    pull_down_body();
    SI = POP();
    SP = BP;
    BP = POP();
}

/* ---- the bar (as the original; widescreen.c lifts form_draw_bar for the map mode and runs
 * this) ---- */

/* The bar drawn across the screen (320 wide, the items' font's height + 1 below its top): its
 * background (FORM_BAR_COLOR, FORM_COLORS), the highlighted item's background (the colours at
 * FORM_MENU_COLOR + 8 and + 10, its text's width and padding wide), the shown items' texts; with
 * `show`, onto the screen. The colours are pushed as words whose high byte is what AH held (the
 * bar's height's, then the item's segment's). */
void form_draw_bar_body(void) /* void (Form far *form, MenuItem far *highlighted, int show) */
{
    PUSH(BP);
    BP = SP;
    SP = (uint16_t)(SP - 0xc);
    PUSH(SI);
    FarPointer form = far_pointer(RW(SS, (uint16_t)(BP + 8)), RW(SS, (uint16_t)(BP + 6)));
    uint16_t highlighted_offset = RW(SS, (uint16_t)(BP + 0xa)), highlighted_segment = RW(SS, (uint16_t)(BP + 0xc));
    uint16_t show = RW(SS, (uint16_t)(BP + 0xe));
    uint16_t s[4];
    for (int i = 0; i < 4; i++)
        s[i] = data_word((uint16_t)(SCREEN_SURFACE + 2 * i));
    uint16_t height = (uint16_t)(call_near_function(form_font_height, 2, far_word(form, FORM_ITEM_STYLE + STYLE_FONT),
                                                    far_word(form, FORM_ITEM_STYLE + STYLE_FONT + 2)) +
                                 far_word(form, FORM_TOP) + 1);
    AX = 0;
    DX = 0;
    BX = SCREEN_WIDTH;
    call_near_function_popping(form_fill_rectangle, 12, 0, 0, (uint16_t)((height & 0xff00) | far_byte(form, FORM_COLORS)),
                               (uint16_t)((height & 0xff00) | far_byte(form, FORM_BAR_COLOR)), SCREEN_WIDTH, 0, 0, height,
                               s[0], s[1], s[2], s[3]);
    for (FarPointer item = far_pointer_at(form, FORM_FIRST_ITEM); !far_pointer_is_null(item);
         item = far_pointer_at(item, ITEM_NEXT)) {
        if (far_byte(item, ITEM_FLAGS) & ITEM_HIDDEN)
            continue;
        uint16_t x = far_word(item, ITEM_X);
        if (item.offset == highlighted_offset && item.segment == highlighted_segment) {
            uint16_t high = item.segment & 0xff00;
            AX = x;
            DX = 0;
            BX = (uint16_t)((far_word(form, FORM_ITEM_PADDING) << 1) + far_word(item, ITEM_WIDTH));
            call_near_function_popping(form_fill_rectangle, 12, 0, 0, (uint16_t)(high | far_byte(form, FORM_MENU_COLOR + 10)),
                                       (uint16_t)(high | far_byte(form, FORM_MENU_COLOR + 8)), SCREEN_WIDTH, 0, 0,
                                       height, s[0], s[1], s[2], s[3]);
        }
        FarPointer text = far_pointer_at(item, ITEM_TEXT);
        call_far_function(form_draw_text, 7, (uint16_t)(form.offset + FORM_ITEM_STYLE), form.segment, text.offset,
                          text.segment, (uint16_t)(far_word(form, FORM_ITEM_PADDING) + x), far_word(form, FORM_TOP), 0);
    }
    AX = 0;     /* (the last item's null next) */
    if (show) {
        DX = 0;
        BX = 0;
        call_far_function_popping(screen_show_rectangle, 3, height, SCREEN_WIDTH, 0);
    }
    SI = POP();
    SP = BP;
    BP = POP();
}
