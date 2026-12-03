/* The game's menu bar (overlay 26, segment 0000): CURRENT_FORM made from MENU.TXT's sections
 * @GAME, @VIEW, @ORDERS, @REPORTS, @TRADE, @CUP (the cheats: hidden unless in cheat mode) and
 * @PEDIA, a line of the section per entry; the entries' numbers are what the orders' code
 * (orders_menu.c) acts on. */
#include "start.h"
#include "helpers.h"

enum {
    MENU_TEXT_FILE = 0x209d,        /* "menu": MENU.TXT */
    MENU_GAME_SECTION = 0x2098,     /* "game" */
    MENU_FORM_SIZE = 0xfa0,         /* form_create's: the bytes of the form */
    MENU_CHEATS = 6,                /* the @CUP menu */
    MENU_CHEAT_HOTKEY_OPTION = 0x69,    /* its entry with the key 0x13 */
};

/* A menu's entries: an entry's number with a line of the section, or a separator (number 0 or the
 * two below, the text an empty string of the data segment). */
typedef struct {
    uint16_t id, separator;
} MenuEntry;

static const struct {
    uint16_t section, right;
    MenuEntry entries[25];      /* (ended by an empty entry) */
} MENUS[] = {
    {MENU_GAME_SECTION, 0, {{1, 0}, {2, 0}, {0, 0x20a2}, {3, 0}, {4, 0}, {0, 0x20a3}, {0x1a, 0}, {0x1b, 0}, {0, 0x20a4},
                       {0x1c, 0}, {0, 0x20a5}, {0x1e, 0}, {0x1f, 0}}},
    {0x20a6 /* "view" */, 0, {{0x20, 0}, {0x21, 0}, {0x22, 0}, {0, 0x20ab}, {0x23, 0}, {0, 0x20ac}, {0x24, 0},
                              {0x25, 0}, {0, 0x20ad}, {0x26, 0}, {0x27, 0}, {0x28, 0}, {0x29, 0}, {0, 0x20ae},
                              {0x2a, 0}, {0x2b, 0}}},
    {0x20af /* "orders" */, 0, {{0x300, 0}, {0x301, 0}, {0x302, 0}, {0x303, 0}, {0x304, 0}, {0, 0x20b6},
                                {0x310, 0}, {0x311, 0}, {0x312, 0}, {0x313, 0}, {0x314, 0}, {0x315, 0},
                                {0x316, 0}, {0x317, 0}, {0xff, 0x20b7}, {0x320, 0}, {0x321, 0}, {0x322, 0},
                                {0x323, 0}, {0x100, 0x20b8}, {0x330, 0}, {0, 0x20b9}, {0x331, 0}, {0x332, 0}}},
    {0x20ba /* "reports" */, 0, {{0x40, 0}, {0, 0x20c2}, {0x41, 0}, {0x42, 0}, {0x43, 0}, {0x44, 0}, {0, 0x20c3},
                                 {0x45, 0}, {0x46, 0}, {0x47, 0}, {0x48, 0}, {0, 0x20c4}, {0x49, 0}}},
    {0x20c5 /* "trade" */, 0, {{0x50, 0}, {0x51, 0}, {0x52, 0}}},
    {0x20cb /* "cup" */, 0, {{0x62, 0}, {0x63, 0}, {0, 0x20cf}, {0x65, 0}, {0x66, 0}, {0, 0x20d0}, {0x67, 0},
                             {0x68, 0}, {0, 0x20d1}, {0x69, 0}, {0x6a, 0}, {0, 0x20d2}, {0x6b, 0}, {0x6c, 0},
                             {0x6f, 0}}},
    {0x20d3 /* "pedia" */, 1, {{0x70, 0}, {0x71, 0}, {0x72, 0}, {0, 0x20d9}, {0x73, 0}, {0x74, 0}, {0x75, 0}}},
};

static FarPointer menu_form(void) { return data_far_pointer(CURRENT_FORM); }

/* CURRENT_FORM made: 0, or 1 when it could not be (a section missing). */
NATIVE_FAR uint16_t menu_bar_create_native(void)
{
    enum { HOTKEY_OPTION_SEGMENT = 0x02 };
    frame_enter(4);
    save_si_di();
    uint16_t failed = 1;
    FarPointer form = c_form_create(MENU_FORM_SIZE, data_far_pointer(TINY_FONT));
    set_data_word(CURRENT_FORM, form.offset);
    set_data_word(U(CURRENT_FORM + 2), form.segment);
    if (far_pointer_is_null(menu_form()))
        goto end;
    FarPointer hotkey_option = far_pointer(0, 0);
    for (unsigned m = 0; m < sizeof MENUS / sizeof MENUS[0]; m++) {
        uint16_t item = U(m + 1);
        uint16_t opened = c_text_file_open_section(m ? 0 : MENU_TEXT_FILE, MENUS[m].section);
        if (opened)
            goto end;
        uint16_t title = c_text_file_read_line();
        c_form_add_item(far_pointer(menu_form().segment, menu_form().offset), far_pointer(DS, title), item, MENUS[m].right ? 1 : opened);
        for (const MenuEntry *entry = MENUS[m].entries; entry->id || entry->separator; entry++) {
            uint16_t text = entry->separator ? entry->separator : c_text_file_read_line();
            FarPointer option = c_form_add_option(menu_form(), item, far_pointer(DS, text), entry->id);
            if (item == MENU_CHEATS && entry->id == MENU_CHEAT_HOTKEY_OPTION) {
                hotkey_option = option;
                set_local_word(HOTKEY_OPTION_SEGMENT, hotkey_option.segment);
            }
        }
        if (item == MENU_CHEATS) {
            set_far_word(hotkey_option, 2, 0x13);
            if (!(data_byte(HEADER_FLAGS_HIGH) & HEADER_FLAG_CHEAT_MODE))
                c_form_item_set_hidden(far_pointer(menu_form().segment, menu_form().offset), MENU_CHEATS, 1);
        }
    }
    failed = 0;
end:
    c_text_file_close();
    restore_si_di();
    frame_leave();
    return failed;
}
