/* The message boxes (overlay 23): a message's record, its elements (the choices, check boxes and
 * text fields it lists), its portrait, and the pieces its drawing is made of. A message is one
 * block: the record, then an arena its elements and texts are taken from. */
#include "ai_trial.h"
#include "game.h"
#include "lift.h"
#include "helpers.h"

/* A message's record. */
enum {
    MESSAGE_WIDTH = 0x28,               /* word */
    MESSAGE_SELECTED_ELEMENT = 0x4c,    /* far pointer */
    MESSAGE_FIRST_ELEMENT = 0x54,       /* far pointer */
    MESSAGE_PORTRAIT_NAME = 0x6c,       /* far pointer: the portrait's sprite sheet ("MSS0", ...) */
    MESSAGE_ARENA = 0x84,               /* an arena record (memory.c) */
};

/* An element: a line the player can choose, tick or type into. */
enum {
    ELEMENT_FLAGS = 0x00,       /* byte: ELEMENT_DISABLED, ELEMENT_HIGHLIGHTED */
    ELEMENT_ID = 0x04,          /* word */
    ELEMENT_VALUE = 0x06,       /* word: a check box's state, ... */
    ELEMENT_NEXT = 0x10,        /* far pointer */
    ELEMENT_DISABLED = 0x01,
    ELEMENT_HIGHLIGHTED = 0x02,
};

/* A text style: 6 colour words (+0 the letter spacing font_text_width takes), then the font. */
enum {
    STYLE_SPACING = 0x00,
    STYLE_COLOR = 0x02,             /* normal */
    STYLE_COLOR_DISABLED = 0x04,
    STYLE_COLOR_HIGHLIGHTED = 0x06,
    STYLE_SHADOW = 0x08,
    STYLE_COLOR_3 = 0x0a,
    STYLE_FONT = 0x0c,
};

enum {
    MESSAGE_PORTRAIT_KING = 0x1f72,     /* the portraits' sheet names: the king's */
    MESSAGE_PORTRAIT_TRIBE = 0x1f77,    /* a tribe leader's: its 4th letter + the tribe, its 6th + the mood */
    MESSAGE_PORTRAIT_ADVISOR = 0x1f7e,  /* "MSS0": the 4th letter + the advisor */
    MESSAGE_PORTRAIT_EUROPEAN = 0x1f83, /* the 4th letter + the nation */
    MESSAGE_KING_SHOWN = 0x1f6e,        /* words: set when the king's portrait is chosen */
    MESSAGE_PORTRAIT_IN_ARENA = 0x1f70, /* word: a portrait sheet was loaded into the sprite arena (1, the
                                           animation: 2) */
    MESSAGE_KING_ANIMATION_SUFFIX = 0x1f88, /* added to the king's sheet name for his animation */
    MESSAGE_KING_ANIMATED = 0xa5ae,
    MESSAGE_KING_ANIMATION_TIME = 0xa5b0,   /* long: the clock 240 ticks later */
    MESSAGE_BACKGROUND = 0x1f6c,        /* word: a surface record under the box, or 0 */
    MESSAGE_IGNORED_CHARACTERS = 0x1f8c,/* the characters message_text_width leaves out */
    MESSAGE_COLORS_SHEET_NAME = 0x200a, /* "TEXTCOLR" */
};


/* More of a message's record. */
enum {
    MESSAGE_FLAGS_FIELD = 0x0a,     /* byte: MESSAGE_NEXT_FLAGS when made, and those below */
    MESSAGE_CHECK_BOXES = 0x04,     /*   its elements have check boxes */
    MESSAGE_NO_BOX = 0x10,          /*   no frame (transparent) */
    MESSAGE_LATER = 0x20,           /*   shown on the screen later */
    MESSAGE_NO_PORTRAIT = 0x40,
    MESSAGE_NO_MOUSE = 0x80,        /*   there is no mouse */
    MESSAGE_ASKED_X = 0x0c,         /* words: MESSAGE_NEXT_X / _Y (-1: centred) */
    MESSAGE_ASKED_Y = 0x0e,
    MESSAGE_BOX_X = 0x10,           /* words: the box */
    MESSAGE_BOX_Y = 0x12,
    MESSAGE_BOX_WIDTH = 0x14,
    MESSAGE_BOX_HEIGHT = 0x16,
    MESSAGE_SCREEN_X = 0x18,        /* words: the rectangle copied to the screen */
    MESSAGE_SCREEN_Y = 0x1a,
    MESSAGE_SCREEN_WIDTH = 0x1c,
    MESSAGE_SCREEN_HEIGHT = 0x1e,
    MESSAGE_ELEMENT_COUNT = 0x02,   /* word */
    MESSAGE_LINE_COUNT = 0x04,      /* word */
    MESSAGE_LINE_INDENT = 0x2a,     /* word: added to the lines' x */
    MESSAGE_FIRST_LINE = 0x58,      /* far pointer: the lines of text (Line below) */
    MESSAGE_FIRST_ICON = 0x5c,      /* far pointer: the icons (Icon below) */
    MESSAGE_FIRST_FIELD = 0x60,     /* far pointer: the text fields (TextField below) */
    MESSAGE_SELECTED_ICON = 0x50,   /* far pointer */
    MESSAGE_ICON_COUNT = 0x06,      /* words */
    MESSAGE_FIELD_COUNT = 0x08,
    MESSAGE_ICONS_WIDTH = 0x2e,     /* word: the widest icon */
    MESSAGE_ICON_TEXTS_WIDTH = 0x30,/* word: the widest icon text */
    MESSAGE_FIELDS_WIDTH = 0x34,    /* word: the widest text field */
    MESSAGE_ICONS_LEFT = 0x4a,      /* word */
    MESSAGE_SMALL_ICONS = 0x02,     /* (a MESSAGE_FLAGS_FIELD flag) icons 16 x 16 */
    MESSAGE_ELEMENTS_WIDTH = 0x20,  /* word: the widest element */
    MESSAGE_ELEMENTS_X = 0x24,      /* words: where the elements (and text fields) start */
    MESSAGE_ELEMENTS_Y = 0x26,
    MESSAGE_LINES_Y = 0x2c,         /* word: where the lines of text start */
    MESSAGE_PADDING = 0x22,         /* word: 4 */
    MESSAGE_BOX_COLORS = 0x3c,      /* 5 words: MESSAGE_COLORS copied */
    MESSAGE_FRAME_WIDTH = 0x46,     /* word: 3, 0 without a box */
    MESSAGE_ELEMENT_INDENT = 0x48,  /* word: 2, 0 without a box */
    MESSAGE_PICTURE = 0x64,         /* far pointers: a picture (message_set_picture), */
    MESSAGE_PORTRAIT = 0x68,        /*   the portrait */
    MESSAGE_LAST_ELEMENT = 0x70,    /* far pointer */
    MESSAGE_TEXT_STYLE = 0x74,      /* the text style (TextStyle above) */
    MESSAGE_SIZE = 0x96,            /* the arena's space follows */
    MESSAGE_ARENA_ID = 0x29,
};

/* More of an element. */
enum {
    ELEMENT_HOTKEY = 0x02,      /* word */
    ELEMENT_TEXT = 0x08,        /* far pointer */
    ELEMENT_PREVIOUS = 0x14,    /* far pointer */
    ELEMENT_SIZE = 0x18,
};

/* A text field. */
enum {
    FIELD_FLAGS = 0x00,         /* byte: FIELD_FILLED */
    FIELD_LABEL_WIDTH = 0x02,   /* words */
    FIELD_WIDTH = 0x04,
    FIELD_LENGTH = 0x06,        /* word: the most characters */
    FIELD_LABEL = 0x08,         /* far pointers */
    FIELD_VALUE = 0x0c,
    FIELD_NEXT = 0x10,
    FIELD_SIZE = 0x14,
    FIELD_FILLED = 0x80,        /* it has a default text */
    MESSAGE_FIELD_LABEL_END = 0x1f95,   /* put after a label */
    MESSAGE_FIELD_CHARACTER = 0x1f97,   /* a field is this wide per character */
    MESSAGE_FIELD_CURSOR = 0x1f9b,      /* shown after the text typed while there is room */
    MESSAGE_WORD_SPACE = 0x1f99,        /* " " between words */
};

/* An icon. */
enum {
    ICON_TOP = 0x00,            /* words: its top and bottom (icons are one under the other) */
    ICON_BOTTOM = 0x02,
    ICON_SPRITE = 0x04,
    ICON_VALUE = 0x06,
    ICON_TEXT = 0x08,           /* far pointers */
    ICON_SHEET = 0x0c,
    ICON_NEXT = 0x10,
    ICON_SIZE = 0x14,
};

/* A line of text. */
enum {
    LINE_FLAGS = 0x00,          /* word: 1 ("^^"), 2 ("^": centred) */
    LINE_TEXT = 0x02,           /* far pointer */
    LINE_NEXT = 0x06,           /* far pointer */
    LINE_SIZE = 0x0a,
};

/* A picture shown in a message (a portrait is one too). */
enum {
    PICTURE_Y = 0x00,           /* words */
    PICTURE_X = 0x04,
    PICTURE_SHEET = 0x0c,       /* far pointer: the sprite sheet (sprite 1 drawn) */
    PICTURE_NEXT = 0x10,        /* far pointer: (the king's) an animation's picture */
    PICTURE_SIZE = 0x14,
};

enum {
    MESSAGE_CHECK_BOX_TEXT = 0x1f91,/* the check box put before an element's text (3 characters) */
    MESSAGE_HINT_COLOR = 0x831,     /* byte */
};
static FarPointer arena_piece(FarPointer message, uint16_t size);

/* ---- elements ---- */

static FarPointer find_element(FarPointer message, uint16_t id)
{
    for (FarPointer element = far_pointer_at(message, MESSAGE_FIRST_ELEMENT); !far_pointer_is_null(element);
         element = far_pointer_at(element, ELEMENT_NEXT))
        if (far_word(element, ELEMENT_ID) == id)
            return element;
    return far_pointer(0, 0);
}

NATIVE_FAR_POPPING(AX) FarPointer message_find_element_native(uint16_t id, FarPointer message)
{
    return find_element(message, id);
}

/* (An element not found: the byte at 0000:0000 is changed, as in the original. The element is left
 * in DX:AX.) */
static void set_element_flag(FarPointer message, uint16_t id, uint16_t on, uint8_t flag)
{
    FarPointer element = find_element(message, id);
    uint8_t flags = far_byte(element, ELEMENT_FLAGS);
    set_far_byte(element, ELEMENT_FLAGS, on ? (uint8_t)(flags | flag) : (uint8_t)(flags & ~flag));
    AX = element.offset;
    DX = element.segment;
}

NATIVE_FAR void message_element_set_disabled_native(FarPointer message, uint16_t id, uint16_t disabled)
{
    set_element_flag(message, id, disabled, ELEMENT_DISABLED);
}

NATIVE_FAR void message_element_set_highlighted_native(FarPointer message, uint16_t id, uint16_t highlighted)
{
    set_element_flag(message, id, highlighted, ELEMENT_HIGHLIGHTED);
}

/* (AX left 0.) */
NATIVE_FAR void message_enable_all_elements_native(FarPointer message)
{
    for (FarPointer element = far_pointer_at(message, MESSAGE_FIRST_ELEMENT);
         !far_pointer_is_null(element); element = far_pointer_at(element, ELEMENT_NEXT))
        set_far_byte(element, ELEMENT_FLAGS, (uint8_t)(far_byte(element, ELEMENT_FLAGS) & ~ELEMENT_DISABLED));
    AX = 0;
}

/* 0 if there is no such element. */
NATIVE_FAR uint16_t message_element_value_native(FarPointer message, uint16_t id)
{
    FarPointer element = find_element(message, id);
    return far_pointer_is_null(element) ? 0 : far_word(element, ELEMENT_VALUE);
}

/* (AX left the value, or the offset of the element not found.) */
NATIVE_FAR void message_element_set_value_native(FarPointer message, uint16_t id, uint16_t value)
{
    FarPointer element = find_element(message, id);
    AX = element.offset;
    if (!far_pointer_is_null(element)) {
        AX = value;
        set_far_word(element, ELEMENT_VALUE, AX);
    }
}

/* The element the box opens with chosen (none if there is no such element; left in DX:AX). */
NATIVE_FAR void message_select_element_native(FarPointer message, uint16_t id)
{
    FarPointer element = find_element(message, id);
    set_far_pointer_at(message, MESSAGE_SELECTED_ELEMENT, element);
    AX = element.offset;
    DX = element.segment;
}

/* (AX left the width.) */
NATIVE_FAR void message_set_width_native(FarPointer message, uint16_t width)
{
    AX = width;
    set_far_word(message, MESSAGE_WIDTH, AX);
}

/* The font and arena size of the messages message_load makes (AX left the size, DX the font's
 * segment). */
NATIVE_FAR void message_set_font_native(FarPointer font, uint16_t arena_size)
{
    set_data_word(MESSAGE_FONT, font.offset);
    set_data_word(MESSAGE_FONT + 2, font.segment);
    set_data_word(MESSAGE_ARENA_SIZE, arena_size);
    AX = arena_size;
    DX = font.segment;
}

/* The next message is shown without its box (and without saving the screen under it). */
NATIVE_FAR void message_next_without_box_native(void)
{
    set_data_word(MESSAGE_NEXT_FLAGS, (uint16_t)(data_word(MESSAGE_NEXT_FLAGS) | 0x18));
}

/* ---- portraits ---- */

/* The portrait's sprite sheet name (at BX) copied into the message's arena. */
static void set_portrait_name(FarPointer message, uint16_t name)
{
    c_arena_allocate((uint16_t)(far_string_length(data_pointer(name)) + 1), 0, far_pointer(message.segment, (uint16_t)(message.offset + MESSAGE_ARENA)));
    set_far_word(message, MESSAGE_PORTRAIT_NAME, AX);
    set_far_word(message, MESSAGE_PORTRAIT_NAME + 2, DX);
    c_crt_far_strcpy(far_pointer(DX, AX), far_pointer(DS, name));
}

NATIVE_NEAR_POPPING(BX) void message_set_portrait_name_native(uint16_t name, FarPointer message)
{
    set_portrait_name(message, name);
}

/* The portraits' names are made in a buffer on the stack, where the originals have theirs. */
enum { PORTRAIT_FRAME = 0x18, PORTRAIT_BUFFER = 0x16 };

static uint16_t portrait_name_begin(uint16_t template_name)
{
    uint16_t buffer = (uint16_t)(SP - PORTRAIT_BUFFER);
    SP = (uint16_t)(SP - PORTRAIT_FRAME);
    far_string_copy(data_pointer(buffer), data_pointer(template_name));
    return buffer;
}

static void add_to_name(uint16_t buffer, int index, uint8_t amount)
{
    set_data_byte((uint16_t)(buffer + index), (uint8_t)(data_byte((uint16_t)(buffer + index)) + amount));
}

/* The tribe's leader (MESSAGE_TRIBE), in the mood of its alarm at the player; above 7 the king. */
NATIVE_NEAR_POPPING() void message_set_tribe_leader_portrait_native(FarPointer message)
{
    uint16_t entry = SP;
    uint16_t buffer;
    if ((int16_t)data_word(MESSAGE_TRIBE) > 7) {
        buffer = portrait_name_begin(MESSAGE_PORTRAIT_KING);
        set_data_word(MESSAGE_KING_SHOWN, 1);
        set_data_word(MESSAGE_KING_ANIMATED, 1);
        uint32_t time = c_clock_ticks() + 0xf0;
        set_data_word(MESSAGE_KING_ANIMATION_TIME, (uint16_t)time);
        set_data_word(MESSAGE_KING_ANIMATION_TIME + 2, (uint16_t)(time >> 16));
    } else {
        SP = (uint16_t)(entry - PORTRAIT_FRAME);
        uint16_t alarm = c_tribe_alarm(data_word(MESSAGE_TRIBE), data_word(PLAYER_NATION));
        uint16_t mood = c_percent_quarter(alarm);
        SP = entry;
        buffer = portrait_name_begin(MESSAGE_PORTRAIT_TRIBE);
        add_to_name(buffer, 3, data_byte(MESSAGE_TRIBE));
        add_to_name(buffer, 5, (uint8_t)mood);
    }
    set_portrait_name(message, buffer);
    SP = entry;
}

static void numbered_portrait(FarPointer message, uint16_t template_name, uint16_t number)
{
    uint16_t entry = SP;
    uint16_t buffer = portrait_name_begin(template_name);
    add_to_name(buffer, 3, (uint8_t)data_word(number));
    set_portrait_name(message, buffer);
    SP = entry;
}

NATIVE_NEAR_POPPING() void message_set_advisor_portrait_native(FarPointer message)
{
    numbered_portrait(message, MESSAGE_PORTRAIT_ADVISOR, MESSAGE_ADVISOR);
}

NATIVE_NEAR_POPPING() void message_set_european_portrait_native(FarPointer message)
{
    numbered_portrait(message, MESSAGE_PORTRAIT_EUROPEAN, MESSAGE_EUROPEAN);
}

/* A portrait's sprite sheet (its name at SS:name) loaded on its own, or into the emptied sprite
 * arena when there is no memory for it (MESSAGE_PORTRAIT_IN_ARENA says which: 1 the portrait, 2
 * the king's animation). */
static FarPointer load_portrait_sheet(uint16_t name)
{
    return c_sprite_sheet_load(0, name);
}

/* The portrait whose sheet message_set_*_portrait named (and the king's animation, its name with
 * a letter added), its palette into the palette's scratch area, the palette set. The sprite
 * cycling is held meanwhile. */
/* (The result: the palette cycling's setting, 0 without a portrait.) */
NATIVE_NEAR_POPPING() uint16_t message_load_portrait_native(FarPointer message)
{
    enum { SCRATCH_SEGMENT = VGA_MEMORY_SEGMENT, SCRATCH_OFFSET = KEPT_PALETTE, SCRATCH_SIZE = 0x30 };
    FarPointer name_pointer = far_pointer_at(message, MESSAGE_PORTRAIT_NAME);
    if (far_pointer_is_null(name_pointer))
        return (uint16_t)(name_pointer.segment | name_pointer.offset);
    uint16_t entry = SP;
    uint16_t frame = (uint16_t)(entry - 2);         /* the original's BP */
    uint16_t name = (uint16_t)(frame - 0x80), saved_palette = (uint16_t)(frame - 0x30);
    SP = (uint16_t)(frame - 0x8c - 4);
    int king = (int16_t)data_word(MESSAGE_TRIBE) > 7;
    FarPointer portrait = arena_piece(message, PICTURE_SIZE);
    set_far_pointer_at(message, MESSAGE_PORTRAIT, portrait);
    set_far_long(portrait, PICTURE_NEXT, 0);
    FarPointer animation = far_pointer(0, 0);
    if (king) {
        animation = arena_piece(message, PICTURE_SIZE);
        set_far_pointer_at(portrait, PICTURE_NEXT, animation);
    }
    far_string_copy(far_pointer(SS, name), name_pointer);
    uint16_t cycling = data_word(PALETTE_CYCLING);
    set_data_word(PALETTE_CYCLING, 0);
    c_palette_area_save(1);
    c_crt_far_memcpy(far_pointer(SS, saved_palette), far_pointer(SCRATCH_SEGMENT, SCRATCH_OFFSET), SCRATCH_SIZE);
    set_data_word(SPRITE_PALETTE_DESTINATION, SCRATCH_OFFSET);
    set_data_word(SPRITE_PALETTE_DESTINATION + 2, SCRATCH_SEGMENT);
    FarPointer sheet = load_portrait_sheet(name);
    if (far_pointer_is_null(sheet)) {
        c_sprite_arena_reset();
        set_data_word(MESSAGE_PORTRAIT_IN_ARENA, 1);
        sheet = load_sheet_into_arena(name);
    }
    set_far_pointer_at(portrait, PICTURE_SHEET, sheet);
    c_crt_far_memcpy(far_pointer(SCRATCH_SEGMENT, SCRATCH_OFFSET), far_pointer(SS, saved_palette), SCRATCH_SIZE);
    set_data_long(SPRITE_PALETTE_DESTINATION, 0);
    if (far_pointer_is_null(far_pointer_at(portrait, PICTURE_SHEET))) {
        set_far_long(message, MESSAGE_PORTRAIT, 0);
    } else {
        if (king) {
            far_string_append(far_pointer(SS, name), data_pointer(MESSAGE_KING_ANIMATION_SUFFIX));
            if (!data_word(MESSAGE_PORTRAIT_IN_ARENA))
                set_far_pointer_at(animation, PICTURE_SHEET, load_portrait_sheet(name));
            if (far_pointer_is_null(far_pointer_at(animation, PICTURE_SHEET)) && !data_word(MESSAGE_PORTRAIT_IN_ARENA)) {
                set_data_word(MESSAGE_PORTRAIT_IN_ARENA, 2);
                c_sprite_arena_reset();
            }
            if (data_word(MESSAGE_PORTRAIT_IN_ARENA))
                set_far_pointer_at(animation, PICTURE_SHEET, load_sheet_into_arena(name));
        }
        c_palette_area_save(0);
        if (king && far_pointer_is_null(far_pointer_at(animation, PICTURE_SHEET))) {
            if (data_word(MESSAGE_PORTRAIT_IN_ARENA) != 1) {
                FarPointer portrait_sheet = far_pointer_at(portrait, PICTURE_SHEET);
                c_memory_free(portrait_sheet);
            }
            set_far_long(message, MESSAGE_PORTRAIT, 0);
        }
        c_palette_set(far_pointer(SCRATCH_SEGMENT, SCRATCH_OFFSET));
    }
    set_data_long(SPRITE_PALETTE_DESTINATION, 0);
    set_data_word(PALETTE_CYCLING, cycling);
    SP = entry;
    return cycling;
}

/* ---- text ---- */

NATIVE_FAR FarPointer message_text_style_init_native(FarPointer style, FarPointer font, uint16_t color0, uint16_t color1, uint16_t color2, uint16_t color3, uint16_t color4, uint16_t color5)
{
    const uint16_t colors[6] = {color0, color1, color2, color3, color4, color5};
    for (int i = 0; i < 6; i++)
        set_far_word(style, (uint16_t)(2 * i), colors[i]);
    set_far_pointer_at(style, STYLE_FONT, font);
    return font;
}

/* The font's height (its first byte; 6 counted as 5 in a box). */
static uint16_t font_height(FarPointer font)
{
    uint16_t height = far_byte(font, 0);
    if (height == 6 && !data_word(MESSAGE_TRANSPARENT))
        height = 5;
    return height;
}

NATIVE_NEAR uint16_t message_font_height_native(FarPointer font)
{
    return font_height(font);
}


/* The text's width in the style's font, without the characters that are not drawn (copied into
 * a buffer on the stack, where the original has it). */
static uint16_t text_width(FarPointer text, FarPointer style)
{
    uint16_t entry = SP;
    uint16_t buffer = (uint16_t)(entry - 2 - 0x50);
    SP = (uint16_t)(entry - 2 - 0x54);
    far_string_copy(far_pointer(SS, buffer), text);
    uint16_t at = buffer;
    while (RB(SS, at)) {
        if (c_crt_strchr(MESSAGE_IGNORED_CHARACTERS, RB(SS, at)))
            far_string_copy(far_pointer(SS, at), far_pointer(SS, (uint16_t)(at + 1)));
        else
            at++;
    }
    FarPointer font = far_pointer_at(style, STYLE_FONT);
    uint16_t width = c_font_text_width(far_word(style, STYLE_SPACING), far_pointer(SS, buffer), font);
    SP = entry;
    return width;
}

NATIVE_NEAR_POPPING() uint16_t message_text_width_native(FarPointer text, FarPointer style)
{
    return text_width(text, style);
}

/* The font's colours for an element: disabled (AX), highlighted (DX) or normal. */
static void set_font_colors(uint16_t disabled, uint16_t highlighted, FarPointer style)
{
    uint16_t color = disabled ? STYLE_COLOR_DISABLED : highlighted ? STYLE_COLOR_HIGHLIGHTED : STYLE_COLOR;
    c_font_set_colors(0xffff, far_word(style, color), far_word(style, STYLE_SHADOW), far_word(style, STYLE_COLOR_3));
}

NATIVE_NEAR_POPPING(AX, DX) void message_set_font_colors_native(uint16_t disabled, uint16_t highlighted, FarPointer style)
{
    set_font_colors(disabled, highlighted, style);
}

/* Draws the text on the screen surface from x, y up to its end or a '|': '{' to '}' in the
 * highlight colour (MESSAGE_HIGHLIGHT, which stays set across texts), a '~' marking a hotkey
 * (drawn in the other colour); AX bit 0 of the flags: disabled. The x after it. */
static uint16_t draw_text(uint16_t x, uint16_t y, uint16_t flags, FarPointer text, FarPointer style)
{
    uint16_t entry = SP;
    uint16_t character = (uint16_t)(entry - 4);    /* a one-letter string where the original has it */
    SP = (uint16_t)(entry - 0x10);
    WB(SS, (uint16_t)(character + 1), 0);
    uint16_t disabled = flags & 1;
    set_font_colors(disabled, data_word(MESSAGE_HIGHLIGHT), style);
    FarPointer font = far_pointer_at(style, STYLE_FONT);
    for (;; text = far_pointer_add(text, 1)) {
        uint8_t c = far_byte(text, 0);
        if (!c || c == '|')
            break;
        if (c == '{' || c == '}') {
            set_data_word(MESSAGE_HIGHLIGHT, c == '{');
            set_font_colors(disabled, data_word(MESSAGE_HIGHLIGHT), style);
            continue;
        }
        int hotkey = c == '~';
        if (hotkey) {
            set_font_colors(disabled, data_word(MESSAGE_HIGHLIGHT) == 0, style);
            text = far_pointer_add(text, 1);
            c = far_byte(text, 0);
        }
        WB(SS, character, c);
        x = (uint16_t)(c_font_draw_text(x, y, SCREEN_SURFACE, far_word(style, STYLE_SPACING), far_pointer(SS, character),
                                        font) +
                       far_word(style, STYLE_SPACING));
        if (hotkey)
            set_font_colors(disabled, data_word(MESSAGE_HIGHLIGHT), style);
    }
    SP = entry;
    return x;
}

NATIVE_NEAR_POPPING(AX, DX, BX) uint16_t message_draw_text_native(uint16_t x, uint16_t y, uint16_t flags, FarPointer text, FarPointer style)
{
    return draw_text(x, y, flags, text, style);
}

/* One of the message's lines of text (message_add_line), indented by the frame. */
NATIVE_NEAR_POPPING(AX, DX) uint16_t message_draw_line_native(uint16_t x, uint16_t y, FarPointer text, FarPointer message)
{
    x = (uint16_t)(x + far_word(message, MESSAGE_ELEMENT_INDENT) + far_word(message, MESSAGE_LINE_INDENT));
    return draw_text(x, y, 0, text, far_pointer_add(message, MESSAGE_TEXT_STYLE));
}

/* A line of text added to the message: a leading "^" centres it, "^^" ... (flag 1). (The text
 * argument is read in the call's frame, arg_far(2), where it is moved past the marks.) */
NATIVE_FAR FarPointer message_add_line_native(FarPointer message, FarPointer text_argument)
{
    FarPointer last = far_pointer(0, 0);
    for (FarPointer line = far_pointer_at(message, MESSAGE_FIRST_LINE); !far_pointer_is_null(line);
         line = far_pointer_at(line, LINE_NEXT))
        last = line;
    FarPointer line = c_arena_allocate(LINE_SIZE, 0, far_pointer(message.segment, (uint16_t)(message.offset + MESSAGE_ARENA)));
    set_far_pointer_at(far_pointer_is_null(last) ? message : last,
                       far_pointer_is_null(last) ? MESSAGE_FIRST_LINE : LINE_NEXT, line);
    set_far_long(line, LINE_NEXT, 0);
    set_far_word(line, LINE_FLAGS, 0);
    /* (the text argument is moved past the marks in place, as the original does) */
    if (far_byte(arg_far_pointer(2), 0) == '^') {
        set_arg_far(2, (uint16_t)(arg_far(2) + 1));
        if (far_byte(arg_far_pointer(2), 0) == '^') {
            set_far_word(line, LINE_FLAGS, 1);
            set_arg_far(2, (uint16_t)(arg_far(2) + 1));
        } else {
            set_far_byte(line, LINE_FLAGS, (uint8_t)(far_byte(line, LINE_FLAGS) | 2));
        }
    }
    FarPointer text = arg_far_pointer(2);
    FarPointer copy = c_arena_allocate((uint16_t)(far_string_length(text) + 1), 0, far_pointer(message.segment, (uint16_t)(message.offset + MESSAGE_ARENA)));
    set_far_pointer_at(line, LINE_TEXT, copy);
    far_string_copy(copy, text);
    set_far_word(message, MESSAGE_LINE_COUNT, (uint16_t)(far_word(message, MESSAGE_LINE_COUNT) + 1));
    return line;
}

/* The key that chooses the text: the letter after its last '~' (upper case), or F1 to F9 when the
 * first '~' marks an F and the last a digit; 0 without a '~'. */
static uint16_t text_hotkey(FarPointer text)
{
    FarPointer first = far_pointer(0, 0), last = far_pointer(0, 0);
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
        (data_byte((uint16_t)(CTYPE_CLASSES + after_last)) & CTYPE_NUMERAL))
        return (uint16_t)(after_last + 0x10a);
    if (far_pointer_is_null(last))
        return 0;
    return (data_byte((uint16_t)(CTYPE_CLASSES + after_last)) & CTYPE_LOWER) ? (uint16_t)(after_last - 0x20)
                                                                             : after_last;
}

NATIVE_NEAR_POPPING() uint16_t message_text_hotkey_native(FarPointer text)
{
    return text_hotkey(text);
}

/* ---- making a message ---- */

/* A new message with room for `size` bytes of elements and texts, placed and flagged as the
 * MESSAGE_NEXT_* say (which are reset). */
NATIVE_FAR FarPointer message_create_native(uint16_t size, FarPointer font)
{
    set_data_word(MESSAGE_KING_SHOWN, 0);
    set_data_word(MESSAGE_PORTRAIT_IN_ARENA, 0);
    FarPointer message = c_memory_allocate((uint16_t)(size + MESSAGE_SIZE), 0);
    if (far_pointer_is_null(message))
        return message;
    c_arena_init(MESSAGE_ARENA_ID, (uint32_t)(int32_t)(int16_t)size, far_pointer(message.segment, (uint16_t)(message.offset + MESSAGE_SIZE)), far_pointer(message.segment, (uint16_t)(message.offset + MESSAGE_ARENA)));
    uint16_t colors[5];
    for (int i = 0; i < 5; i++)
        colors[i] = data_word((uint16_t)(MESSAGE_TEXT_COLORS + 2 * i));
    set_far_long(message, MESSAGE_SELECTED_ELEMENT, 0);
    set_far_long(message, MESSAGE_SELECTED_ICON, 0);
    set_far_word(message, MESSAGE_FLAGS_FIELD, data_word(MESSAGE_NEXT_FLAGS));
    set_far_word(message, MESSAGE_ASKED_X, data_word(MESSAGE_NEXT_X));
    set_far_word(message, MESSAGE_ASKED_Y, data_word(MESSAGE_NEXT_Y));
    set_data_word(MESSAGE_NEXT_X, 0xffff);
    set_data_word(MESSAGE_NEXT_Y, 0xffff);
    set_far_word(message, MESSAGE_WIDTH, 0x50);
    set_far_word(message, MESSAGE_PADDING, 4);
    set_far_word(message, 0x32, 4);
    for (int i = 0; i < 5; i++)
        set_far_word(message, (uint16_t)(MESSAGE_BOX_COLORS + 2 * i), data_word((uint16_t)(MESSAGE_COLORS + 2 * i)));
    int boxed = !(far_byte(message, MESSAGE_FLAGS_FIELD) & MESSAGE_NO_BOX);
    set_far_word(message, MESSAGE_FRAME_WIDTH, boxed ? 3 : 0);
    set_far_word(message, MESSAGE_ELEMENT_INDENT, boxed ? 2 : 0);
    static const uint16_t cleared_longs[] = {MESSAGE_FIRST_ELEMENT, MESSAGE_FIRST_LINE, MESSAGE_FIRST_ICON,
                                             MESSAGE_FIRST_FIELD,   MESSAGE_LAST_ELEMENT, MESSAGE_PICTURE,
                                             MESSAGE_PORTRAIT,      MESSAGE_PORTRAIT_NAME};
    for (unsigned i = 0; i < sizeof cleared_longs / sizeof *cleared_longs; i++)
        set_far_long(message, cleared_longs[i], 0);
    static const uint16_t cleared_words[] = {
        0x00, MESSAGE_ELEMENT_COUNT, MESSAGE_LINE_COUNT, MESSAGE_ICON_COUNT, MESSAGE_FIELD_COUNT, MESSAGE_ELEMENTS_WIDTH,
        MESSAGE_ELEMENTS_X, MESSAGE_ELEMENTS_Y, MESSAGE_LINE_INDENT, MESSAGE_LINES_Y, MESSAGE_ICONS_WIDTH,
        MESSAGE_ICON_TEXTS_WIDTH, MESSAGE_FIELDS_WIDTH, 0x36, 0x38, MESSAGE_ICONS_LEFT};
    for (unsigned i = 0; i < sizeof cleared_words / sizeof *cleared_words; i++)
        set_far_word(message, cleared_words[i], 0);
    set_data_word(MESSAGE_NEXT_FLAGS, 0);
    c_message_text_style_init(far_pointer(message.segment, (uint16_t)(message.offset + MESSAGE_TEXT_STYLE)), font, 0,
                              colors[0], colors[1], colors[2], colors[3], colors[4]);
    if (!data_word(MOUSE_PRESENT))
        set_far_byte(message, MESSAGE_FLAGS_FIELD, (uint8_t)(far_byte(message, MESSAGE_FLAGS_FIELD) | MESSAGE_NO_MOUSE));
    return message;
}

/* An element (a choice) added at the end of the message's list, with its text (behind a check
 * box's "[ ]" when the message has check boxes): the element. */
NATIVE_FAR FarPointer message_add_element_native(FarPointer message, FarPointer text, uint16_t id)
{
    FarPointer last = far_pointer(0, 0);
    for (FarPointer element = far_pointer_at(message, MESSAGE_FIRST_ELEMENT); !far_pointer_is_null(element);
         element = far_pointer_at(element, ELEMENT_NEXT))
        last = element;
    FarPointer element = c_arena_allocate(ELEMENT_SIZE, 0, far_pointer(message.segment, (uint16_t)(message.offset + MESSAGE_ARENA)));
    if (!far_pointer_is_null(last)) {
        set_far_pointer_at(last, ELEMENT_NEXT, element);
        set_far_pointer_at(element, ELEMENT_PREVIOUS, last);
    } else {
        set_far_pointer_at(message, MESSAGE_FIRST_ELEMENT, element);
        set_far_pointer_at(message, MESSAGE_SELECTED_ELEMENT, element);
        set_far_long(element, ELEMENT_PREVIOUS, 0);
    }
    set_far_pointer_at(message, MESSAGE_LAST_ELEMENT, element);
    uint16_t prefix = (uint16_t)(SP - 2 - 0x16), prefix_length = 0;    /* (where the original has it) */
    SP = (uint16_t)(SP - 0x24);
    if (far_byte(message, MESSAGE_FLAGS_FIELD) & MESSAGE_CHECK_BOXES) {
        prefix_length = 3;
        far_string_copy(far_pointer(SS, prefix), data_pointer(MESSAGE_CHECK_BOX_TEXT));
    } else {
        WB(SS, prefix, 0);
    }
    set_far_long(element, ELEMENT_NEXT, 0);
    set_far_word(element, ELEMENT_FLAGS, 0);
    set_far_word(element, ELEMENT_VALUE, 0);
    FarPointer copy = c_arena_allocate((uint16_t)(far_string_length(text) + prefix_length + 1), 0, far_pointer(message.segment, (uint16_t)(message.offset + MESSAGE_ARENA)));
    set_far_pointer_at(element, ELEMENT_TEXT, copy);
    far_string_copy(copy, far_pointer(SS, prefix));
    far_string_append(copy, text);
    if (!far_byte(text, 0))
        set_far_byte(element, ELEMENT_FLAGS, (uint8_t)(far_byte(element, ELEMENT_FLAGS) | ELEMENT_DISABLED));
    set_far_word(element, ELEMENT_ID, id);
    set_far_word(element, ELEMENT_HOTKEY, text_hotkey(text));
    int16_t width = (int16_t)(text_width(copy, far_pointer_add(message, MESSAGE_TEXT_STYLE)) +
                              2 * far_word(message, MESSAGE_ELEMENT_INDENT) + far_word(message, MESSAGE_PADDING));
    for (uint16_t i = 0; far_byte(copy, i); i++)
        if (far_byte(copy, i) == '|') {
            width = (int16_t)(width + far_word(message, MESSAGE_PADDING));
            break;
        }
    if (width < (int16_t)far_word(message, MESSAGE_ELEMENTS_WIDTH))
        width = (int16_t)far_word(message, MESSAGE_ELEMENTS_WIDTH);
    set_far_word(message, MESSAGE_ELEMENTS_WIDTH, (uint16_t)width);
    set_far_word(message, MESSAGE_ELEMENT_COUNT, (uint16_t)(far_word(message, MESSAGE_ELEMENT_COUNT) + 1));
    SP = (uint16_t)(SP + 0x24);
    return element;
}

/* An element with a check box (the message then has check boxes), ticked or not. */
NATIVE_FAR FarPointer message_add_checkbox_native(FarPointer message, FarPointer text, uint16_t id, uint16_t value)
{
    set_far_byte(message, MESSAGE_FLAGS_FIELD,
                 (uint8_t)(far_byte(message, MESSAGE_FLAGS_FIELD) | MESSAGE_CHECK_BOXES | 1));
    FarPointer element = c_message_add_element(message, text, id);
    if (!far_pointer_is_null(element))
        set_far_word(element, ELEMENT_VALUE, value);
    return element;
}

static FarPointer arena_piece(FarPointer message, uint16_t size)
{
    return c_arena_allocate(size, 0, far_pointer(message.segment, (uint16_t)(message.offset + MESSAGE_ARENA)));
}

/* A text field (a label, then room for `length` characters, the default text in it) added at the
 * end of the message's fields. */
NATIVE_FAR FarPointer message_add_text_field_native(FarPointer message, FarPointer label, FarPointer default_text, uint16_t length)
{
    FarPointer style = far_pointer_add(message, MESSAGE_TEXT_STYLE);
    FarPointer last = far_pointer(0, 0);
    for (FarPointer field = far_pointer_at(message, MESSAGE_FIRST_FIELD); !far_pointer_is_null(field);
         field = far_pointer_at(field, FIELD_NEXT))
        last = field;
    FarPointer field = arena_piece(message, FIELD_SIZE);
    set_far_pointer_at(far_pointer_is_null(last) ? message : last,
                       far_pointer_is_null(last) ? MESSAGE_FIRST_FIELD : FIELD_NEXT, field);
    set_far_long(field, FIELD_NEXT, 0);
    set_far_word(field, FIELD_FLAGS, 0);
    FarPointer text = arena_piece(message, (uint16_t)(far_string_length(label) + 2));
    set_far_pointer_at(field, FIELD_LABEL, text);
    far_string_copy(text, label);
    far_string_append(text, data_pointer(MESSAGE_FIELD_LABEL_END));
    set_far_word(field, FIELD_LABEL_WIDTH, text_width(text, style));
    set_far_word(field, FIELD_LENGTH, length);
    int32_t value_size = (int16_t)(length + 1);
    FarPointer value = c_arena_allocate(value_size, (uint16_t)((uint32_t)value_size >> 16), far_pointer(message.segment, (uint16_t)(message.offset + MESSAGE_ARENA)));
    set_far_pointer_at(field, FIELD_VALUE, value);
    set_far_word(field, FIELD_WIDTH,
                 (uint16_t)(text_width(data_pointer(MESSAGE_FIELD_CHARACTER), style) * length));
    int16_t width = (int16_t)(far_word(field, FIELD_LABEL_WIDTH) + far_word(field, FIELD_WIDTH) + 0xa);
    if (width < (int16_t)far_word(message, MESSAGE_FIELDS_WIDTH))
        width = (int16_t)far_word(message, MESSAGE_FIELDS_WIDTH);
    set_far_word(message, MESSAGE_FIELDS_WIDTH, (uint16_t)width);
    if (far_pointer_is_null(default_text)) {
        set_far_byte(value, 0, 0);
    } else {
        c_crt_far_strncpy(value, default_text, length);
        set_far_byte(value, length, 0);
        if (far_string_length(value))
            set_far_byte(field, FIELD_FLAGS, (uint8_t)(far_byte(field, FIELD_FLAGS) | FIELD_FILLED));
    }
    set_far_word(message, MESSAGE_FIELD_COUNT, (uint16_t)(far_word(message, MESSAGE_FIELD_COUNT) + 1));
    return field;
}

/* An icon (a sprite of the sheet, with a text below it or none) added at the end of the
 * message's row of icons. */
NATIVE_FAR FarPointer message_add_icon_native(FarPointer message, FarPointer sheet, uint16_t sprite, FarPointer text, uint16_t value)
{
    FarPointer last = far_pointer(0, 0);
    for (FarPointer icon = far_pointer_at(message, MESSAGE_FIRST_ICON); !far_pointer_is_null(icon);
         icon = far_pointer_at(icon, ICON_NEXT))
        last = icon;
    FarPointer icon = arena_piece(message, ICON_SIZE);
    if (!far_pointer_is_null(last)) {
        uint16_t x = far_word(last, ICON_BOTTOM);
        set_far_pointer_at(last, ICON_NEXT, icon);
        set_far_word(icon, ICON_TOP, x);
    } else {
        set_far_pointer_at(message, MESSAGE_FIRST_ICON, icon);
        set_far_pointer_at(message, MESSAGE_SELECTED_ICON, icon);
        set_far_word(icon, ICON_TOP,
                     (uint16_t)(far_word(message, MESSAGE_FRAME_WIDTH) + far_word(message, MESSAGE_ICONS_LEFT)));
    }
    set_far_long(icon, ICON_NEXT, 0);
    set_far_pointer_at(icon, ICON_SHEET, sheet);
    set_far_word(icon, ICON_SPRITE, sprite);
    set_far_word(icon, ICON_VALUE, value);
    uint16_t text_width_used = 0, text_line_height = 0;
    if (!far_pointer_is_null(text)) {
        if (far_pointer_is_null(far_pointer_at(message, MESSAGE_FIRST_ELEMENT)))
            set_far_word(message, MESSAGE_WIDTH, 0);
        FarPointer copy = arena_piece(message, (uint16_t)(far_string_length(text) + 1));
        set_far_pointer_at(icon, ICON_TEXT, copy);
        far_string_copy(copy, text);
        text_width_used = (uint16_t)(text_width(text, far_pointer_add(message, MESSAGE_TEXT_STYLE)) +
                                     far_word(message, MESSAGE_FRAME_WIDTH) + far_word(message, 0x32));
        text_line_height = font_height(far_pointer_at(message, MESSAGE_TEXT_STYLE + STYLE_FONT));
    } else {
        set_far_long(icon, ICON_TEXT, 0);
    }
    int16_t width, height;
    if (far_byte(message, MESSAGE_FLAGS_FIELD) & MESSAGE_SMALL_ICONS) {
        width = height = 0x10;
    } else {
        uint16_t record = (uint16_t)(sprite * 12);
        width = (int16_t)far_word(sheet, (uint16_t)(record + 0x3e));
        height = (int16_t)far_word(sheet, (uint16_t)(record + 0x40));
    }
    if (height < (int16_t)text_line_height)
        height = (int16_t)text_line_height;
    set_far_word(icon, ICON_BOTTOM,
                 (uint16_t)(height + far_word(message, MESSAGE_FRAME_WIDTH) + far_word(icon, ICON_TOP)));
    if ((int16_t)far_word(message, MESSAGE_ICONS_WIDTH) < width)
        set_far_word(message, MESSAGE_ICONS_WIDTH, (uint16_t)width);
    if ((int16_t)far_word(message, MESSAGE_ICON_TEXTS_WIDTH) < (int16_t)text_width_used)
        set_far_word(message, MESSAGE_ICON_TEXTS_WIDTH, text_width_used);
    set_far_word(message, MESSAGE_ICON_COUNT, (uint16_t)(far_word(message, MESSAGE_ICON_COUNT) + 1));
    return icon;
}

/* A picture (a sprite of the sheet) shown in the message, `x` its place: its record. */
NATIVE_FAR FarPointer message_set_picture_native(FarPointer message, FarPointer sheet, uint16_t x)
{
    FarPointer picture = c_arena_allocate(PICTURE_SIZE, 0, far_pointer(message.segment, (uint16_t)(message.offset + MESSAGE_ARENA)));
    set_far_pointer_at(message, MESSAGE_PICTURE, picture);
    set_far_pointer_at(picture, PICTURE_SHEET, sheet);
    set_far_word(picture, PICTURE_X, x);
    return picture;
}

/* "(F1 for Help)" at the box's bottom right when help is available. */
NATIVE_FAR void message_draw_help_hint_native(FarPointer message)
{
    if (!data_word(MESSAGE_HELP_AVAILABLE))
        return;
    uint16_t entry = SP;
    uint16_t buffer = (uint16_t)(entry - 2 - 0x52);
    SP = (uint16_t)(entry - 2 - 0x54);
    int16_t right = (int16_t)(far_word(message, MESSAGE_BOX_X) + far_word(message, MESSAGE_BOX_WIDTH) - 2);
    int16_t y = (int16_t)(far_word(message, MESSAGE_BOX_Y) + far_word(message, MESSAGE_BOX_HEIGHT) - 7);
    FarPointer font = far_pointer_at(message, MESSAGE_TEXT_STYLE + STYLE_FONT);
    if (font.offset == data_word(TINY_FONT) && font.segment == data_word(TINY_FONT + 2))
        y = (int16_t)(y - 2);
    WB(SS, buffer, 0);
    c_text_append_table_string(buffer, data_word(LABEL_F1_FOR_HELP));
    c_tiny_text_draw_right_aligned(far_pointer(SS, buffer), right, y, data_byte(MESSAGE_HINT_COLOR));
    SP = entry;
}

/* The box copied to the screen (unless it is to be shown later). */
NATIVE_NEAR_POPPING() void message_show_on_screen_native(FarPointer message)
{
    if (data_word(MESSAGE_SHOW_LATER) && (far_byte(message, MESSAGE_FLAGS_FIELD) & MESSAGE_LATER))
        return;
    c_screen_show_rectangle(far_word(message, MESSAGE_SCREEN_X), far_word(message, MESSAGE_SCREEN_Y),
                            far_word(message, MESSAGE_SCREEN_X), far_word(message, MESSAGE_SCREEN_HEIGHT),
                            far_word(message, MESSAGE_SCREEN_WIDTH), far_word(message, MESSAGE_SCREEN_Y));
}

/* The portrait (and the king's animation over it). */
/* (AX left the portrait pointer's segment | offset when it is not drawn, as the original leaves it.) */
NATIVE_FAR void message_draw_portrait_native(FarPointer message)
{
    int king = (int16_t)data_word(MESSAGE_TRIBE) > 7;
    FarPointer portrait = far_pointer_at(message, MESSAGE_PORTRAIT);
    AX = (uint16_t)(portrait.segment | portrait.offset);
    if (far_pointer_is_null(portrait) || (far_byte(message, MESSAGE_FLAGS_FIELD) & MESSAGE_NO_PORTRAIT))
        return;
    FarPointer sheet = far_pointer_at(portrait, PICTURE_SHEET);
    c_sprite_draw(1, far_word(portrait, PICTURE_X), SCREEN_SURFACE, far_word(portrait, PICTURE_Y), sheet);
    if (king && data_word(MESSAGE_KING_SHOWN) && (int16_t)data_word(MESSAGE_KING_ANIMATED) > 0) {
        FarPointer animation = far_pointer_at(far_pointer_at(portrait, PICTURE_NEXT), PICTURE_SHEET);
        c_sprite_draw(data_word(MESSAGE_KING_ANIMATED), far_word(portrait, PICTURE_X), SCREEN_SURFACE, far_word(portrait, PICTURE_Y), animation);
    }
}

/* ---- drawing ---- */

/* A rectangle filled with a colour; colour 7 with a background (MESSAGE_BACKGROUND): what is under
 * a transparent box, or the background's pattern. */
/* (The stack arguments 0, 1, 2 and 4 are not read. Returns what the drawing leaves in AX.) */
NATIVE_NEAR_POPPING(AX, DX, BX) uint16_t message_fill_rectangle_native(uint16_t x, uint16_t y, uint16_t width, uint16_t unused_0, uint16_t unused_1, uint16_t colour_2, uint16_t colour, uint16_t width_2, uint16_t origin_y, uint16_t origin_x, uint16_t height, Surface surface)
{
    uint16_t background = data_word(MESSAGE_BACKGROUND);
    if (background && (uint8_t)colour == 7) {
        if (data_word(MESSAGE_TRANSPARENT))
            return c_surface_copy_rectangle((int16_t)x, (int16_t)y, width, height, surface,
                                            surface_record(DS, BACKGROUND_SURFACE));
        return c_surface_blit_tiled(surface, surface_record(DS, background), (int16_t)x, (int16_t)y, (int16_t)width,
                                    (int16_t)height, (int16_t)origin_x, (int16_t)origin_y);
    }
    return c_fill_rectangle((int16_t)x, (int16_t)y, (int16_t)width, (uint16_t)((x & 0xff00) | (uint8_t)colour),
                            (int16_t)height, surface);
}

/* MESSAGE_COLORS from the pixels of the sprites 1 to 7 of TEXTCOLR.SS (drawn onto a surface of one
 * pixel on the stack, as the original; a transparent pixel keeps the one before), then the
 * palette set. */
NATIVE_FAR void message_load_colors_native(void)
{
    static const uint16_t colors[7] = {0x00, 0x02, 0x04, 0x06, 0x0e, 0x12, 0x10};
    uint16_t entry = SP;
    uint16_t frame = (uint16_t)(entry - 2);         /* the original's BP */
    SP = (uint16_t)(entry - 0x10);
    uint16_t surface = (uint16_t)(frame - 0xe), pixel = (uint16_t)(frame - 6);
    WW(SS, surface, 1);
    WW(SS, (uint16_t)(surface + 2), 1);
    WW(SS, (uint16_t)(surface + 4), pixel);
    WW(SS, (uint16_t)(surface + 6), SS);
    FarPointer sheet = c_sprite_sheet_load(0, MESSAGE_COLORS_SHEET_NAME);
    if (!far_pointer_is_null(sheet)) {
        for (int i = 0; i < 7; i++) {
            c_sprite_draw((uint16_t)(i + 1), 0, surface, 0, sheet);
            set_data_word((uint16_t)(MESSAGE_COLORS + colors[i]), RB(SS, pixel));
        }
        c_palette_set(far_pointer(VGA_MEMORY_SEGMENT, KEPT_PALETTE));
        c_memory_free(sheet);
    }
    SP = entry;
}

/* ---- the box ---- */

static void screen_surface_arguments(uint16_t *words)
{
    for (int i = 0; i < 4; i++)
        words[i] = data_word((uint16_t)(SCREEN_SURFACE + 2 * i));
}

static void outline(uint16_t left, uint16_t top, uint16_t right, uint16_t bottom, uint8_t colour)
{
    uint16_t s[4];
    screen_surface_arguments(s);
    c_draw_rectangle_outline(left, top, right, colour, bottom, surface_words(s[0], s[1], s[2], s[3]));
}

/* (surface_draw_horizontal_line or _vertical_line) */
static void line(uint16_t (*function)(int16_t, int16_t, int16_t, uint16_t, Surface), uint16_t ax, uint16_t dx,
                 uint16_t bx, uint8_t colour)
{
    uint16_t s[4];
    screen_surface_arguments(s);
    function((int16_t)ax, (int16_t)dx, (int16_t)bx, colour, surface_words(s[0], s[1], s[2], s[3]));
}

/* The box's frame (a black outline, a coloured one, a bevel) unless the message has no box, and
 * its inside filled (the pattern placed from the message's box, or from x, y without a message). */
/* (The result: what message_fill_rectangle leaves.) */
NATIVE_FAR uint16_t message_draw_frame_native(FarPointer message, int16_t x, int16_t y, int16_t width, int16_t height)
{
    int has_message = !far_pointer_is_null(message);
    uint16_t origin_x = (uint16_t)x, origin_y = (uint16_t)y, origin_width = (uint16_t)width;
    if (has_message) {
        origin_x = far_word(message, MESSAGE_BOX_X);
        origin_y = far_word(message, MESSAGE_BOX_Y);
        origin_width = far_word(message, MESSAGE_BOX_WIDTH);
    }
    int boxed = !(has_message && (far_byte(message, MESSAGE_FLAGS_FIELD) & MESSAGE_NO_BOX));
    if (boxed) {
        int16_t right = (int16_t)(x + width), bottom = (int16_t)(y + height);
        outline((uint16_t)x, (uint16_t)y, (uint16_t)(right - 1), (uint16_t)(bottom - 1), 0);
        outline((uint16_t)(x + 1), (uint16_t)(y + 1), (uint16_t)(right - 2), (uint16_t)(bottom - 2),
                data_byte(MESSAGE_COLORS + 8));
        line(c_surface_draw_vertical_line, (uint16_t)(x + 2), (uint16_t)(y + 2), (uint16_t)(bottom - 3),
             data_byte(MESSAGE_COLORS + 0xc));
        line(c_surface_draw_vertical_line, (uint16_t)(right - 3), (uint16_t)(y + 2), (uint16_t)(bottom - 3),
             data_byte(MESSAGE_COLORS + 0xa));
        line(c_surface_draw_horizontal_line, (uint16_t)(x + 2), (uint16_t)(right - 3), (uint16_t)(y + 2),
             data_byte(MESSAGE_COLORS + 0xa));
        line(c_surface_draw_horizontal_line, (uint16_t)(x + 2), (uint16_t)(right - 3), (uint16_t)(bottom - 3),
             data_byte(MESSAGE_COLORS + 0xc));
    }
    int16_t inset = 3;
    if (has_message)
        inset = (far_byte(message, MESSAGE_FLAGS_FIELD) & MESSAGE_NO_BOX) ? 0 : 3;
    uint16_t s[4];
    screen_surface_arguments(s);
    return c_message_fill_rectangle((uint16_t)(x + inset), (uint16_t)(y + inset), (uint16_t)(width - 2 * inset), 0, 0,
                                    data_byte(MESSAGE_COLORS + 2), data_byte(MESSAGE_COLORS + 0), origin_width, origin_y,
                                    origin_x, (uint16_t)(height - 2 * inset), surface_words(s[0], s[1], s[2], s[3]));
}

/* The message's icons, one under the other: AX also their texts, DX the area cleared first (and
 * the box shown on the screen after), BX the chosen one framed (without a mouse). */
static void draw_icons(FarPointer message, uint16_t texts, uint16_t clear, uint16_t show_choice)
{
    set_data_word(MESSAGE_HIGHLIGHT, 0);
    FarPointer first = far_pointer_at(message, MESSAGE_FIRST_ICON);
    AX = (uint16_t)(first.segment | first.offset);
    if (far_pointer_is_null(first))
        return;
    FarPointer last = first;
    while (!far_pointer_is_null(far_pointer_at(last, ICON_NEXT)))
        last = far_pointer_at(last, ICON_NEXT);
    uint16_t flags = far_word(message, MESSAGE_FLAGS_FIELD);
    uint16_t inset = (flags & MESSAGE_NO_BOX) ? 0 : 3;
    uint16_t top = (uint16_t)(inset + far_word(message, MESSAGE_BOX_Y));
    uint16_t left = (uint16_t)(inset + far_word(message, MESSAGE_BOX_X) + far_word(message, MESSAGE_ELEMENT_INDENT));
    uint16_t width;
    if (flags & MESSAGE_SMALL_ICONS)
        width = 0x10;
    else
        width = far_word(far_pointer_at(first, ICON_SHEET), (uint16_t)(far_word(first, ICON_SPRITE) * 12 + 0x3e));
    uint16_t height = (uint16_t)(far_word(last, ICON_BOTTOM) - far_word(first, ICON_TOP) + 1);
    uint16_t s[4];
    screen_surface_arguments(s);
    if (clear)
        c_message_fill_rectangle((uint16_t)(left - 1), (uint16_t)(far_word(first, ICON_TOP) + top - 1),
                                 (uint16_t)(width + 2), 0, 0, far_byte(message, MESSAGE_BOX_COLORS + 2),
                                 far_byte(message, MESSAGE_BOX_COLORS), far_word(message, MESSAGE_BOX_WIDTH),
                                 far_word(message, MESSAGE_BOX_Y), far_word(message, MESSAGE_BOX_X),
                                 (uint16_t)(height + 2), surface_words(s[0], s[1], s[2], s[3]));
    for (FarPointer icon = first; !far_pointer_is_null(icon); icon = far_pointer_at(icon, ICON_NEXT)) {
        uint16_t y = (uint16_t)(far_word(icon, ICON_TOP) + top);
        if (far_byte(message, MESSAGE_FLAGS_FIELD) & MESSAGE_SMALL_ICONS) {
            c_unit_draw(far_word(icon, ICON_SPRITE), 0, left, 0x64, 0x10, y);
        } else {
            FarPointer sheet = far_pointer_at(icon, ICON_SHEET);
            c_sprite_draw(far_word(icon, ICON_SPRITE), left, SCREEN_SURFACE, y, sheet);
        }
        FarPointer chosen = far_pointer_at(message, MESSAGE_SELECTED_ICON);
        if (chosen.offset == icon.offset && chosen.segment == icon.segment && show_choice &&
            (far_byte(message, MESSAGE_FLAGS_FIELD) & MESSAGE_NO_MOUSE) &&
            !far_pointer_is_null(far_pointer_at(message, MESSAGE_PICTURE))) {
            c_draw_rectangle_outline((uint16_t)(left - 1), (uint16_t)(y - 1), (uint16_t)(left + 0x10), 0xf, (uint16_t)(y + 0x10), surface_words(s[0], s[1], s[2], s[3]));
        }
        FarPointer text = far_pointer_at(icon, ICON_TEXT);
        if (texts && !far_pointer_is_null(text)) {
            uint16_t x = (uint16_t)(far_word(message, MESSAGE_FRAME_WIDTH) + far_word(message, MESSAGE_ICONS_WIDTH) +
                                    far_word(message, 0x32) + left);
            int16_t half_font = (int16_t)font_height(far_pointer_at(message, MESSAGE_TEXT_STYLE + STYLE_FONT)) >> 1;
            int16_t half_icon = (int16_t)(far_word(icon, ICON_BOTTOM) - far_word(icon, ICON_TOP)) >> 1;
            uint16_t text_y = (uint16_t)(half_icon - half_font + far_word(icon, ICON_TOP) + top);
            AX = draw_text(x, text_y, 0, text, far_pointer_add(message, MESSAGE_TEXT_STYLE));
        }
    }
    if (clear) {
        c_message_draw_help_hint(message);
        c_message_show_on_screen(message);
    }
}

NATIVE_NEAR_POPPING(AX, DX, BX) void message_draw_icons_native(uint16_t texts, uint16_t clear, uint16_t show_choice, FarPointer message)
{
    draw_icons(message, texts, clear, show_choice);
}

/* The icon chosen (framed when there is no mouse), the icons redrawn. */
NATIVE_FAR void message_select_icon_native(FarPointer message, FarPointer icon)
{
    set_far_pointer_at(message, MESSAGE_SELECTED_ICON, icon);
    draw_icons(message, 0, 1, 1);
}

/* The message's rectangle filled with the box's pattern (colours `colors` + 0 and + 2 of its
 * own), placed from its box. */
static void fill_in_box(FarPointer message, uint16_t x, uint16_t y, uint16_t width, uint16_t height,
                        uint16_t colors)
{
    uint16_t s[4];
    screen_surface_arguments(s);
    c_message_fill_rectangle(x, y, width, 0, 0, far_byte(message, (uint16_t)(colors + 2)), far_byte(message, colors),
                             far_word(message, MESSAGE_BOX_WIDTH), far_word(message, MESSAGE_BOX_Y),
                             far_word(message, MESSAGE_BOX_X), height, surface_words(s[0], s[1], s[2], s[3]));
}

static uint16_t message_font_height_of(FarPointer message)
{
    return font_height(far_pointer_at(message, MESSAGE_TEXT_STYLE + STYLE_FONT));
}

/* The message's elements, one per line: the chosen one on its own background, a separator (an
 * empty text) as a line, a check box's mark, a second column after a '|' aligned right. AX:
 * the whole list (cleared first, the box shown on the screen after). */
NATIVE_NEAR_POPPING(AX) void message_draw_elements_native(uint16_t whole, FarPointer message)
{
    FarPointer style = far_pointer_add(message, MESSAGE_TEXT_STYLE);
    uint16_t padding = far_word(message, MESSAGE_PADDING), indent = far_word(message, MESSAGE_ELEMENT_INDENT);
    uint16_t x = (uint16_t)(far_word(message, MESSAGE_ELEMENTS_X) + indent + padding);
    uint16_t y = far_word(message, MESSAGE_ELEMENTS_Y);
    uint16_t line_width = (uint16_t)(2 * (1 - indent) + far_word(message, MESSAGE_ELEMENTS_WIDTH));
    if (whole)
        fill_in_box(message, (uint16_t)(x - padding - 1), y, line_width,
                    (uint16_t)((message_font_height_of(message) + far_word(message, MESSAGE_FRAME_WIDTH)) *
                               far_word(message, MESSAGE_ELEMENT_COUNT)),
                    MESSAGE_BOX_COLORS);
    for (FarPointer element = far_pointer_at(message, MESSAGE_FIRST_ELEMENT); !far_pointer_is_null(element);
         element = far_pointer_at(element, ELEMENT_NEXT)) {
        set_data_word(MESSAGE_HIGHLIGHT, far_byte(element, ELEMENT_FLAGS) & ELEMENT_HIGHLIGHTED);
        FarPointer chosen = far_pointer_at(message, MESSAGE_SELECTED_ELEMENT);
        if (chosen.offset == element.offset && chosen.segment == element.segment)
            fill_in_box(message, (uint16_t)(x - padding - 1), y, line_width,
                        (uint16_t)(message_font_height_of(message) + 2), MESSAGE_BOX_COLORS + 4);
        FarPointer text = far_pointer_at(element, ELEMENT_TEXT);
        if (!far_byte(text, 0)) {
            uint16_t s[4];
            screen_surface_arguments(s);
            c_fill_rectangle((uint16_t)(x - padding), (uint16_t)(((int16_t)message_font_height_of(message) >> 1) + y), (uint16_t)(far_word(message, MESSAGE_ELEMENTS_WIDTH) - 2 * indent), far_byte(message, MESSAGE_TEXT_STYLE + STYLE_COLOR), 1, surface_words(s[0], s[1], s[2], s[3]));
        } else {
            if (far_byte(message, MESSAGE_FLAGS_FIELD) & MESSAGE_CHECK_BOXES)
                set_far_byte(text, 1, far_word(element, ELEMENT_VALUE) ? ']' : '[');
            uint16_t flags = far_word(element, ELEMENT_FLAGS);
            draw_text(x, (uint16_t)(y + 1), flags, text, style);
            for (uint16_t i = 0; far_byte(text, i); i++)
                if (far_byte(text, i) == '|') {
                    FarPointer column = far_pointer_add(text, (uint16_t)(i + 1));
                    uint16_t width = text_width(column, style);
                    AX = draw_text((uint16_t)(far_word(message, MESSAGE_ELEMENTS_WIDTH) - 2 * (indent + padding) -
                                              width + x),
                                   (uint16_t)(y + 1), flags, column, style);
                    break;
                }
        }
        y = (uint16_t)(y + message_font_height_of(message) + far_word(message, MESSAGE_FRAME_WIDTH));
    }
    AX = 0;     /* (as the original leaves it) */
    if (whole) {
        if ((int16_t)data_word(MESSAGE_TRIBE) < 0)
            c_message_draw_portrait(message);
        c_message_draw_help_hint(message);
        c_message_show_on_screen(message);
    }
}

/* The message's text fields: the label, a framed field with the text typed (and the cursor, while
 * there is room), the default text on its own background. AX: the box shown on the screen after. */
NATIVE_NEAR_POPPING(AX) void message_draw_text_fields_native(uint16_t show, FarPointer message)
{
    FarPointer style = far_pointer_add(message, MESSAGE_TEXT_STYLE);
    uint16_t entry = SP;
    uint16_t buffer = (uint16_t)(entry - 2 - 0x5c);     /* where the original has it */
    SP = (uint16_t)(entry - 2 - 0x6c - 6);
    set_data_word(MESSAGE_HIGHLIGHT, 0);
    uint16_t x = (uint16_t)(far_word(message, MESSAGE_ELEMENTS_X) + far_word(message, MESSAGE_ELEMENT_INDENT));
    uint16_t y = far_word(message, MESSAGE_ELEMENTS_Y);
    for (FarPointer field = far_pointer_at(message, MESSAGE_FIRST_FIELD); !far_pointer_is_null(field);
         field = far_pointer_at(field, FIELD_NEXT)) {
        far_string_copy(far_pointer(SS, buffer), far_pointer_at(field, FIELD_VALUE));
        if ((int16_t)far_string_length(far_pointer(SS, buffer)) < (int16_t)far_word(field, FIELD_LENGTH))
            far_string_append(far_pointer(SS, buffer), data_pointer(MESSAGE_FIELD_CURSOR));
        draw_text(x, (uint16_t)(y + 3), 0, far_pointer_at(field, FIELD_LABEL), style);
        uint16_t left = (uint16_t)(far_word(field, FIELD_LABEL_WIDTH) + x);
        uint16_t width = (uint16_t)(far_word(field, FIELD_WIDTH) + 6);
        uint16_t height = (uint16_t)(message_font_height_of(message) + 5);
        uint16_t s[4];
        screen_surface_arguments(s);
        c_draw_rectangle_outline(left, y, (uint16_t)(left + width - 1), far_byte(message, MESSAGE_TEXT_STYLE + STYLE_COLOR), (uint16_t)(height + y - 1), surface_words(s[0], s[1], s[2], s[3]));
        fill_in_box(message, (uint16_t)(left + 2), (uint16_t)(y + 2), (uint16_t)(width - 4), (uint16_t)(height - 4),
                    MESSAGE_BOX_COLORS);
        if (far_byte(field, FIELD_FLAGS) & FIELD_FILLED)
            fill_in_box(message, (uint16_t)(left + 2), (uint16_t)(y + 2),
                        (uint16_t)(text_width(far_pointer_at(field, FIELD_VALUE), style) + 2), (uint16_t)(height - 4),
                        MESSAGE_BOX_COLORS + 4);
        draw_text((uint16_t)(left + 3), (uint16_t)(y + 3), 0, far_pointer(SS, buffer), style);
    }
    AX = 0;
    SP = entry;
    if (show) {
        c_message_draw_help_hint(message);
        c_message_show_on_screen(message);
    }
}

/* The message's lines of text, their words wrapped to the box's width (a line marked "^" or
 * "^^" stands alone, "^^" centred), drawn when AX is set: the height they take. */
NATIVE_NEAR_POPPING(AX) uint16_t message_wrap_lines_native(uint16_t draw, FarPointer message)
{
    FarPointer style = far_pointer_add(message, MESSAGE_TEXT_STYLE);
    uint16_t entry = SP;
    uint16_t frame = (uint16_t)(entry - 2);         /* the original's BP: its buffers are there */
    FarPointer pending = far_pointer(SS, (uint16_t)(frame - 0x106)), word = far_pointer(SS, (uint16_t)(frame - 0x15e));
    SP = (uint16_t)(frame - 0x16a - 6);
    int16_t width = (int16_t)(far_word(message, MESSAGE_WIDTH) - 2 * far_word(message, MESSAGE_ELEMENT_INDENT));
    uint16_t y = far_word(message, MESSAGE_LINES_Y);
    uint16_t total = 0, used = 0;
    set_far_byte(pending, 0, 0);
#define NEXT_LINE()                                                                        \
    do {                                                                                   \
        uint16_t step = (uint16_t)(message_font_height_of(message) + 1);                   \
        total = (uint16_t)(total + step);                                                  \
        y = (uint16_t)(y + step);                                                          \
    } while (0)
#define DRAW_LINE(x, text) c_message_draw_line((x), y, (text), message)
    for (FarPointer line = far_pointer_at(message, MESSAGE_FIRST_LINE); !far_pointer_is_null(line);
         line = far_pointer_at(line, LINE_NEXT)) {
        FarPointer text = far_pointer_at(line, LINE_TEXT);
        if (far_byte(line, LINE_FLAGS) & 3) {
            if (far_byte(pending, 0)) {
                if (draw)
                    DRAW_LINE(0, pending);
                NEXT_LINE();
                set_far_byte(pending, 0, 0);
                used = 0;
            }
            if (draw) {
                uint16_t x = 0;
                if (far_byte(line, LINE_FLAGS) & 1)
                    x = (uint16_t)((width >> 1) - ((int16_t)text_width(text, style) >> 1));
                DRAW_LINE(x, text);
            }
            text = far_pointer_add(text, far_string_length(text));
            NEXT_LINE();
        }
        while (far_string_length(text)) {
            while (far_byte(text, 0) == ' ')
                text = far_pointer_add(text, 1);
            FarPointer space = far_pointer(0, 0);
            for (uint16_t i = 0; far_byte(text, i); i++)
                if (far_byte(text, i) == ' ') {
                    space = far_pointer_add(text, i);
                    break;
                }
            if (!far_pointer_is_null(space))
                set_far_byte(space, 0, 0);
            uint16_t length = far_string_length(text);
            set_far_byte(word, 0, 0);
            if (far_byte(pending, 0))
                far_string_append(word, data_pointer(MESSAGE_WORD_SPACE));
            far_string_append(word, text);
            uint16_t word_width = text_width(word, style);
            if ((int16_t)(far_word(style, STYLE_SPACING) + word_width + used) > width) {
                if (draw)
                    DRAW_LINE(0, pending);
                NEXT_LINE();
                while (far_byte(word, 0) == ' ')
                    far_string_copy(word, far_pointer_add(word, 1));
                set_far_byte(pending, 0, 0);
                used = 0;
            }
            far_string_append(pending, word);
            used = (uint16_t)(used + far_word(style, STYLE_SPACING) + word_width);
            if (!far_pointer_is_null(space))
                set_far_byte(space, 0, ' ');
            text = far_pointer_add(text, length);
        }
    }
    if (far_byte(pending, 0)) {
        if (draw)
            DRAW_LINE(0, pending);
        NEXT_LINE();
        set_far_byte(pending, 0, 0);
    }
#undef NEXT_LINE
#undef DRAW_LINE
    SP = entry;
    return total;
}

/* The whole message drawn on the screen surface and shown: laid out, its portrait (behind, or in
 * front for a negative MESSAGE_TRIBE), frame, icons, lines, elements, text fields and help hint.
 * 0, or 1 when it could not be laid out. */
NATIVE_FAR uint16_t message_draw_native(FarPointer message)
{
    uint16_t entry = SP;
    SP = (uint16_t)(entry - 2 - 0x5e);
    uint16_t failed = 1;
    if (!c_message_layout(message)) {
        set_data_word(MESSAGE_HIGHLIGHT, 0);
        uint16_t x = far_word(message, MESSAGE_BOX_X), y = far_word(message, MESSAGE_BOX_Y);
        uint16_t width = far_word(message, MESSAGE_BOX_WIDTH), height = far_word(message, MESSAGE_BOX_HEIGHT);
        if ((int16_t)data_word(MESSAGE_TRIBE) >= 0)
            c_message_draw_portrait(message);
        c_message_draw_frame(message, (int16_t)x, (int16_t)y, (int16_t)width, (int16_t)height);
        c_message_draw_icons(1, 0, 1, message);
        set_data_word(MESSAGE_HIGHLIGHT, 0);
        c_message_wrap_lines(1, message);
        c_message_draw_elements(0, message);
        c_message_draw_text_fields(0, message);
        if ((int16_t)data_word(MESSAGE_TRIBE) < 0)
            c_message_draw_portrait(message);
        c_message_draw_help_hint(message);
        c_message_show_on_screen(message);
        failed = 0;
    }
    SP = entry;
    return failed;
}

/* ---- the layout ---- */

/* Where the message's box and its parts go: its width the widest part's, its height the lines'
 * (message_wrap_lines), the choices', the text fields' and the icons' (a frame of 3 unless flag
 * 0x10, a help hint's line with MESSAGE_HELP_AVAILABLE), centred where the position is -1, kept
 * on the 320 x 200 screen; a portrait beside it (a tribe leader's on the left for the tribes 0, 3,
 * 5, 7 and the King, on the right for the others; an advisor's or a European's at the side its
 * sheet says), the box moved to make room. The parts' positions moved with the box. 1 when the
 * message has nothing to show, 0 otherwise. */
static uint16_t message_layout_body(FarPointer m)
{
#define W(field) ((int16_t)far_word(m, (field)))
#define SET(field, value) set_far_word(m, (field), (uint16_t)(value))
#define ADD(field, value) SET((field), W(field) + (value))
    int16_t wrapped = 0, choices = 0, fields = 0;
    if (W(8) != 0 && W(2) != 0) {
        SET(8, 0);
        SET(0x62, 0);
        SET(0x60, 0);
    }
    SET(0x10, W(0xc));
    SET(0x12, W(0xe));
    SET(0x14, 0);
    SET(0x16, W(0x4a) * 2 + W(0x46));
    int16_t frame = (far_byte(m, 0xa) & 0x10) ? 0 : 3;
    SET(0x2a, frame);
    SET(0x2c, frame + W(0x46));
    SET(0x24, frame);
    SET(0x26, frame + W(0x46));
    int16_t width = W(0x28);
    if (width < W(0x20))
        width = W(0x20);
    if (width < W(0x34))
        width = W(0x34);
    SET(0x28, width);
    SET(0x34, width);
    SET(0x20, width);
    if ((uint16_t)(W(2) + W(4) + W(6) + W(8)) == 0)
        return 1;
    int16_t icons_height = 0;
    if (far_word(m, 0x5e) | far_word(m, 0x5c)) {
        int16_t extra = (int16_t)(W(0x48) + W(0x2e) + W(0x30) + W(0x32));
        ADD(0x14, extra);
        ADD(0x2a, extra);
        ADD(0x24, extra);
        ADD(0x36, extra);
        for (FarPointer icon = far_pointer_at(m, 0x5c); !far_pointer_is_null(icon); icon = far_pointer_at(icon, 0x10))
            icons_height = (int16_t)far_word(icon, 2);
    }
    if (far_word(m, 0x5a) | far_word(m, 0x58)) {
        wrapped = (int16_t)c_message_wrap_lines(0, m);
        ADD(0x26, W(0x46) + wrapped);
        ADD(0x38, W(0x46) + wrapped);
    }
    if (far_word(m, 0x56) | far_word(m, 0x54)) {
        int16_t height = (int16_t)c_message_font_height(far_pointer_at(m, 0x80));
        choices = (int16_t)((height + W(0x46)) * W(2));
    }
    if (far_word(m, 0x62) | far_word(m, 0x60)) {
        int16_t height = (int16_t)c_message_font_height(far_pointer_at(m, 0x80));
        fields = (int16_t)((height + W(0x46) + 5) * W(8));
    }
    int16_t texts = (int16_t)(fields + choices + wrapped);
    if (texts != 0)
        texts = (int16_t)(texts + W(0x46));
    int16_t frames = (int16_t)(((far_byte(m, 0xa) & 0x10) ? 0 : 3) * 2);
    ADD(0x16, frames + (icons_height >= texts ? icons_height : texts));
    ADD(0x14, frames + W(0x20));
    if (data_word(MESSAGE_HELP_AVAILABLE)) {
        if (far_word(m, 0x80) == data_word(TINY_FONT) && far_word(m, 0x82) == data_word(TINY_FONT + 2))
            ADD(0x16, 6);
        else
            ADD(0x16, 3);
    }
    if (W(0x10) == -1)
        SET(0x10, 0xa0 - (W(0x14) >> 1));
    if (W(0x12) == -1)
        SET(0x12, 0x64 - (W(0x16) >> 1));
    int16_t bottom = (int16_t)(W(0x16) + W(0x12)), right = (int16_t)(W(0x14) + W(0x10));
    if (right > 0x140)
        ADD(0x10, -(right - 0x140));
    if (bottom > 0xc8)
        ADD(0x12, 0xc8 - bottom);
    if (W(0x10) < 0 || W(0x12) < 0) {
        int16_t x = W(0x10), y = W(0x12);
        c_error_report(0xffaf, 2, 0x29, y, x);
    }
    SET(0x18, W(0x10));
    SET(0x1a, W(0x12));
    SET(0x1c, W(0x14));
    SET(0x1e, W(0x16));
    if (far_word(m, 0x6a) | far_word(m, 0x68)) {
        FarPointer portrait = far_pointer_at(m, 0x68);
        if ((int16_t)data_word(MESSAGE_TRIBE) >= 0) {
            FarPointer sheet = far_pointer_at(portrait, 0xc);
            int16_t portrait_height = (int16_t)(far_word(sheet, 0x4c) + 3), overflow = -3;
            int16_t portrait_width = (int16_t)(far_word(sheet, 0x4a) + 3);
            int16_t total = (int16_t)(W(0x14) + portrait_width + 3);
            if (total > 0x140) {
                overflow = (int16_t)(total - 0x143);
                total = 0x140;
            }
            int16_t tribe = (int16_t)data_word(MESSAGE_TRIBE);
            int left = tribe == 0 || tribe == 3 || tribe == 5 || tribe == 7 || tribe == 8;
            SET(0x1c, total);
            int16_t x = (int16_t)(0xa0 - (total >> 1));
            SET(0x18, x);
            if (left) {
                set_far_word(portrait, 4, (uint16_t)(x));
                SET(0x10, x - overflow + portrait_width);
            } else {
                SET(0x10, x);
                set_far_word(portrait, 4, (uint16_t)(x + W(0x14) - overflow));
            }
            int16_t y = (int16_t)(0x64 - (portrait_height >> 1));
            set_far_word(portrait, 0, (uint16_t)(y));
            int16_t top = y <= W(0x12) ? y : W(0x12);
            SET(0x1a, top);
            int16_t lowest = (int16_t)(y + portrait_height - 1);
            if (lowest < bottom)
                lowest = bottom;
            SET(0x1e, lowest - top + 1);
        }
        if ((int16_t)data_word(MESSAGE_ADVISOR) >= 0 || (int16_t)data_word(MESSAGE_EUROPEAN) >= 0) {
            FarPointer sheet = far_pointer_at(portrait, 0xc);
            int16_t portrait_width = (int16_t)far_word(sheet, 0x4a), portrait_height = (int16_t)far_word(sheet, 0x4c);
            int16_t lift = (int16_t)far_word(sheet, 0x10), side = (int16_t)far_word(sheet, 0x12);
            int16_t inset = (int16_t)far_word(sheet, 0x14);
            int16_t height = (int16_t)(portrait_height - (lift <= portrait_height ? lift : portrait_height) + W(0x16));
            if (height >= 0xc8)
                set_far_byte(m, 0xa, (uint8_t)(far_byte(m, 0xa) | 0x40));
            else {
                int16_t y = (int16_t)(0x64 - (height >> 1));
                set_far_word(portrait, 0, (uint16_t)(y));
                SET(0x1a, y);
                SET(0x1e, height >= portrait_height ? height : portrait_height);
                SET(0x12, y - lift + portrait_height);
                if (side == 0 || side == 2) {
                    int16_t total = (int16_t)(W(0x14) - inset + portrait_width);
                    if (total > 0x140) {
                        inset = (int16_t)(inset + total - 0x140);
                        total = 0x140;
                    }
                    int16_t x = (int16_t)(0xa0 - (total >> 1));
                    if (side == 0) {
                        set_far_word(portrait, 4, (uint16_t)(x));
                        SET(0x18, x);
                        SET(0x1c, total);
                        SET(0x10, x - inset + portrait_width);
                    } else {
                        SET(0x10, x);
                        SET(0x18, x);
                        SET(0x1c, total);
                        set_far_word(portrait, 4, (uint16_t)(x + W(0x14) - inset));
                    }
                } else if (side == 1) {
                    int16_t x = (int16_t)(0xa0 - (portrait_width >> 1));
                    set_far_word(portrait, 4, (uint16_t)(x));
                    int16_t left = W(0x10) <= x ? W(0x10) : x;
                    SET(0x18, left);
                    int16_t far_right = (int16_t)(x + portrait_width - 1);
                    if (far_right < right)
                        far_right = right;
                    SET(0x1c, far_right - left + 1);
                }
            }
        }
    }
    int16_t x = W(0x10), y = W(0x12);
    ADD(0x24, x);
    ADD(0x26, y);
    ADD(0x2a, x);
    ADD(0x2c, y);
    ADD(0x36, x);
    ADD(0x38, y);
#undef W
#undef SET
#undef ADD
    return 0;
}

/* (In the original's frame, as the original makes it.) */
NATIVE_NEAR_POPPING() uint16_t message_layout_native(FarPointer message)
{
    PUSH(BP);
    BP = SP;
    SP = (uint16_t)(SP - 0x2c);
    PUSH(SI);
    uint16_t result = message_layout_body(message);
    SI = POP();
    SP = BP;
    BP = POP();
    return result;
}

/* ---- loading a message from a text file ---- */

/* The number after a directive: from the first digit (MS C's _ctype, by signed char). */
static uint16_t directive_number(uint16_t text)
{
    while (data_byte(text) && !(data_byte((uint16_t)(CTYPE_CLASSES + (int8_t)data_byte(text))) & CTYPE_NUMERAL))
        text++;
    return (uint16_t)c_crt_atoi(text);
}

/* The section's lines read into a new message (message_create with MESSAGE_ARENA_SIZE and
 * MESSAGE_FONT): the lines of text after @TEXT (the first ones), the choices after @OPTIONS or
 * @PROMPT (text fields while MESSAGE_INPUT_MODE), each expanded (message_expand_text); a blank line
 * moves on (text, choices, the end), as does another section. The directives: @SMALLFONT, @X=,
 * @Y=, @WIDTH=, @LENGTH= (a field's characters, unless set), @CHECKBOX (the choices are check
 * boxes, unticked), @DEFAULT= (the choice selected, unless given in DX; a field's text). The
 * section's name kept (MESSAGE_SECTION_LOADED). The message, or null (no portrait then). */
static FarPointer message_load_body(void)
{
    enum { DEFAULT_CHOICE = 0x16a, CHOICE_ID = 0x162, DEFAULT_TEXT = 0x160, LINE = 0x110, ELEMENT = 0x166,
           FIELD = 8 };
    uint16_t section = RW(SS, (uint16_t)(BP - 0x16c)), file = RW(SS, (uint16_t)(BP - 0x16e));
    int16_t part = 1;
    WW(SS, (uint16_t)(BP - CHOICE_ID), 1);
    int checkbox = 0;
    FarPointer message = far_pointer(0, 0);
    c_crt_strcpy(MESSAGE_SECTION_LOADED, section);
    if (c_text_file_open_section(file, section) == 0) {
        message = c_message_create(data_word(MESSAGE_ARENA_SIZE), data_far_pointer(MESSAGE_FONT));
    }
    uint16_t line = (uint16_t)(BP - LINE), default_text = (uint16_t)(BP - DEFAULT_TEXT);
    if (!far_pointer_is_null(message)) {
        if (data_word(MESSAGE_INPUT_MODE) && data_word(MESSAGE_INPUT_DEFAULT))
            c_crt_strcpy(default_text, data_word(MESSAGE_INPUT_DEFAULT));
        do {
            uint16_t text = c_text_file_read_line();
            if (c_crt_strlen(text) == 0) {
                part++;
                continue;
            }
            if (data_byte(text) == '@') {
                c_crt_strupr(text);
                uint16_t word = (uint16_t)(text + 1);
                if (c_crt_strcmp(word, MESSAGE_DIRECTIVE_OPTIONS) == 0 ||
                    c_crt_strcmp(word, MESSAGE_DIRECTIVE_PROMPT) == 0)
                    part = 2;
                else if (c_crt_strcmp(word, MESSAGE_DIRECTIVE_TEXT) == 0)
                    part = 1;
                else if (c_crt_strcmp(word, MESSAGE_DIRECTIVE_SMALL_FONT) == 0) {
                    set_far_word(message, 0x80, data_word(TINY_FONT));
                    set_far_word(message, 0x82, data_word(TINY_FONT + 2));
                } else if (c_crt_strncmp(word, MESSAGE_DIRECTIVE_Y, 1) == 0)
                    set_far_word(message, 0xe, directive_number(word));
                else if (c_crt_strncmp(word, MESSAGE_DIRECTIVE_X, 1) == 0)
                    set_far_word(message, 0xc, directive_number(word));
                else if (c_crt_strncmp(word, MESSAGE_DIRECTIVE_WIDTH, 5) == 0) {
                    uint16_t width = directive_number(word);
                    WW(SS, (uint16_t)(BP - 2), width);
                    c_message_set_width(message, width);
                } else if (c_crt_strnicmp(word, MESSAGE_DIRECTIVE_LENGTH, 6) == 0) {
                    uint16_t at = word;
                    while (data_byte(at) && !(data_byte((uint16_t)(CTYPE_CLASSES + (int8_t)data_byte(at))) & CTYPE_NUMERAL))
                        at++;
                    if (data_word(MESSAGE_INPUT_LENGTH) == 0)
                        set_data_word(MESSAGE_INPUT_LENGTH, c_crt_atoi(at));
                } else if (c_crt_strncmp(word, MESSAGE_DIRECTIVE_CHECKBOX, 7) == 0) {
                    checkbox = 1;
                    set_far_byte(message, 0xa, (uint8_t)(far_byte(message, 0xa) | 5));
                } else if (c_crt_strncmp(word, MESSAGE_DIRECTIVE_DEFAULT, 7) == 0) {
                    uint16_t at = word;
                    if (data_word(MESSAGE_INPUT_MODE)) {
                        while (data_byte(at) && data_byte(at) != '=')
                            at++;
                        if (data_word(MESSAGE_INPUT_DEFAULT) == 0) {
                            if (data_byte(at))
                                at++;
                            c_crt_strcpy(default_text, at);
                        }
                    } else {
                        while (data_byte(at) && !(data_byte((uint16_t)(CTYPE_CLASSES + (int8_t)data_byte(at))) & CTYPE_NUMERAL))
                            at++;
                        if (RW(SS, (uint16_t)(BP - DEFAULT_CHOICE)) == 0)
                            WW(SS, (uint16_t)(BP - DEFAULT_CHOICE), (uint16_t)c_crt_atoi(at));
                    }
                } else
                    part = 3;
                continue;
            }
            if (part == 1) {
                c_message_expand_text(text, line);
                c_message_add_line(message, far_pointer(SS, line));
            } else if (part == 2) {
                if (data_word(MESSAGE_INPUT_MODE)) {
                    if (data_word(MESSAGE_INPUT_LENGTH) == 0)
                        set_data_word(MESSAGE_INPUT_LENGTH, 5);
                    c_message_expand_text(text, line);
                    FarPointer field = c_message_add_text_field(message, far_pointer(SS, line),
                                                                far_pointer(SS, default_text),
                                                                data_word(MESSAGE_INPUT_LENGTH));
                    WW(SS, (uint16_t)(BP - FIELD), field.offset);
                    WW(SS, (uint16_t)(BP - FIELD + 2), field.segment);
                } else {
                    c_message_expand_text(text, line);
                    uint16_t id = RW(SS, (uint16_t)(BP - CHOICE_ID));
                    FarPointer element = c_message_add_element(message, far_pointer(SS, line), id);
                    WW(SS, (uint16_t)(BP - ELEMENT), element.offset);
                    WW(SS, (uint16_t)(BP - ELEMENT + 2), element.segment);
                    if (checkbox)
                        set_far_word(element, ELEMENT_VALUE, 0);
                    if (id == RW(SS, (uint16_t)(BP - DEFAULT_CHOICE))) {
                        set_far_word(message, MESSAGE_SELECTED_ELEMENT, element.offset);
                        set_far_word(message, MESSAGE_SELECTED_ELEMENT + 2, element.segment);
                    }
                    WW(SS, (uint16_t)(BP - CHOICE_ID), (uint16_t)(id + 1));
                }
            }
        } while (part < 3);
    }
    if (far_pointer_is_null(message)) {
        set_data_word(MESSAGE_ADVISOR, 0xffff);
        set_data_word(MESSAGE_TRIBE, 0xffff);
        set_data_word(MESSAGE_EUROPEAN, 0xffff);
        set_data_word(MESSAGE_HELP_AVAILABLE, 0);
    }
    return message;
}

/* (In the original's frame, as the original makes it: its arguments kept there.) */
NATIVE_FAR_REGISTERS(AX, BX, DX) FarPointer message_load_native(uint16_t section, uint16_t file, uint16_t default_choice)
{
    PUSH(BP);
    BP = SP;
    SP = (uint16_t)(SP - 0x168);
    PUSH(default_choice);
    PUSH(section);
    PUSH(file);
    PUSH(DI);
    PUSH(SI);
    FarPointer message = message_load_body();
    SI = POP();
    DI = POP();
    SP = BP;
    BP = POP();
    return message;
}

/* ---- running a message ---- */

enum {
    MESSAGE_RESULT = 0x00,          /* word: the choice's id, -1 (Escape), 0 */
    MESSAGE_CLICK_ENDS = 0x01,      /* (a MESSAGE_FLAGS_FIELD flag) a click with no choice selected ends it */
    MESSAGE_UNSAVED = 0x08,         /*   the screen under it is not saved and put back */
    RUN_KEY_BACKSPACE = 0x08, RUN_KEY_ENTER = 0x0d, RUN_KEY_ESCAPE = 0x1b, RUN_KEY_SPACE = 0x20,
    RUN_KEY_F1 = 0x13b, RUN_KEY_UP = 0x148, RUN_KEY_DOWN = 0x150, RUN_KEY_DELETE = 0x153,
    RUN_TYPED_CLASSES = 0x57,       /* CTYPE_CLASSES: the characters a text field takes */
    RUN_TIME_OUT_TICKS = 0x78,      /* WAIT_TIMES_OUT: the box ends after these */
    RUN_KING_FRAME_TICKS = 10,      /* the king's animation: a frame each */
    /* A unit's orders: in a box of small icons an icon's sprite word is a unit's index; choosing a
     * unit with orders clears them (and the box goes on). */
    RUN_UNIT_ORDERS = UNITS + UNIT_ORDERS,
    /* message_run's frame (enter 38h, push si): the locals passed by address or read before they
     * are set, by their offsets below BP */
    RUN_FRAME = 0x38,
    RUN_ANIMATION = 0x1e,           /* far pointer: the portrait's next picture (the king's animation) */
    RUN_SAVED_AREA = 0x18,          /* word: surface_save_area's result */
    RUN_TYPED = 0x1a,               /* chars: the character typed, as a string */
};

#define RUN_SURFACE_WORDS(record) data_word(record), data_word((uint16_t)((record) + 2)), \
    data_word((uint16_t)((record) + 4)), data_word((uint16_t)((record) + 6))

static void select_icon(FarPointer message, FarPointer icon)
{
    c_message_select_icon(message, icon);
}

/* The selected small icon's unit, if it has orders: they are cleared and it is selected again (1);
 * 0 otherwise. */
static int clear_unit_orders(FarPointer message)
{
    FarPointer icon = far_pointer_at(message, MESSAGE_SELECTED_ICON);
    uint16_t orders = (uint16_t)(RUN_UNIT_ORDERS + far_word(icon, ICON_SPRITE) * UNIT_SIZE);
    if (!data_byte(orders))
        return 0;
    set_data_byte(orders, 0);
    select_icon(message, icon);
    return 1;
}

/* A key for the first text field: Backspace, Delete (a default text cleared), a character appended
 * while there is room (a default text replaced), Enter, Escape, F1 with help. Whether the box goes
 * on. */
static int field_key(FarPointer message, uint16_t key)
{
    FarPointer field = far_pointer_at(message, MESSAGE_FIRST_FIELD);
    FarPointer value = far_pointer_at(field, FIELD_VALUE);
    switch (key) {
    case RUN_KEY_BACKSPACE:
        if (c_crt_far_strlen(value)) {
            uint16_t length = c_crt_far_strlen(value);
            set_far_byte(value, (uint16_t)(length - 1), 0);
        }
        set_far_byte(field, FIELD_FLAGS, (uint8_t)(far_byte(field, FIELD_FLAGS) & ~FIELD_FILLED));
        break;
    case RUN_KEY_ENTER:
        return 0;
    case RUN_KEY_ESCAPE:
        set_far_word(message, MESSAGE_RESULT, 0xffff);
        return 0;
    case RUN_KEY_F1:
        if (!data_word(MESSAGE_HELP_AVAILABLE))
            return 1;
        set_data_word(MESSAGE_HELP_REQUESTED, 1);
        return 0;
    case RUN_KEY_DELETE:
        if (!(far_byte(field, FIELD_FLAGS) & FIELD_FILLED))
            return 1;
        set_far_byte(value, 0, 0);
        set_far_byte(field, FIELD_FLAGS, (uint8_t)(far_byte(field, FIELD_FLAGS) & ~FIELD_FILLED));
        break;
    default:
        if ((int16_t)key >= 0x100 || !(data_byte((uint16_t)(CTYPE_CLASSES + key)) & RUN_TYPED_CLASSES))
            return 1;
        if (far_byte(field, FIELD_FLAGS) & FIELD_FILLED) {
            set_far_byte(value, 0, 0);
            set_far_byte(field, FIELD_FLAGS, (uint8_t)(far_byte(field, FIELD_FLAGS) & ~FIELD_FILLED));
        }
        set_local_word(RUN_TYPED, (uint8_t)key);
        if (c_crt_far_strlen(value) < far_word(field, FIELD_LENGTH))
            c_crt_far_strcat(value, far_pointer(SS, (uint16_t)(BP - RUN_TYPED)));
        break;
    }
    c_message_draw_text_fields(1, message);
    return 1;
}

/* A key in a box of icons: Escape, Up and Down (round), another key chooses the selected icon (in
 * a box of small icons a unit with orders has them cleared instead). The keyboard's use is noted
 * (MESSAGE_NO_MOUSE). Whether the box goes on. */
static int icon_key(FarPointer message, uint16_t key)
{
    if (key == RUN_KEY_ESCAPE) {
        set_far_word(message, MESSAGE_RESULT, 0xffff);
        return 0;
    }
    set_far_byte(message, MESSAGE_FLAGS_FIELD, (uint8_t)(far_byte(message, MESSAGE_FLAGS_FIELD) | MESSAGE_NO_MOUSE));
    FarPointer first = far_pointer_at(message, MESSAGE_FIRST_ICON);
    FarPointer selected = far_pointer_at(message, MESSAGE_SELECTED_ICON);
    if (key == RUN_KEY_DOWN || key == RUN_KEY_UP) {
        if (far_pointer_is_null(first))
            return 1;
        FarPointer icon = first;
        if (key == RUN_KEY_DOWN) {
            if (!far_pointer_is_null(selected) && !far_pointer_is_null(far_pointer_at(selected, ICON_NEXT)))
                icon = far_pointer_at(selected, ICON_NEXT);
        } else if (far_pointer_is_null(selected) || (first.offset == selected.offset && first.segment == selected.segment)) {
            /* the last */
            while (!far_pointer_is_null(far_pointer_at(icon, ICON_NEXT)))
                icon = far_pointer_at(icon, ICON_NEXT);
        } else {
            /* the one before the selected */
            for (;;) {
                FarPointer next = far_pointer_at(icon, ICON_NEXT);
                if (next.offset == selected.offset && next.segment == selected.segment)
                    break;
                icon = next;
            }
        }
        select_icon(message, icon);
        return 1;
    }
    if (far_pointer_is_null(selected) || !(far_byte(message, MESSAGE_FLAGS_FIELD) & MESSAGE_SMALL_ICONS))
        return 0;
    return clear_unit_orders(message);
}

/* The selected element: the next or previous one, round, past the disabled ones (two rounds at
 * most). */
static void select_next_element(FarPointer message, uint16_t link, uint16_t end)
{
    int rounds = 0;
    do {
        FarPointer selected = far_pointer_at(message, MESSAGE_SELECTED_ELEMENT);
        if (!far_pointer_is_null(selected))
            set_far_pointer_at(message, MESSAGE_SELECTED_ELEMENT, far_pointer_at(selected, link));
        if (far_pointer_is_null(far_pointer_at(message, MESSAGE_SELECTED_ELEMENT))) {
            set_far_pointer_at(message, MESSAGE_SELECTED_ELEMENT, far_pointer_at(message, end));
            rounds++;
        }
    } while ((far_byte(far_pointer_at(message, MESSAGE_SELECTED_ELEMENT), ELEMENT_FLAGS) & ELEMENT_DISABLED) &&
             rounds < 2);
}

static void toggle_value(FarPointer element)
{
    set_far_word(element, ELEMENT_VALUE, far_word(element, ELEMENT_VALUE) == 0);
}

/* A key in a box of elements (letters upper case): Escape; Up and Down; Space, Enter and F1 (with
 * help) choose the selected element (in a box of check boxes Enter ends it, the others tick); an
 * element's hotkey selects it and chooses (or ticks) it. *changed: the elements are to be drawn
 * again. Whether the box goes on. */
static int element_key(FarPointer message, uint16_t key, int *changed)
{
    int check_boxes = (far_byte(message, MESSAGE_FLAGS_FIELD) & MESSAGE_CHECK_BOXES) != 0;
    FarPointer selected = far_pointer_at(message, MESSAGE_SELECTED_ELEMENT);
    switch (key) {
    case RUN_KEY_ESCAPE:
        set_far_word(message, MESSAGE_RESULT, 0xffff);
        return 0;
    case RUN_KEY_DOWN:
        select_next_element(message, ELEMENT_NEXT, MESSAGE_FIRST_ELEMENT);
        *changed = 1;
        return 1;
    case RUN_KEY_UP:
        select_next_element(message, ELEMENT_PREVIOUS, MESSAGE_LAST_ELEMENT);
        *changed = 1;
        return 1;
    case RUN_KEY_SPACE:
    case RUN_KEY_ENTER:
    case RUN_KEY_F1:
        if (far_pointer_is_null(selected))
            return 1;
        if (check_boxes) {
            *changed = 1;
            if (key == RUN_KEY_ENTER)
                return 0;
            toggle_value(selected);
            return 1;
        }
        if (key == RUN_KEY_F1 && !data_word(MESSAGE_HELP_AVAILABLE))
            return 1;
        set_far_word(message, MESSAGE_RESULT, far_word(selected, ELEMENT_ID));
        if (key == RUN_KEY_F1)
            set_data_word(MESSAGE_HELP_REQUESTED, 1);
        return 0;
    }
    FarPointer element = far_pointer_at(message, MESSAGE_FIRST_ELEMENT);
    while (!far_pointer_is_null(element) && far_word(element, ELEMENT_HOTKEY) != key)
        element = far_pointer_at(element, ELEMENT_NEXT);
    if (far_pointer_is_null(element))
        return 1;
    set_far_pointer_at(message, MESSAGE_SELECTED_ELEMENT, element);
    *changed = 1;
    if (!check_boxes)
        return 0;
    toggle_value(element);
    return 1;
}

/* The mouse moved or clicked: outside the box, nothing selected; over an element (not disabled) or
 * an icon, it is selected (*changed: an element). 1 when it is in the box but on no element or
 * icon of a box that has them. */
static int run_mouse_over(FarPointer message, uint16_t line_height, int *changed)
{
    int16_t x = (int16_t)data_word(MOUSE_X), y = (int16_t)data_word(MOUSE_Y);
    int16_t box_x = (int16_t)far_word(message, MESSAGE_BOX_X), box_y = (int16_t)far_word(message, MESSAGE_BOX_Y);
    if (box_x > x || box_y > y || (int16_t)(far_word(message, MESSAGE_BOX_WIDTH) + box_x) <= x ||
        (int16_t)(far_word(message, MESSAGE_BOX_HEIGHT) + box_y) <= y) {
        *changed = 1;
        set_far_long(message, MESSAGE_SELECTED_ELEMENT, 0);
        select_icon(message, far_pointer(0, 0));
        return 0;
    }
    FarPointer element = far_pointer_at(message, MESSAGE_FIRST_ELEMENT);
    if (!far_pointer_is_null(element)) {
        int16_t top = (int16_t)far_word(message, MESSAGE_ELEMENTS_Y);
        for (; !far_pointer_is_null(element); element = far_pointer_at(element, ELEMENT_NEXT)) {
            int found = (int16_t)(top - 1) <= y && (int16_t)(line_height + top - 1) > y &&
                        !(far_byte(element, ELEMENT_FLAGS) & ELEMENT_DISABLED);
            if (found) {
                set_far_pointer_at(message, MESSAGE_SELECTED_ELEMENT, element);
                *changed = 1;
                return 0;
            }
            top = (int16_t)(top + line_height);
        }
        return 1;
    }
    FarPointer icon = far_pointer_at(message, MESSAGE_FIRST_ICON);
    if (far_pointer_is_null(icon))
        return 0;
    for (; !far_pointer_is_null(icon); icon = far_pointer_at(icon, ICON_NEXT)) {
        int16_t frame = (far_byte(message, MESSAGE_FLAGS_FIELD) & MESSAGE_NO_BOX) ? 0 : 3;
        int16_t base = (int16_t)(frame + (int16_t)far_word(message, MESSAGE_BOX_Y));
        if ((int16_t)(base + (int16_t)far_word(icon, ICON_TOP)) <= y &&
            (int16_t)(base + (int16_t)far_word(icon, ICON_BOTTOM)) > y) {
            select_icon(message, icon);
            return 0;
        }
    }
    return 1;
}

/* message_run: the box shown (its portrait loaded, the screen under it saved unless
 * MESSAGE_UNSAVED), then the keys and the mouse until a choice is made (Escape: -1), the king's
 * portrait animated meanwhile; then the screen put back and the portrait freed. Check boxes start
 * from MESSAGE_FLAGS and end in it; the first text field's text is left at MESSAGE_INPUT_TEXT.
 * The portraits asked for (MESSAGE_TRIBE ...) and MESSAGE_HELP_AVAILABLE are reset. A box shown
 * later (MESSAGE_LATER) is only drawn. The result: MESSAGE_RESULT.
 * Run with the machine state of message_run's call; its return (retf 4: it removes its argument)
 * is left to the caller. */
void message_run_body(void)
{
    PUSH(BP);
    BP = SP;
    SP = (uint16_t)(SP - RUN_FRAME);
    PUSH(SI);
    FarPointer message = far_pointer(RW(SS, (uint16_t)(BP + 8)), RW(SS, (uint16_t)(BP + 6)));
    int redraw = 1, changed = 0;
    int king = (int16_t)data_word(MESSAGE_TRIBE) > 7;
    set_data_word(MESSAGE_HELP_REQUESTED, 0);
    set_data_word(MESSAGE_TRANSPARENT, (far_byte(message, MESSAGE_FLAGS_FIELD) & MESSAGE_NO_BOX) ? 1 : 0);
    set_data_word(MESSAGE_HIGHLIGHT, 0);
    c_text_file_close();
    while (c_key_available())
        c_key_read();
    if (far_byte(message, MESSAGE_FLAGS_FIELD) & MESSAGE_CHECK_BOXES)
        for (int16_t i = 0; i < (int16_t)far_word(message, MESSAGE_ELEMENT_COUNT); i++)
            c_message_element_set_value(message, (uint16_t)(i + 1), (uint16_t)((1u << (i & 0x1f)) & data_word(MESSAGE_FLAGS)));
    set_far_word(message, MESSAGE_RESULT, 0);
    uint16_t line_height = (uint16_t)(c_message_font_height(far_pointer_at(message, MESSAGE_TEXT_STYLE + STYLE_FONT)) +
                                      far_word(message, MESSAGE_FRAME_WIDTH));
    if ((int16_t)data_word(MESSAGE_TRIBE) >= 0)
        c_message_set_tribe_leader_portrait(message);
    if ((int16_t)data_word(MESSAGE_ADVISOR) >= 0)
        c_message_set_advisor_portrait(message);
    if ((int16_t)data_word(MESSAGE_EUROPEAN) >= 0)
        c_message_set_european_portrait(message);
    c_message_load_portrait(message);
    FarPointer portrait = far_pointer_at(message, MESSAGE_PORTRAIT);
    if (!far_pointer_is_null(portrait)) {
        /* (without a portrait the original reads whatever is in its frame there) */
        set_local_word(RUN_ANIMATION, far_word(portrait, PICTURE_NEXT));
        set_local_word(RUN_ANIMATION - 2, far_word(portrait, PICTURE_NEXT + 2));
    }
    if (c_message_layout(message))
        goto end;
    if (data_word(MESSAGE_KING_SHOWN)) {
        /* the screen kept on the background surface (the king's animation is drawn over it) */
        c_surface_copy_rectangle(0, 0, 0x140, 0xc8, surface_record(DS, BACKGROUND_SURFACE), surface_record(DS, SCREEN_SURFACE));
    }
    if (!(far_byte(message, MESSAGE_FLAGS_FIELD) & MESSAGE_UNSAVED)) {
        DX = 0xffff;    /* (as the original's call has it) */
        set_local_word(RUN_SAVED_AREA,
                       c_surface_save_area(-8, SCREEN_SURFACE, (int16_t)far_word(message, MESSAGE_SCREEN_HEIGHT),
                                           (int16_t)far_word(message, MESSAGE_SCREEN_WIDTH),
                                           (int16_t)far_word(message, MESSAGE_SCREEN_Y),
                                           (int16_t)far_word(message, MESSAGE_SCREEN_X)));
    }
    int running = 1;
    uint32_t start = clock_now();
    c_mouse_reset_events();
    if (data_word(MESSAGE_GAME_STYLE)) {
        uint16_t cycling = data_word(PALETTE_CYCLING);
        set_data_word(PALETTE_CYCLING, 0);
        c_palette_set(far_pointer(VGA_MEMORY_SEGMENT, KEPT_PALETTE));
        set_data_word(PALETTE_CYCLING, cycling);
    }
    if (far_byte(message, MESSAGE_FLAGS_FIELD) & MESSAGE_LATER) {
        c_message_draw(message);
        goto end;
    }
    do {
        c_music_update();
        AX = 0;
        c_mouse_poll();
        int off_choices = 0;
        if (data_word(MOUSE_ACTIVE) && data_word(MOUSE_CHANGED))
            off_choices = run_mouse_over(message, line_height, &changed);
        if (running && c_key_available()) {
            uint16_t key = c_key_read();
            if (!far_pointer_is_null(far_pointer_at(message, MESSAGE_FIRST_FIELD))) {
                running = field_key(message, key);
            } else {
                if ((int16_t)key < 0x100 && (data_byte((uint16_t)(CTYPE_CLASSES + key)) & CTYPE_LOWER))
                    key = (uint16_t)(key - 0x20);
                if (far_pointer_is_null(far_pointer_at(message, MESSAGE_FIRST_ELEMENT)))
                    running = icon_key(message, key);
                else
                    running = element_key(message, key, &changed);
            }
        }
        FarPointer animation = far_pointer(local_word(RUN_ANIMATION - 2), local_word(RUN_ANIMATION));
        if (data_word(MESSAGE_KING_SHOWN) && !far_pointer_is_null(animation) &&
            (int32_t)clock_now() >= (int32_t)((uint32_t)data_word(MESSAGE_KING_ANIMATION_TIME + 2) << 16 |
                                              data_word(MESSAGE_KING_ANIMATION_TIME)) &&
            (int16_t)far_word(far_pointer_at(animation, PICTURE_SHEET), 4) >
                (int16_t)data_word(MESSAGE_KING_ANIMATED)) {
            /* the king's next frame (the sheet's sprite count at +4), over the screen as under the box */
            set_data_word(MESSAGE_KING_ANIMATED, (uint16_t)(data_word(MESSAGE_KING_ANIMATED) + 1));
            c_surface_copy_rectangle(0, 0, 0x140, 0xc8, surface_record(DS, SCREEN_SURFACE), surface_record(DS, BACKGROUND_SURFACE));
            redraw = 1;
            set_data_long(MESSAGE_KING_ANIMATION_TIME, clock_now() + RUN_KING_FRAME_TICKS);
        }
        if (redraw) {
            c_message_draw(message);
        } else if (changed) {
            c_message_draw_elements(1, message);
        }
        redraw = 0;
        changed = 0;
        if (data_word(MOUSE_RELEASED) && !off_choices) {
            /* a click: the element selected chosen (ticked in a box of check boxes), or the icon */
            uint8_t flags = far_byte(message, MESSAGE_FLAGS_FIELD);
            if (!far_pointer_is_null(far_pointer_at(message, MESSAGE_FIRST_ELEMENT))) {
                FarPointer selected = far_pointer_at(message, MESSAGE_SELECTED_ELEMENT);
                if (!far_pointer_is_null(selected) && (flags & MESSAGE_CHECK_BOXES)) {
                    toggle_value(selected);
                    changed = 1;
                } else if (!far_pointer_is_null(selected) || (flags & MESSAGE_CLICK_ENDS)) {
                    running = 0;
                }
            } else if (far_pointer_is_null(far_pointer_at(message, MESSAGE_FIRST_ICON)) ||
                       far_pointer_is_null(far_pointer_at(message, MESSAGE_SELECTED_ICON)) ||
                       !(flags & MESSAGE_SMALL_ICONS) || !clear_unit_orders(message)) {
                running = 0;
            }
        }
        if (data_word(MOUSE_RELEASED) && !running && data_word(MESSAGE_HELP_AVAILABLE) &&
            data_word(MOUSE_RIGHT_PRESS))
            set_data_word(MESSAGE_HELP_REQUESTED, 1);
        AX = 0;
        c_wait_for_next_tick((uint16_t)(running && data_word(MOUSE_PREVIOUS_BUTTONS)));
        if (data_word(WAIT_TIMES_OUT) && (int32_t)clock_now() >= (int32_t)(start + RUN_TIME_OUT_TICKS))
            running = 0;
        if (ai_trial_active())      /* (an all-AI trial: at once, as when it times out) */
            running = 0;
    } while (running);
    FarPointer field = far_pointer_at(message, MESSAGE_FIRST_FIELD);
    if (!far_pointer_is_null(field)) {
        FarPointer value = far_pointer_at(field, FIELD_VALUE);
        c_crt_far_strcpy(far_pointer(DS, MESSAGE_INPUT_TEXT), value);
    } else if (!far_word(message, MESSAGE_RESULT)) {
        FarPointer selected = far_pointer_at(message, MESSAGE_SELECTED_ELEMENT);
        FarPointer icon = far_pointer_at(message, MESSAGE_SELECTED_ICON);
        if (!far_pointer_is_null(selected))
            set_far_word(message, MESSAGE_RESULT, far_word(selected, ELEMENT_ID));
        else if (!far_pointer_is_null(icon))
            set_far_word(message, MESSAGE_RESULT, far_word(icon, ICON_VALUE));
    }
    if (!(far_byte(message, MESSAGE_FLAGS_FIELD) & MESSAGE_UNSAVED)) {
        DX = 0xffff;    /* (as the original's call has it) */
        c_surface_restore_area((int16_t)local_word(RUN_SAVED_AREA), SCREEN_SURFACE,
                               (int16_t)far_word(message, MESSAGE_SCREEN_HEIGHT),
                               (int16_t)far_word(message, MESSAGE_SCREEN_WIDTH),
                               (int16_t)far_word(message, MESSAGE_SCREEN_Y), (int16_t)far_word(message, MESSAGE_SCREEN_X));
    }
    portrait = far_pointer_at(message, MESSAGE_PORTRAIT);
    if (!far_pointer_is_null(portrait)) {
        if (data_word(MESSAGE_PORTRAIT_IN_ARENA) != 1) {
            FarPointer sheet = far_pointer_at(portrait, PICTURE_SHEET);
            c_memory_free(sheet);
        }
        if (king && !data_word(MESSAGE_PORTRAIT_IN_ARENA)) {
            FarPointer sheet = far_pointer_at(far_pointer_at(portrait, PICTURE_NEXT), PICTURE_SHEET);
            c_memory_free(sheet);
        }
    }
    c_message_show_on_screen(message);
end:
    set_data_word(MESSAGE_TRIBE, 0xffff);
    set_data_word(MESSAGE_ADVISOR, 0xffff);
    set_data_word(MESSAGE_EUROPEAN, 0xffff);
    set_data_word(MESSAGE_TRANSPARENT, 0);
    set_data_word(MESSAGE_HELP_AVAILABLE, 0);
    if (far_byte(message, MESSAGE_FLAGS_FIELD) & MESSAGE_CHECK_BOXES) {
        set_data_word(MESSAGE_FLAGS, 0);
        for (int16_t i = 0; i < (int16_t)far_word(message, MESSAGE_ELEMENT_COUNT); i++)
            if (c_message_element_value(message, (uint16_t)(i + 1)))
                set_data_word(MESSAGE_FLAGS, (uint16_t)(data_word(MESSAGE_FLAGS) | (uint16_t)(1u << (i & 0x1f))));
    }
    c_mouse_reset_events();
    if (data_word(MESSAGE_PORTRAIT_IN_ARENA))
        c_sprite_arena_reload();
    AX = far_word(message, MESSAGE_RESULT);
    SI = POP();
    SP = BP;
    BP = POP();
    lift_result_long = 0;
    lift_result_byte = 0;
    lift_result_void = 0;
}
