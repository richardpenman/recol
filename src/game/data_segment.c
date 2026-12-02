/* The data segment's initial contents (DGROUP, segment 0x1c6a; the program's image ends at
 * DGROUP:0x2cc5, the rest of the segment starts as zeros): its strings (file names, the sections of
 * the text files, formats, messages), its tables and its variables' first values, at their offsets.
 * data_segment_init puts them in place of VICEROY.EXE's copy, so that the program does not need
 * VICEROY.EXE for them.
 *
 * First drafted by tools/gen_data_segment.py from VICEROY.EXE (851 strings); the names are those of
 * src/game's headers ("unnamed" regions are only offset ranges for now). The relocations are the
 * words that hold a segment of the program: the image's value, to which the load segment is added
 * (as the DOS loader does). tests/verify_data_segment.py checks it against the EXE byte for byte. */
#include <string.h>

#include "data_segment.h"

enum { KIND_STRING, KIND_BYTES, KIND_WORDS, KIND_ZERO };

typedef struct {
    uint16_t offset, size;
    uint8_t kind;
    const void *data;
} DataItem;

/* A string: its bytes and the NUL that ends it. */
#define STRING(offset, text) {offset, sizeof(text), KIND_STRING, text}
#define BYTES(offset, array) {offset, sizeof(array), KIND_BYTES, array}
/* little-endian words */
#define WORDS(offset, array) {offset, sizeof(array), KIND_WORDS, array}
#define ZERO(offset, size) {offset, size, KIND_ZERO, NULL}

/* unnamed: 0x0000-0x0041 */
static const uint8_t unnamed_0000[66] = {
    0x00, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00, 0x4d, 0x53, 0x20, 0x52, 0x75, 0x6e, 0x2d, 0x54,
    0x69, 0x6d, 0x65, 0x20, 0x4c, 0x69, 0x62, 0x72, 0x61, 0x72, 0x79, 0x20, 0x2d, 0x20, 0x43, 0x6f,
    0x70, 0x79, 0x72, 0x69, 0x67, 0x68, 0x74, 0x20, 0x28, 0x63, 0x29, 0x20, 0x31, 0x39, 0x39, 0x30,
    0x2c, 0x20, 0x4d, 0x69, 0x63, 0x72, 0x6f, 0x73, 0x6f, 0x66, 0x74, 0x20, 0x43, 0x6f, 0x72, 0x70,
    0x18, 0x00};

/* unnamed: 0x004f-0x006f */
static const uint8_t unnamed_004f[33] = {
    0x00, 0x20, 0x00, 0x2c, 0x20, 0x00, 0x3a, 0x20, 0x00, 0x2e, 0x20, 0x20, 0x00, 0x25, 0x00, 0x28,
    0x00, 0x29, 0x00, 0x7b, 0x00, 0x7d, 0x00, 0x2b, 0x00, 0x2d, 0x00, 0x78, 0x00, 0x30, 0x00, 0x24,
    0x00};

static const uint8_t voyage_frame_time_0090[4] = {
    0xff, 0xff, 0xff, 0xff};

static const uint16_t music_requested_track_0094[1] = {
    0xffff};

static const uint16_t music_track_0096[1] = {
    0xffff};

static const uint16_t event_music_on_00a0[1] = {
    0x0001};

static const uint16_t background_music_on_00a2[1] = {
    0x0001};

static const uint16_t sound_effects_on_00a4[2] = {
    0x0001, 0x0001};

static const uint8_t orthogonal_dx_00a8[6] = {
    0x00, 0x01, 0x00, 0xff, 0x00, 0x00};

static const uint8_t orthogonal_dy_00ae[6] = {
    0xff, 0x00, 0x01, 0x00, 0x00, 0x00};

static const uint8_t direction_dx_00b4[10] = {
    0x00, 0x01, 0x01, 0x01, 0x00, 0xff, 0xff, 0xff, 0x00, 0x00};

static const uint8_t direction_dy_00be[10] = {
    0xff, 0xff, 0x00, 0x01, 0x01, 0x01, 0x00, 0xff, 0x00, 0x00};

static const uint8_t colony_tile_dx_00c8[22] = {
    0x00, 0x01, 0x00, 0xff, 0xff, 0x01, 0x01, 0xff, 0x00, 0x02, 0x00, 0xfe, 0xff, 0x01, 0xff, 0x01,
    0xfe, 0xfe, 0x02, 0x02, 0x00, 0x00};

static const uint8_t colony_tile_dy_00de[22] = {
    0xff, 0x00, 0x01, 0x00, 0xff, 0xff, 0x01, 0x01, 0xfe, 0x00, 0x02, 0x00, 0xfe, 0xfe, 0x02, 0x02,
    0xff, 0x01, 0xff, 0x01, 0x00, 0x00};

static const uint16_t europe_human_ship_014e[2] = {
    0xffff, 0x0000};

static const uint16_t view_sprite_scale_0186[1] = {
    0x0064};

static const uint16_t view_scroll_step_0188[1] = {
    0x000a};

static const uint16_t terrain_resources_0192[29] = {
    0x0006, 0x0001, 0x0002, 0x0003, 0x0004, 0x0005, 0x0006, 0x0006, 0x0009, 0x0001, 0x0008, 0x0009,
    0x000a, 0x000a, 0x0006, 0x0006, 0x0009, 0x0001, 0x0008, 0x0009, 0x000a, 0x000a, 0x0006, 0x0006,
    0xffff, 0x0007, 0xffff, 0x000c, 0x000d};

static const uint8_t building_layout_slot_counts_0224[6] = {
    0x07, 0x04, 0x02, 0x01, 0x01, 0x00};

static const uint8_t building_layout_first_slots_022a[6] = {
    0x00, 0x07, 0x0b, 0x0d, 0x0e, 0x00};

static const uint8_t building_layout_width_0230[6] = {
    0x17, 0x2c, 0x35, 0x49, 0x4b, 0x00};

static const uint8_t building_layout_height_0236[6] = {
    0x1b, 0x16, 0x25, 0x12, 0x30, 0x00};

static const uint8_t building_layout_workers_x_023c[6] = {
    0x03, 0x14, 0x19, 0x05, 0x00, 0x00};

static const uint8_t building_layout_workers_y_0242[6] = {
    0x0c, 0x08, 0x16, 0x05, 0x00, 0x00};

static const uint8_t building_layout_row_width_0248[6] = {
    0x11, 0x15, 0x19, 0x41, 0x00, 0x00};

static const uint8_t building_layout_output_x_024e[6] = {
    0xfb, 0x00, 0x00, 0x00, 0x00, 0x00};

static const uint8_t building_layout_output_y_0254[6] = {
    0xfd, 0x01, 0x01, 0x01, 0x01, 0x00};

static const uint8_t building_layout_output_width_025a[6] = {
    0x14, 0x16, 0x1e, 0x14, 0x14, 0x00};

static const uint8_t building_layout_empty_sprite_0260[6] = {
    0x2d, 0x2c, 0x2b, 0x00, 0x2e, 0x00};

static const uint8_t building_slot_positions_0266[60] = {
    0x38, 0x00, 0x05, 0x00, 0x91, 0x00, 0x07, 0x00, 0xad, 0x00, 0x0a, 0x00, 0x08, 0x00, 0x21, 0x00,
    0x25, 0x00, 0x25, 0x00, 0x43, 0x00, 0x2e, 0x00, 0x60, 0x00, 0x2d, 0x00, 0x06, 0x00, 0x06, 0x00,
    0x80, 0x00, 0x2d, 0x00, 0x0a, 0x00, 0x44, 0x00, 0x0f, 0x00, 0x5e, 0x00, 0x57, 0x00, 0x03, 0x00,
    0x42, 0x00, 0x4f, 0x00, 0x7b, 0x00, 0x62, 0x00, 0x7b, 0x00, 0x2f, 0x00};

static const uint8_t cargo_made_from_02a2[20] = {
    0xff, 0xff, 0xff, 0xff, 0xff, 0xff, 0xff, 0xff, 0x08, 0x01, 0x02, 0x03, 0x04, 0xff, 0x06, 0x0e,
    0x05, 0xff, 0xff, 0xff};

static const uint8_t job_cargos_02b6[20] = {
    0xff, 0x09, 0x0a, 0x0b, 0x0c, 0xff, 0x0e, 0xff, 0xff, 0x01, 0x02, 0x03, 0x04, 0xff, 0x06, 0xff,
    0xff, 0xff, 0xff, 0x00};

static const uint8_t building_jobs_02ca[42] = {
    0x15, 0x15, 0x15, 0x0f, 0x0f, 0x0f, 0xff, 0xff, 0xff, 0x11, 0x11, 0x11, 0x12, 0x12, 0x12, 0xff,
    0xff, 0xff, 0xff, 0xff, 0xff, 0x0b, 0x0b, 0x0b, 0x0a, 0x0a, 0x0a, 0x09, 0x09, 0x09, 0x11, 0x11,
    0x0c, 0x0c, 0x0c, 0x0d, 0x0d, 0x10, 0x10, 0x0e, 0x0e, 0x0e};

static const uint8_t job_buildings_02f4[1] = {
    0xff};

static const uint8_t job_unit_types_02f5[25] = {
    0xff, 0xff, 0xff, 0xff, 0xff, 0xff, 0xff, 0xff, 0x1b, 0x18, 0x15, 0x20, 0x23, 0x27, 0x03, 0x25,
    0x09, 0x0c, 0x00, 0x00, 0x02, 0x01, 0x05, 0x04, 0x03};

static const uint8_t unit_type_jobs_030e[27] = {
    0x13, 0x15, 0x14, 0x18, 0x17, 0x16, 0xff, 0x17, 0xff, 0x15, 0xff, 0xff, 0xff, 0xff, 0xff, 0xff,
    0xff, 0xff, 0xff, 0xff, 0xff, 0xff, 0xff, 0x00, 0x7e, 0x0e, 0x01};

static const uint8_t town_hall_tile_counts_0329[5] = {
    0x00, 0x04, 0x08, 0x0c, 0x14};

static const uint16_t colony_screen_land_cursor_x_0330[1] = {
    0x0002};

static const uint16_t colony_screen_land_cursor_y_0332[1] = {
    0x0002};

static const uint16_t colony_screen_blink_0334[1] = {
    0x0001};

static const uint16_t colony_screen_new_building_034a[1] = {
    0xffff};

static const uint16_t colony_screen_joined_colonist_034e[1] = {
    0xffff};

static const uint16_t ai_colony_planning_035e[5] = {
    0x0000, 0x00c8, 0x0140, 0x0000, 0xa000};

static const uint8_t palette_cycle_palette_036e[4] = {
    0x00, 0xfc, 0x00, 0xa0};

/* unnamed: 0x05a0-0x05a2 */
static const uint8_t unnamed_05a0[3] = {
    0x10, 0x00, 0x10};

static const uint8_t mouse_pointer_image_06d4[262] = {
    0xff, 0x00, 0xff, 0xff, 0xff, 0xff, 0xff, 0xff, 0xff, 0xff, 0xff, 0xff, 0xff, 0xff, 0xff, 0xff,
    0x00, 0x07, 0x00, 0xff, 0xff, 0xff, 0xff, 0xff, 0xff, 0xff, 0xff, 0xff, 0xff, 0xff, 0xff, 0xff,
    0x00, 0x07, 0x07, 0x00, 0xff, 0xff, 0xff, 0xff, 0xff, 0xff, 0xff, 0xff, 0xff, 0xff, 0xff, 0xff,
    0x00, 0x07, 0x0f, 0x07, 0x00, 0xff, 0xff, 0xff, 0xff, 0xff, 0xff, 0xff, 0xff, 0xff, 0xff, 0xff,
    0x00, 0x07, 0x0f, 0x0f, 0x07, 0x00, 0xff, 0xff, 0xff, 0xff, 0xff, 0xff, 0xff, 0xff, 0xff, 0xff,
    0x00, 0x07, 0x0f, 0x0f, 0x0f, 0x07, 0x00, 0xff, 0xff, 0xff, 0xff, 0xff, 0xff, 0xff, 0xff, 0xff,
    0x00, 0x07, 0x0f, 0x0f, 0x0f, 0x0f, 0x07, 0x00, 0xff, 0xff, 0xff, 0xff, 0xff, 0xff, 0xff, 0xff,
    0x00, 0x07, 0x0f, 0x0f, 0x0f, 0x0f, 0x0f, 0x07, 0x00, 0xff, 0xff, 0xff, 0xff, 0xff, 0xff, 0xff,
    0x00, 0x07, 0x0f, 0x0f, 0x0f, 0x0f, 0x07, 0x07, 0x07, 0x00, 0xff, 0xff, 0xff, 0xff, 0xff, 0xff,
    0x00, 0x07, 0x0f, 0x07, 0x0f, 0x0f, 0x00, 0x00, 0x00, 0xff, 0xff, 0xff, 0xff, 0xff, 0xff, 0xff,
    0x00, 0x07, 0x07, 0x00, 0x07, 0x0f, 0x07, 0x00, 0xff, 0xff, 0xff, 0xff, 0xff, 0xff, 0xff, 0xff,
    0xff, 0x00, 0x00, 0xff, 0x00, 0x07, 0x0f, 0x00, 0xff, 0xff, 0xff, 0xff, 0xff, 0xff, 0xff, 0xff,
    0xff, 0xff, 0xff, 0xff, 0x00, 0x07, 0x0f, 0x00, 0xff, 0xff, 0xff, 0xff, 0xff, 0xff, 0xff, 0xff,
    0xff, 0xff, 0xff, 0xff, 0xff, 0x00, 0x00, 0xff, 0xff, 0xff, 0xff, 0xff, 0xff, 0xff, 0xff, 0xff,
    0xff, 0xff, 0xff, 0xff, 0xff, 0xff, 0xff, 0xff, 0xff, 0xff, 0xff, 0xff, 0xff, 0xff, 0xff, 0xff,
    0xff, 0xff, 0xff, 0xff, 0xff, 0xff, 0xff, 0xff, 0xff, 0xff, 0xff, 0xff, 0xff, 0xff, 0xff, 0xff,
    0x2d, 0x2d, 0x2d, 0x3f, 0x3f, 0x3f};

static const uint16_t mouse_right_press_07e4[1] = {
    0xffff};

static const uint16_t palette_colours_per_retrace_0804[1] = {
    0x0100};

static const uint16_t palette_colors_per_retrace_0806[1] = {
    0x0300};

static const uint16_t palette_fast_writes_080a[1] = {
    0x0001};

static const uint16_t save_version_081a[1] = {
    0x0049};

static const uint8_t text_color_default_0830[1] = {
    0x44};

static const uint8_t text_color_highlight_0831[2] = {
    0x95, 0x08};

static const uint8_t text_color_shadow_0833[2] = {
    0x80, 0x2f};

static const uint8_t land_panel_pattern_0835[2] = {
    0x8a, 0x95};

static const uint8_t frame_color_inner_0837[2] = {
    0x86, 0x80};

static const uint8_t frame_color_outer_0839[1] = {
    0x8a};

static const uint8_t nation_colors_0848[28] = {
    0x0c, 0x09, 0x0e, 0x0d, 0x0f, 0x95, 0x36, 0x0b, 0x43, 0x6f, 0x75, 0x47, 0x07, 0x0b, 0x09, 0x0a,
    0x0c, 0x01, 0x04, 0x02, 0x03, 0x06, 0x05, 0x0d, 0x08, 0x0e, 0x0f, 0x00};

static const uint8_t ai_factory_chains_0864[24] = {
    0x03, 0x0f, 0x0e, 0x0f, 0x27, 0x0e, 0x06, 0x0e, 0x20, 0x0c, 0x04, 0x0c, 0x1b, 0x09, 0x01, 0x09,
    0x18, 0x0a, 0x02, 0x0a, 0x15, 0x0b, 0x03, 0x0b};

static const uint16_t debug_flags_0894[1] = {
    0x0008};

static const uint8_t colony_screen_described_building_0b9a[1] = {
    0xff};

static const uint8_t colony_screen_described_goods_0b9c[1] = {
    0xff};

static const uint8_t colony_screen_described_tile_0b9e[1] = {
    0xff};

static const uint16_t colony_screen_ship_at_press_0d04[1] = {
    0xffff};

static const uint8_t europe_market_described_0fa6[1] = {
    0xff};

static const uint16_t europe_screen_receipt_y_0fc8[1] = {
    0x000c};

static const uint16_t europe_pressed_ship_1044[1] = {
    0xffff};

static const uint8_t father_display_order_123a[25] = {
    0x06, 0x14, 0x01, 0x17, 0x18, 0x16, 0x07, 0x03, 0x08, 0x12, 0x04, 0x15, 0x0a, 0x0d, 0x00, 0x11,
    0x05, 0x0c, 0x0f, 0x0b, 0x02, 0x09, 0x0e, 0x13, 0x10};

/* unnamed: 0x1497-0x14b9 */
static const uint8_t unnamed_1497[35] = {
    0x00, 0x2f, 0x33, 0x00, 0x00, 0x07, 0x00, 0x07, 0x00, 0x07, 0x00, 0x07, 0x00, 0x08, 0x00, 0x08,
    0x00, 0x08, 0x00, 0x08, 0x00, 0x00, 0x00, 0x00, 0x00, 0x08, 0x00, 0x0f, 0x00, 0x00, 0x00, 0x08,
    0x00, 0x0f, 0x00};

static const uint16_t combat_analysis_x_1b04[1] = {
    0xffff};

static const uint8_t combat_analysis_y_1b06[2] = {
    0xff, 0xff};

static const uint8_t lost_cities_found_1dc7[11] = {
    0x00, 0x00, 0x00, 0xc8, 0x00, 0x40, 0x01, 0x00, 0x00, 0x00, 0xa0};

static const uint16_t path_nation_1dd6[1] = {
    0xffff};

/* unnamed: 0x1e6b-0x1e70 */
static const uint8_t unnamed_1e6b[6] = {
    0x00, 0x50, 0x1e, 0x72, 0x62, 0x00};

static const uint16_t world_options_1e7e[5] = {
    0x0001, 0x0001, 0x0001, 0x0001, 0x0000};

static const uint16_t selected_unit_blinks_1ea2[1] = {
    0x0001};

static const uint8_t pedia_forest_sprites_1ee4[13] = {
    0x05, 0x07, 0x06, 0x0d, 0x0f, 0x0e, 0x09, 0x0b, 0x0a, 0x4a, 0x4f, 0x42, 0x00};

static const uint8_t message_colors_1f3c[14] = {
    0x07, 0x00, 0x07, 0x00, 0x08, 0x00, 0x08, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00};

static const uint8_t message_text_colors_1f4a[10] = {
    0x00, 0x00, 0x08, 0x00, 0x0f, 0x00, 0x07, 0x00, 0x08, 0x00};

static const uint16_t message_next_x_1f58[1] = {
    0xffff};

static const uint8_t message_next_y_1f5a[2] = {
    0xff, 0xff};

static const uint16_t message_tribe_1f5c[1] = {
    0xffff};

static const uint16_t message_advisor_1f5e[1] = {
    0xffff};

static const uint16_t message_european_1f60[1] = {
    0xffff};

static const uint16_t message_game_style_1f64[1] = {
    0x0001};

static const uint16_t message_transparent_1f8a[10] = {
    0x0000, 0x7b7e, 0x7c7d, 0x7e00, 0x205b, 0x2000, 0x5700, 0x2000, 0x5f00, 0x0000};

static const uint8_t message_arena_size_1fa2[9] = {
    0x00, 0x0c, 0x53, 0x54, 0x52, 0x49, 0x4e, 0x47, 0x00};

static const uint8_t madspack_signature_240a[36] = {
    0x4d, 0x41, 0x44, 0x53, 0x50, 0x41, 0x43, 0x4b, 0x20, 0x32, 0x2e, 0x30, 0x1a, 0x00, 0x4d, 0x41,
    0x44, 0x53, 0x50, 0x41, 0x43, 0x4b, 0x20, 0x32, 0x2e, 0x30, 0x1a, 0x00, 0x00, 0x00, 0x00, 0x00,
    0x00, 0x00, 0x00, 0x00};

/* unnamed: 0x246d-0x2476 */
static const uint8_t unnamed_246d[10] = {
    0x00, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00, 0x01};

/* unnamed: 0x24cb-0x24ce */
static const uint8_t unnamed_24cb[4] = {
    0x2a, 0x2a, 0x2a, 0x00};

/* unnamed: 0x24ee-0x24ef */
static const uint8_t unnamed_24ee[2] = {
    0x20, 0x00};

/* unnamed: 0x2527-0x2528 */
static const uint8_t unnamed_2527[2] = {
    0x20, 0x00};

/* unnamed: 0x257a-0x257b */
static const uint8_t unnamed_257a[2] = {
    0x20, 0x00};

/* unnamed: 0x25a9-0x25b3 */
static const uint8_t unnamed_25a9[11] = {
    0x00, 0x00, 0x00, 0xc8, 0x00, 0x40, 0x01, 0x00, 0x00, 0x00, 0xa0};

static const uint8_t sound_driver_letter_2608[2] = {
    0x4e, 0x00};

static const uint8_t sound_config_260a[2] = {
    0x30, 0x03};

static const uint8_t sound_config_card_260c[12] = {
    0x00, 0x00, 0x02, 0x00, 0x20, 0x02, 0x00, 0x00, 0x07, 0x00, 0x01, 0x00};

/* unnamed: 0x2621-0x262f */
static const uint8_t unnamed_2621[15] = {
    0x00, 0x00, 0x00, 0x00, 0x00, 0x2e, 0x00, 0x2e, 0x00, 0x5c, 0x00, 0x00, 0x00, 0x00, 0x00};

/* unnamed: 0x264b-0x2673 */
static const uint8_t unnamed_264b[41] = {
    0x00, 0x00, 0x00, 0x00, 0x00, 0x0b, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00,
    0x00, 0x00, 0x00, 0xff, 0xff, 0xff, 0xff, 0x00, 0xe1, 0xf5, 0x05, 0xff, 0xff, 0xff, 0xff, 0x00,
    0xe1, 0xf5, 0x05, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00};

static const uint8_t clock_source_267a[8] = {
    0x6c, 0x00, 0x40, 0x00, 0x14, 0x00, 0x00, 0x00};

/* unnamed: 0x269e-0x26a1 */
static const uint8_t unnamed_269e[4] = {
    0xff, 0x0f, 0x07, 0x08};

static const uint16_t madspack_compression_26ca[5] = {
    0x0001, 0x0000, 0x0000, 0x0000, 0x0000};

static const uint8_t xms_entry_26e8[136] = {
    0x00, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00, 0x4e, 0x00,
    0x01, 0x00, 0x00, 0x00, 0x00, 0x00, 0x49, 0x00, 0x10, 0x00, 0x88, 0x03, 0x00, 0x00, 0x41, 0x00,
    0x11, 0xc0, 0x20, 0x02, 0x07, 0x01, 0x41, 0x00, 0x12, 0xc0, 0x20, 0x02, 0x07, 0x01, 0x41, 0x00,
    0x18, 0xc0, 0x20, 0x02, 0x07, 0x01, 0x41, 0x00, 0x20, 0xc0, 0x20, 0x02, 0x07, 0x01, 0x50, 0x00,
    0x19, 0x40, 0x88, 0x03, 0x07, 0x01, 0x41, 0x00, 0x21, 0x40, 0x88, 0x03, 0x07, 0x01, 0x50, 0x00,
    0x22, 0x40, 0x88, 0x03, 0x07, 0x01, 0x50, 0x00, 0x30, 0x30, 0x30, 0x03, 0x02, 0x01, 0x52, 0x00,
    0x31, 0x30, 0x30, 0x03, 0x02, 0x01, 0x52, 0x00, 0x38, 0x30, 0x30, 0x03, 0x02, 0x01, 0x47, 0x00,
    0xff, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00, 0xff, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00,
    0xff, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00};

static const uint8_t xms_upper_block_count_2770[11] = {
    0x00, 0x00, 0x00, 0x00, 0x14, 0x03, 0x00, 0x00, 0x00, 0x00, 0x05};

static const uint8_t crt_errno_27ac[15] = {
    0x00, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00, 0x14, 0x00};

static const uint8_t crt_handle_flags_27bb[5] = {
    0x81, 0x81, 0x81, 0x01, 0x01};

static const uint8_t crt_environ_27d3[19] = {
    0x00, 0x00, 0xd9, 0x27, 0x5a, 0x1b, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00, 0xff,
    0xff, 0xff, 0xff};

static const uint8_t stack_limit_27e6[7] = {
    0xb0, 0xa9, 0x5c, 0x00, 0x5c, 0x00, 0x00};

static const uint8_t ctype_classes_27ed[128] = {
    0x20, 0x20, 0x20, 0x20, 0x20, 0x20, 0x20, 0x20, 0x20, 0x28, 0x28, 0x28, 0x28, 0x28, 0x20, 0x20,
    0x20, 0x20, 0x20, 0x20, 0x20, 0x20, 0x20, 0x20, 0x20, 0x20, 0x20, 0x20, 0x20, 0x20, 0x20, 0x20,
    0x48, 0x10, 0x10, 0x10, 0x10, 0x10, 0x10, 0x10, 0x10, 0x10, 0x10, 0x10, 0x10, 0x10, 0x10, 0x10,
    0x84, 0x84, 0x84, 0x84, 0x84, 0x84, 0x84, 0x84, 0x84, 0x84, 0x10, 0x10, 0x10, 0x10, 0x10, 0x10,
    0x10, 0x81, 0x81, 0x81, 0x81, 0x81, 0x81, 0x01, 0x01, 0x01, 0x01, 0x01, 0x01, 0x01, 0x01, 0x01,
    0x01, 0x01, 0x01, 0x01, 0x01, 0x01, 0x01, 0x01, 0x01, 0x01, 0x01, 0x10, 0x10, 0x10, 0x10, 0x10,
    0x10, 0x82, 0x82, 0x82, 0x82, 0x82, 0x82, 0x02, 0x02, 0x02, 0x02, 0x02, 0x02, 0x02, 0x02, 0x02,
    0x02, 0x02, 0x02, 0x02, 0x02, 0x02, 0x02, 0x02, 0x02, 0x02, 0x02, 0x10, 0x10, 0x10, 0x10, 0x20};

/* unnamed: 0x28ee-0x2935 */
static const uint8_t unnamed_28ee[72] = {
    0x01, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00, 0x16, 0x02, 0x02,
    0x18, 0x0d, 0x09, 0x0c, 0x0c, 0x0c, 0x07, 0x08, 0x16, 0x16, 0xff, 0x02, 0x0d, 0x12, 0x02, 0xff,
    0x8a, 0xa6, 0x00, 0x00, 0x8a, 0xa6, 0x01, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00, 0x02, 0x01,
    0x00, 0x00, 0x00, 0x00, 0x00, 0x00, 0x02, 0x02, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00, 0x84, 0x03,
    0x00, 0x00, 0x00, 0x00, 0x00, 0x00, 0x02, 0x04};

/* unnamed: 0x29ae-0x29b1 */
static const uint8_t unnamed_29ae[4] = {
    0x01, 0x00, 0x00, 0x02};

/* unnamed: 0x2a4e-0x2ab8 */
static const uint8_t unnamed_2a4e[107] = {
    0xa6, 0x29, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00, 0x06, 0x00, 0x00, 0x06, 0x00, 0x01, 0x00, 0x00,
    0x10, 0x00, 0x03, 0x06, 0x00, 0x06, 0x02, 0x10, 0x04, 0x45, 0x45, 0x45, 0x05, 0x05, 0x05, 0x05,
    0x05, 0x35, 0x30, 0x00, 0x50, 0x00, 0x00, 0x00, 0x00, 0x20, 0x20, 0x30, 0x50, 0x58, 0x07, 0x08,
    0x00, 0x30, 0x30, 0x30, 0x57, 0x50, 0x07, 0x00, 0x00, 0x20, 0x20, 0x00, 0x00, 0x00, 0x00, 0x00,
    0x08, 0x60, 0x60, 0x60, 0x60, 0x60, 0x60, 0x00, 0x00, 0x70, 0x70, 0x78, 0x78, 0x78, 0x78, 0x08,
    0x07, 0x08, 0x00, 0x00, 0x07, 0x00, 0x08, 0x08, 0x08, 0x00, 0x00, 0x08, 0x00, 0x08, 0x00, 0x00,
    0x08, 0x28, 0x6e, 0x75, 0x6c, 0x6c, 0x29, 0x06, 0x00, 0x00, 0x00};

/* unnamed: 0x2ac1-0x2ae1 */
static const uint8_t unnamed_2ac1[33] = {
    0x00, 0x00, 0x00, 0x64, 0x12, 0x1d, 0x0d, 0x64, 0x12, 0x1d, 0x0d, 0x64, 0x12, 0x1d, 0x0d, 0x64,
    0x12, 0x1d, 0x0d, 0x64, 0x12, 0x1d, 0x0d, 0x64, 0x12, 0x1d, 0x0d, 0x00, 0x00, 0x00, 0x00, 0x01,
    0x00};

/* unnamed: 0x2af9-0x2b01 */
static const uint8_t unnamed_2af9[9] = {
    0x00, 0xea, 0x2a, 0xef, 0x2a, 0xf4, 0x2a, 0x00, 0x00};

/* unnamed: 0x2b06-0x2b06 */
static const uint8_t unnamed_2b06[1] = {
    0x02};

/* unnamed: 0x2b18-0x2b43 */
static const uint8_t unnamed_2b18[44] = {
    0x12, 0x02, 0x12, 0x02, 0x12, 0x02, 0x00, 0x00, 0x00, 0x00, 0x20, 0x1b, 0x00, 0x00, 0x00, 0x00,
    0x00, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00, 0x0a, 0x19, 0x1d, 0x0d, 0x32, 0x2b,
    0x1d, 0x0d, 0x3c, 0x3c, 0x4e, 0x4d, 0x53, 0x47, 0x3e, 0x3e, 0x00, 0x00};

/* unnamed: 0x2b5e-0x2b5f */
static const uint8_t unnamed_2b5e[2] = {
    0x03, 0x00};

/* unnamed: 0x2b7f-0x2b80 */
static const uint8_t unnamed_2b7f[2] = {
    0x09, 0x00};

/* unnamed: 0x2bad-0x2bb3 */
static const uint8_t unnamed_2bad[7] = {
    0xfc, 0x00, 0x0d, 0x0a, 0x00, 0xff, 0x00};

/* unnamed: 0x2bc4-0x2bc5 */
static const uint8_t unnamed_2bc4[2] = {
    0x02, 0x00};

/* unnamed: 0x2bf3-0x2bf4 */
static const uint8_t unnamed_2bf3[2] = {
    0x01, 0x00};

/* unnamed: 0x2c18-0x2c19 */
static const uint8_t unnamed_2c18[2] = {
    0x05, 0x00};

/* unnamed: 0x2c51-0x2c52 */
static const uint8_t unnamed_2c51[2] = {
    0x06, 0x00};

/* unnamed: 0x2c87-0x2c88 */
static const uint8_t unnamed_2c87[2] = {
    0x07, 0x00};

/* unnamed: 0x2cc2-0x2cc4 */
static const uint8_t unnamed_2cc2[3] = {
    0xff, 0xff, 0xff};

static const DataItem items[] = {
    BYTES(0x0000, unnamed_0000),
    STRING(0x0042, "$STRING"),
    ZERO(0x004a, 1), /* STATUS_VISIBLE: byte */
    ZERO(0x004b, 1), /* STATUS_WAIT_FOR_BUTTONS: byte: shown while a button was down: kept until released */
    ZERO(0x004c, 1), /* STATUS_KIND: byte: status_show's argument */
    STRING(0x004d, " "), /* STATUS_SEPARATOR */
    BYTES(0x004f, unnamed_004f),
    /* ICON_ROW_SHOW_NUMBERS: word: icon_row_draw/icon_rows_draw also draw the amounts as numbers when set
     * (colony screen, */
    ZERO(0x0070, 2),
    STRING(0x0072, "LEVN00"), /* VOYAGE_PICTURE_PREFIX */
    STRING(0x0079, "0"), /* VOYAGE_PICTURE_ZERO */
    STRING(0x007b, "MYLEADER"), /* MY_LEADER_SECTION */
    STRING(0x0084, "BUILD"), /* VOYAGE_TEXT_PREFIX */
    ZERO(0x008a, 2), /* VOYAGE_DONE: word: the last picture, a key or a click */
    ZERO(0x008c, 4), /* VOYAGE_FRAME: word: the picture shown, 1 to 10 */
    /* VOYAGE_FRAME_TIME: long: the clock when it was shown (negative: not yet) */
    BYTES(0x0090, voyage_frame_time_0090),
    WORDS(0x0094, music_requested_track_0094), /* MUSIC_REQUESTED_TRACK: word */
    WORDS(0x0096, music_track_0096), /* MUSIC_TRACK: word: the track playing */
    ZERO(0x0098, 2), /* MUSIC_MOOD_AFTER: word: the mood after the next track */
    ZERO(0x009a, 2), /* MUSIC_NEXT_MOOD: word */
    ZERO(0x009c, 2), /* MUSIC_MOOD: word: the mood playing */
    ZERO(0x009e, 2), /* MUSIC_PLAY_ONCE: word: event music without the background music: once */
    WORDS(0x00a0, event_music_on_00a0), /* EVENT_MUSIC_ON: word */
    WORDS(0x00a2, background_music_on_00a2), /* BACKGROUND_MUSIC_ON: word */
    WORDS(0x00a4, sound_effects_on_00a4), /* SOUND_EFFECTS_ON: word */
    /* ORTHOGONAL_DX: signed bytes: the 4 orthogonal directions (north, east, */
    BYTES(0x00a8, orthogonal_dx_00a8),
    BYTES(0x00ae, orthogonal_dy_00ae), /* ORTHOGONAL_DY: south, west) */
    BYTES(0x00b4, direction_dx_00b4), /* DIRECTION_DX */
    BYTES(0x00be, direction_dy_00be), /* DIRECTION_DY */
    BYTES(0x00c8, colony_tile_dx_00c8), /* COLONY_TILE_DX: a signed byte per tile: its x offset (-2 to 2) */
    BYTES(0x00de, colony_tile_dy_00de), /* COLONY_TILE_DY: its y offset */
    STRING(0x00f4, "Chain failed.\n"), /* CHAIN_FAILED_TEXT */
    ZERO(0x0103, 1),
    /* OPTION_W: word: -W (also set in overlay 03): program_run reloads save 10 and game_loop shows the;
     * INDEPENDENCE_WON_PENDING: word: set when the war is won (its caller then goes on) */
    ZERO(0x0104, 2),
    STRING(0x0106, "opening "), /* OPENING_PROGRAM_TEXT */
    STRING(0x010f, "-o"), /* OPENING_OPTIONS_TEXT */
    STRING(0x0112, "l"), /* OPENING_OPTION_L_TEXT */
    STRING(0x0114, "d"), /* OPENING_OPTION_D_TEXT */
    STRING(0x0116, " -p:"), /* OPENING_OPTION_P_TEXT */
    STRING(0x011b, "closing "), /* CLOSING_PROGRAM_TEXT */
    STRING(0x0124, "-gok"), /* CLOSING_OPTIONS_TEXT */
    STRING(0x0129, "l"), /* CLOSING_OPTION_L_TEXT */
    STRING(0x012b, " -p:"), /* CLOSING_OPTION_P_TEXT */
    STRING(0x0130, "SCORED"), /* GAME_WON_SECTION */
    STRING(0x0137, "MULTINEXT"), /* MULTINEXT_SECTION */
    STRING(0x0141, "TIMECHANGE"), /* SEASONS_BEGIN_SECTION */
    ZERO(0x014c, 2), /* EUROPE_HUMAN_HAS_SHIP: word: set by nation_europe_turn when the human player */
    /* EUROPE_HUMAN_SHIP: word: the ship EUROPE_HUMAN_HAS_SHIP is about */
    WORDS(0x014e, europe_human_ship_014e),
    /* MAP_VERSION: word: the map file's version (map_load accepts another than 4 only while it is
     * negative) */
    ZERO(0x0152, 2),
    STRING(0x0154, "mp"), /* MAP_FILE_EXTENSION */
    ZERO(0x0157, 1),
    ZERO(0x0158, 2), /* MAP_ERROR: word: map_load's failing step (new_game_create copies it to */
    ZERO(0x015a, 2), /* MAP_LARGE: word: the map has more than 12000 tiles (map_update_large_flag); */
    ZERO(0x015c, 4), /* MAP_TERRAIN_LAYER: far pointers to the layers */
    ZERO(0x0160, 4), /* MAP_FLAGS_LAYER */
    ZERO(0x0164, 4), /* MAP_OCCUPATION_LAYER */
    ZERO(0x0168, 4), /* MAP_VISIBILITY_LAYER */
    ZERO(0x016c, 8), /* TERRAIN_SPRITES: far pointer: TERRAIN.SS (16x16 tiles) */
    ZERO(0x0174, 8), /* PHYS0_SPRITES: far pointers to sprite sheets: PHYS0.SS */
    ZERO(0x017c, 2), /* VIEW_CENTRE_X: words: the tile the view is centred on */
    ZERO(0x017e, 2), /* VIEW_CENTRE_Y */
    /* MAP_LAYER_BYTES: long: the size of each map layer map_allocate_layers allocates and game_save_file
     * writes */
    ZERO(0x0180, 4),
    ZERO(0x0184, 2), /* VIEW_ZOOM: word */
    /* VIEW_SPRITE_SCALE: word: 100 >> zoom, the sprites' size in percent */
    WORDS(0x0186, view_sprite_scale_0186),
    /* VIEW_SCROLL_STEP: word: (5 << zoom) + 5, the tiles the view moves by when */
    WORDS(0x0188, view_scroll_step_0188),
    ZERO(0x018a, 2), /* VIEW_SMALL: word: a 5 x 5 view (zoom 0) instead */
    ZERO(0x018c, 2), /* MAP_GENERATED: word: the map is generated (its size not read from a .MP file) */
    ZERO(0x018e, 2), /* VIEW_HIDDEN_TERRAIN: word: 1 to 3 while map_view_show_hidden_terrain steps */
    ZERO(0x0190, 2), /* RUMOUR_SEED: word: where the Lost City Rumours are (0: none) */
    /* TERRAIN_RESOURCES: a word per terrain type: its special resource (0: 6) */
    WORDS(0x0192, terrain_resources_0192),
    STRING(0x01cc, "Illegal entry into village"),
    ZERO(0x01e7, 1),
    ZERO(0x01e8, 2), /* PACIFIC_SEEN: word: a human player's unit has been next to the Pacific */
    STRING(0x01ea, "UNITFLAG"),
    STRING(0x01f3, "TOOMANYUNITS"),
    /* SHIP_LIFT_ACTIVE: word: set while ship_lift_with_passengers runs (against recursion) */
    ZERO(0x0200, 2),
    STRING(0x0202, "Treaty on error"),
    STRING(0x0212, "Treaty off error"),
    ZERO(0x0223, 1),
    BYTES(0x0224, building_layout_slot_counts_0224), /* BUILDING_LAYOUT_SLOT_COUNTS: bytes per layout */
    BYTES(0x022a, building_layout_first_slots_022a), /* BUILDING_LAYOUT_FIRST_SLOTS */
    /* BUILDING_LAYOUT_WIDTH: signed bytes per layout: the building's size */
    BYTES(0x0230, building_layout_width_0230),
    BYTES(0x0236, building_layout_height_0236), /* BUILDING_LAYOUT_HEIGHT */
    /* BUILDING_LAYOUT_WORKERS_X: where its workers are drawn */
    BYTES(0x023c, building_layout_workers_x_023c),
    BYTES(0x0242, building_layout_workers_y_0242), /* BUILDING_LAYOUT_WORKERS_Y */
    BYTES(0x0248, building_layout_row_width_0248), /* BUILDING_LAYOUT_ROW_WIDTH: the workers' row's width */
    BYTES(0x024e, building_layout_output_x_024e), /* BUILDING_LAYOUT_OUTPUT_X: where what it makes is drawn */
    BYTES(0x0254, building_layout_output_y_0254), /* BUILDING_LAYOUT_OUTPUT_Y */
    BYTES(0x025a, building_layout_output_width_025a), /* BUILDING_LAYOUT_OUTPUT_WIDTH */
    /* BUILDING_LAYOUT_EMPTY_SPRITE: BUILDING.SS sprite of an empty lot (0: none) */
    BYTES(0x0260, building_layout_empty_sprite_0260),
    BYTES(0x0266, building_slot_positions_0266), /* BUILDING_SLOT_POSITIONS */
    /* CARGO_MADE_FROM: What each kind of goods is made from: a signed byte per cargo (rum: sugar ...
     * muskets: tools; */
    BYTES(0x02a2, cargo_made_from_02a2),
    BYTES(0x02b6, job_cargos_02b6), /* JOB_CARGOS: a signed byte per job: the goods it makes (-1: none) */
    /* BUILDING_JOBS: The job done in each building: a signed byte per building (stockade: Soldier, church: */
    BYTES(0x02ca, building_jobs_02ca),
    /* JOB_BUILDINGS: a signed byte per job below 19: the building it is done in */
    BYTES(0x02f4, job_buildings_02f4),
    /* JOB_UNIT_TYPES: a signed byte per job: for the jobs Colonist to Missionary, the */
    BYTES(0x02f5, job_unit_types_02f5),
    /* UNIT_TYPE_JOBS: a signed byte per unit type: the job of such a unit standing */
    BYTES(0x030e, unit_type_jobs_030e),
    /* TOWN_HALL_TILE_COUNTS: bytes: indexed by selected_colony_town_hall_level: the number of
     * COLONY_TILE_DX/DY tiles a */
    BYTES(0x0329, town_hall_tile_counts_0329),
    ZERO(0x032e, 2), /* COLONY_SCREEN_FOCUS: word: 0 land, 1 population, 2 port, 3 information, 4 goods */
    /* COLONY_SCREEN_LAND_CURSOR_X: word: the land panel's cursor tile offset
     * (selected_colony_colonist_tile's x, DS:0332 the y) */
    WORDS(0x0330, colony_screen_land_cursor_x_0330),
    WORDS(0x0332, colony_screen_land_cursor_y_0332), /* COLONY_SCREEN_LAND_CURSOR_Y: word: see DS:0330 */
    WORDS(0x0334, colony_screen_blink_0334), /* COLONY_SCREEN_BLINK: word: the focused panel's blink phase */
    /* COLONY_SCREEN_SHOW_NUMBERS: byte: toggled by colony_screen_toggle_numbers and the key handler;
     * copied into */
    ZERO(0x0336, 1),
    ZERO(0x0337, 1), /* COLONY_SCREEN_INFO_MODE: byte: the information panel: 0 production, 1 the units */
    ZERO(0x0338, 1), /* COLONY_SCREEN_PREVIOUS_INFO_MODE: byte: shown again by a click on the tab shown */
    ZERO(0x0339, 1), /* COLONY_SCREEN_INFO_TAB_PRESSED: byte: the tab shown pressed (draw_info_tabs) */
    ZERO(0x033a, 2), /* COLONY_SCREEN_SELECTED_GOODS: byte: the cargo framed in the goods row */
    /* SELECTED_COLONY_CARRIER_COUNT: word: selected_colony_count_carriers (set by
     * selected_colony_check_tiles) */
    ZERO(0x033c, 2),
    /* COLONY_SCREEN_SELECTED_SHIP: words: reset to 0 with the carrier count: the ship in port whose holds
     * the colony screen */
    ZERO(0x033e, 2),
    ZERO(0x0340, 2), /* COLONY_SCREEN_SHIP_CURSOR */
    ZERO(0x0342, 2), /* COLONY_SCREEN_PRESSED_BUTTON: word: the production button under the mouse (0 BUY, */
    /* COLONY_SCREEN_DRAGGING: word: set by colony_screen_drag_colonist/_goods (pointer image changed),
     * cleared by */
    ZERO(0x0344, 2),
    /* COLONY_SCREEN_RUNNING: word: colony_screen_run loops while set (1 at entry);
     * colony_screen_click_exit and the Escape */
    ZERO(0x0346, 2),
    /* COLONY_SCREEN_DELETE_COLONY: word: tested after colony_screen_run's loop:
     * colony_delete(SELECTED_COLONY) (an abandoned */
    ZERO(0x0348, 2),
    /* COLONY_SCREEN_NEW_BUILDING: word: a building just completed, shown appearing when */
    WORDS(0x034a, colony_screen_new_building_034a),
    /* SELECTED_COLONY_REACH_CACHED: byte: set once selected_colony_cache_tiles_in_reach filled DS:8df0 */
    ZERO(0x034c, 1),
    /* COLONY_TRIAL_PLACEMENT: byte: 1 while selected_colony_place_colonist_on_best_tile tries tiles; */
    ZERO(0x034d, 1),
    /* COLONY_SCREEN_JOINED_COLONIST: word: the colonist a unit on the tile became when it */
    WORDS(0x034e, colony_screen_joined_colonist_034e),
    STRING(0x0350, "COLONYFLAG"),
    ZERO(0x035b, 1),
    /* COLONY_SCREEN_JOB_MENU_OPEN: word: set while colony_screen_colonist_job_menu runs: a colonist
     * joining then does not get */
    ZERO(0x035c, 2),
    /* AI_COLONY_PLANNING: word: 1 during ai_colony_plan's placement (set at 17a9, cleared at 2a63); the
     * tile placement */
    WORDS(0x035e, ai_colony_planning_035e),
    STRING(0x0368, "0"), /* ZERO_TEXT */
    ZERO(0x036a, 2),
    /* GAME_FOLDER_SET: word: tested before appending GAME_FOLDER to the chained programs' command lines
     * and to file */
    ZERO(0x036c, 2),
    /* PALETTE_CYCLE_PALETTE: far pointer: the palette palette_cycle_step rotates and writes */
    BYTES(0x036e, palette_cycle_palette_036e),
    /* PALETTE_CYCLING: word: palette_cycle_reset's argument: palette_cycle_step rotates colours while set */
    ZERO(0x0372, 2),
    ZERO(0x0374, 2), /* PALETTE_CYCLE_CALLS: word: the calls since */
    ZERO(0x0376, 1), /* TIMER_SOUND_COUNTDOWN: byte: timer_interrupt counts it down from 5 */
    ZERO(0x0377, 1), /* TIMER_BIOS_COUNTDOWN: byte: counts down from 3: the BIOS's handler is called at 0 */
    ZERO(0x0378, 1), /* TIMER_UNUSED_COUNTDOWN: byte: set to 1 by timer_install, not used */
    ZERO(0x0379, 2), /* TIMER_INSTALLED: word: -1 after timer_install, 0 after timer_uninstall */
    ZERO(0x037b, 2), /* TIMER_SAVED_SP */
    ZERO(0x037d, 2), /* TIMER_SAVED_SS: words: the interrupted stack (the handler runs on DS:0484) */
    ZERO(0x037f, 2), /* TIMER_CALLBACK_SAVED_SP */
    /* TIMER_CALLBACK_SAVED_SS: words: the same kept while the callback runs (on DS:0384) */
    ZERO(0x0381, 521),
    /* MOUSE_POINTER_HELD: byte: mouse_pointer_hold/_release set and clear it; mouse_driver_callback only
     * records the */
    ZERO(0x058a, 6),
    ZERO(0x0590, 16), /* MOUSE_HOT_SPOT_X: word: mouse_pointer_set_hot_spot (0-15); DS:0592 the y */
    BYTES(0x05a0, unnamed_05a0),
    ZERO(0x05a3, 305),
    /* MOUSE_POINTER_IMAGE: byte[256]: the 16x16 pointer composed by mouse_pointer_compose (0xff
     * transparent) */
    BYTES(0x06d4, mouse_pointer_image_06d4),
    ZERO(0x07da, 2), /* MOUSE_POINTER_ERASE_PROC */
    ZERO(0x07dc, 8), /* MOUSE_POINTER_DRAW_PROC: word: see DS:07da */
    /* MOUSE_RIGHT_PRESS: word: the last press was not with the left button */
    WORDS(0x07e4, mouse_right_press_07e4),
    ZERO(0x07e6, 2), /* MOUSE_BUTTONS: word: the buttons down (bit 0: left) */
    ZERO(0x07e8, 2), /* MOUSE_X: word: the mouse position (mouse_poll) */
    ZERO(0x07ea, 2), /* MOUSE_Y */
    ZERO(0x07ec, 2), /* MOUSE_PRESSED: word: a button went down at the last poll */
    ZERO(0x07ee, 2), /* MOUSE_PREVIOUS_BUTTONS: word */
    ZERO(0x07f0, 2), /* MOUSE_CHANGED: word: moved, pressed or released at the last poll */
    ZERO(0x07f2, 2), /* MOUSE_HELD: word: pressed and not released yet */
    ZERO(0x07f4, 2), /* MOUSE_RELEASED: word: released at the last poll */
    ZERO(0x07f6, 2), /* MOUSE_ACTIVE: word: a button down or just released */
    ZERO(0x07f8, 2), /* MOUSE_PREVIOUS_X: word: before the last poll (-1: none) */
    ZERO(0x07fa, 2), /* MOUSE_PREVIOUS_Y */
    ZERO(0x07fc, 4), /* MOUSE_POLL_TIME: long: the clock at the last poll */
    ZERO(0x0800, 2), /* PALETTE_SPEED_MEASURED: word */
    /* RETRACE_TICKS: word: PIT ticks per vertical retrace, measured by palette_measure_speed */
    ZERO(0x0802, 2),
    /* PALETTE_COLOURS_PER_RETRACE: words: palette_measure_speed's result: the palette */
    WORDS(0x0804, palette_colours_per_retrace_0804),
    /* PALETTE_COLORS_PER_RETRACE: word: palette_write_range writes at most this many colours per vertical
     * retrace (less certain); PALETTE_BYTES_PER_RETRACE: written in one retrace (colours x 14, bytes x 3) */
    WORDS(0x0806, palette_colors_per_retrace_0806),
    /* PALETTE_READING: word: 1 while palette_read_vga reads the DAC (palette_cycle_step waits) */
    ZERO(0x0808, 2),
    /* PALETTE_FAST_WRITES: word: the DAC takes a palette with rep outsb (0 after */
    WORDS(0x080a, palette_fast_writes_080a),
    STRING(0x080c, "3.0"), /* VERSION_STRING (orders.h) */
    STRING(0x0810, "7-Feb-95"), /* VERSION_DATE_STRING (orders.h) */
    ZERO(0x0819, 1),
    WORDS(0x081a, save_version_081a), /* SAVE_VERSION: word: a file of another version is refused */
    ZERO(0x081c, 2), /* UNKNOWN_081C: word: cleared by program_main (nothing else uses it) */
    ZERO(0x081e, 4), /* OPTION_MAP_GIVEN: word: -M or -M:name (the name in MAP_FILE_NAME, which */
    /* STARTUP_ERROR: word: program_run/tile_sheet_load set it to the start-up step being done (0x13-0x1e,
     * 0x321, */
    ZERO(0x0822, 4),
    ZERO(0x0826, 2), /* WAIT_TIMES_OUT: word: wait_for_key_or_click gives up after WAIT_TICKS */
    /* QUIT_REQUESTED: byte: Alt+X or Alt+Q was pressed; DEMONSTRATION_MODE: byte: the computer plays every
     * nation (QUIT_REQUESTED's */
    ZERO(0x0828, 1),
    ZERO(0x0829, 1), /* GAME_LOADED: byte: the game was loaded, not created (game_loop clears it) */
    ZERO(0x082a, 1), /* OPTION_O: byte: -O (program_run and new_game_create test it) */
    ZERO(0x082b, 1), /* AI_DEMONSTRATION_KEEP_GOING: byte: J was pressed during the demonstration */
    ZERO(0x082c, 2), /* BACKGROUND_PATTERN: word: a surface record tiled behind the minimap, the panel */
    ZERO(0x082e, 2), /* BACKGROUND_PATTERN_2: word: a surface record (PARCHMENT_BACKGROUND) */
    BYTES(0x0830, text_color_default_0830), /* TEXT_COLOR_DEFAULT: colours (bytes) */
    BYTES(0x0831, text_color_highlight_0831), /* TEXT_COLOR_HIGHLIGHT */
    BYTES(0x0833, text_color_shadow_0833), /* TEXT_COLOR_SHADOW: byte: the large font's shadow */
    /* LAND_PANEL_PATTERN: byte: the pattern behind the land panel (less certain);
     * SCORE_BAR_BACKGROUND_COLOR: byte: behind the score's bar (also LAND_PANEL_PATTERN) */
    BYTES(0x0835, land_panel_pattern_0835),
    BYTES(0x0837, frame_color_inner_0837), /* FRAME_COLOR_INNER: the terrain page's picture's double frame */
    BYTES(0x0839, frame_color_outer_0839), /* FRAME_COLOR_OUTER */
    ZERO(0x083a, 4), /* MOUSE_ARROW_SPRITES: far pointer: the sheet whose sprite 1 is the pointer */
    ZERO(0x083e, 4), /* ICON_SPRITES: ICONS.SS */
    ZERO(0x0842, 4), /* BUILDING_SPRITES: BUILDING.SS */
    ZERO(0x0846, 2), /* PEDIA_CONCEPT_COUNT: word: their number */
    BYTES(0x0848, nation_colors_0848), /* NATION_COLORS: a byte per nation: its colour (the minimap's dots) */
    BYTES(0x0864, ai_factory_chains_0864), /* AI_FACTORY_CHAINS */
    STRING(0x087c, "GAME"), /* GAME_TEXT_FILE */
    ZERO(0x0881, 1),
    STRING(0x0882, "NAMES"), /* NAMES_TEXT_FILE */
    STRING(0x0888, "LABELS"), /* LABELS_TEXT_FILE */
    ZERO(0x088f, 1),
    ZERO(0x0890, 2), /* COLONY_SCREEN_OPEN: word: while colony_screen_run runs (the map in its land */
    /* EUROPE_SCREEN_OPEN: word: set while europe_screen_run runs (COLONY_SCREEN_OPEN's twin) */
    ZERO(0x0892, 2),
    WORDS(0x0894, debug_flags_0894), /* DEBUG_FLAGS: word: 7 bits (the cheat menu's debug_flags_dialog) */
    ZERO(0x0896, 8), /* CURRENT_FORM: far pointer: the form being built or shown (form_add_option) */
    ZERO(0x089e, 4), /* TINY_FONT: far pointers to the fonts (their first byte the height): */
    STRING(0x08a2, "LANDHO"), /* LANDHO_SECTION (orders.h) */
    STRING(0x08a9, "TUTORIAL2"), /* TUTORIAL2_SECTION (orders.h) */
    STRING(0x08b3, "TUTORIAL1"),
    STRING(0x08bd, "TUTORIAL11"),
    STRING(0x08c8, "TUTORIAL13"),
    STRING(0x08d3, "TUTORIAL14"),
    STRING(0x08de, "TUTORIAL15"),
    STRING(0x08e9, "TUTORIAL3"),
    STRING(0x08f3, "TUTORIAL8"),
    STRING(0x08fd, "TUTORIAL9"),
    STRING(0x0907, "TUTORIAL10"),
    STRING(0x0912, "TUTORIAL19"),
    STRING(0x091d, "TEST"), /* TEST_SECTION (orders.h) */
    STRING(0x0922, "DEBUG"), /* DEBUG_FILE (orders.h) */
    STRING(0x0928, "OVERBOARD"), /* OVERBOARD_SECTION (orders.h) */
    STRING(0x0932, "HAVETREATY"), /* HAVE_TREATY_SECTION (orders.h) */
    STRING(0x093d, "NOPLOW"), /* NO_PLOW_SECTION (orders.h) */
    STRING(0x0944, "INDIANFOREST"), /* INDIAN_FOREST_SECTION (orders.h) */
    STRING(0x0951, "INDIANBRIBE"), /* LAND_BRIBE_SECTION (orders.h) */
    STRING(0x095d, "NOROAD"), /* NO_ROAD_SECTION (orders.h) */
    STRING(0x0964, "INDIANROAD"), /* INDIAN_ROAD_SECTION (orders.h) */
    STRING(0x096f, "INDIANBRIBE"), /* LAND_BRIBE_SECTION_2 (orders.h) */
    STRING(0x097b, "EUROPENOTLEAVE"), /* EUROPE_NOT_LEAVE_SECTION (orders.h) */
    STRING(0x098a, "NOCOLONIESEITHER"), /* NO_COLONIES_EITHER_SECTION (orders.h) */
    STRING(0x099b, "SEACOLONY"), /* SEA_COLONY_SECTION (orders.h) */
    STRING(0x09a5, "TOONEAR"), /* TOO_NEAR_SECTION (orders.h) */
    STRING(0x09ad, "TOOMOUNTAIN"), /* TOO_MOUNTAIN_SECTION (orders.h) */
    STRING(0x09b9, "TOONEARBUILD"), /* TOO_NEAR_BUILD_SECTION (orders.h) */
    STRING(0x09c6, "NOPORT"), /* NO_PORT_SECTION (orders.h) */
    STRING(0x09cd, "TUTNOSPACES"), /* TUT_NO_SPACES_SECTION (orders.h) */
    STRING(0x09d9, "TUTNOLUMBER"), /* TUT_NO_LUMBER_SECTION (orders.h) */
    STRING(0x09e5, "TOOMANYCOLONIES"), /* TOO_MANY_COLONIES_SECTION (orders.h) */
    STRING(0x09f5, "DISBANDSHIP"), /* DISBAND_SHIP_SECTION (orders.h) */
    STRING(0x0a01, "SUREDISBAND"), /* SURE_DISBAND_SECTION (orders.h) */
    STRING(0x0a0d, "SUREDISBAND"), /* SURE_DISBAND_COLONY_SECTION (orders.h) */
    STRING(0x0a19, " ("), /* OPEN_PARENTHESIS (orders.h) */
    STRING(0x0a1c, ")"), /* CLOSE_PARENTHESIS (orders.h) */
    STRING(0x0a1e, "EUROPENOTLEAVE"), /* EUROPE_NOT_LEAVE_SECTION_2 (orders.h) */
    STRING(0x0a2d, "TRADENONE"), /* ORDERS_TRADE_NONE_SECTION (orders.h) */
    STRING(0x0a37, "TRADESELECT"), /* ORDERS_TRADE_SELECT_SECTION (orders.h) */
    STRING(0x0a43, "MEMORY"), /* MEMORY_SECTION (orders.h) */
    STRING(0x0a4a, "DEBUG"), /* DEBUG_FILE_3 (orders.h) */
    ZERO(0x0a50, 1), /* EMPTY_STRING (orders.h) */
    STRING(0x0a51, "FINDCITY"), /* FIND_CITY_SECTION (orders.h) */
    STRING(0x0a5a, "NOCITY"), /* NO_CITY_SECTION (orders.h) */
    STRING(0x0a61, "GAMEOPTIONS"), /* GAME_OPTIONS_SECTION (orders.h) */
    STRING(0x0a6d, "COLONYOPTIONS"), /* COLONY_OPTIONS_SECTION (orders.h) */
    STRING(0x0a7b, "SOUNDOPTIONS"), /* SOUND_OPTIONS_SECTION (orders.h) */
    STRING(0x0a88, "PICKMUSIC"), /* PICK_MUSIC_SECTION (orders.h) */
    STRING(0x0a92, "PICKINDEPENDENCE"), /* PICK_INDEPENDENCE_SECTION (orders.h) */
    STRING(0x0aa3, "PICKMILITARY"), /* PICK_MILITARY_SECTION (orders.h) */
    STRING(0x0ab0, "PICKINDIAN"), /* PICK_INDIAN_SECTION (orders.h) */
    STRING(0x0abb, "OPTIONS"), /* DEBUG_OPTIONS_SECTION (orders.h) */
    STRING(0x0ac3, "DEBUG"), /* DEBUG_FILE_2 (orders.h) */
    STRING(0x0ac9, "RETIRE"),
    STRING(0x0ad0, "DOS"),
    STRING(0x0ad4, "EUROPENOTAVAIL"),
    STRING(0x0ae3, "SETEUROPE"),
    STRING(0x0aed, "DEBUG"),
    STRING(0x0af3, "SETREPORT"),
    STRING(0x0afd, "DEBUG"),
    STRING(0x0b03, "FORCED"),
    STRING(0x0b0a, "DEBUG"),
    STRING(0x0b10, "CREATE2"),
    STRING(0x0b18, "DEBUG"),
    STRING(0x0b1e, "CREATE"),
    STRING(0x0b25, "DEBUG"),
    STRING(0x0b2b, "CSHIP"),
    STRING(0x0b31, "DEBUG"),
    STRING(0x0b37, "FOREIGN"),
    STRING(0x0b3f, "DEBUG"),
    STRING(0x0b45, "FOREIGN2"),
    STRING(0x0b4e, "DEBUG"),
    STRING(0x0b54, "SETVIEW"),
    STRING(0x0b5c, "DEBUG"),
    STRING(0x0b62, "SETHUMAN"),
    STRING(0x0b6b, "DEBUG"),
    STRING(0x0b71, "SETAUTO"),
    STRING(0x0b79, "DEBUG"),
    STRING(0x0b7f, "SOUND"),
    STRING(0x0b85, "DEBUG"),
    STRING(0x0b8b, "DOSYES"), /* DOS_YES_SECTION (orders.h) */
    /* CHEAT_CODE_PROGRESS: word: the keys of the cheat code typed so far (Alt-W, Alt-I) (orders.h) */
    ZERO(0x0b92, 2),
    /* MOUSE_POINTER_CHANGED: byte: the pointer is not the arrow (put back once released) (orders.h) */
    ZERO(0x0b94, 2),
    ZERO(0x0b96, 2), /* ALT_ALONE: word: Alt is down and nothing else was pressed (released, it (orders.h) */
    ZERO(0x0b98, 2), /* COLONY_SCREEN_VIEW_ONLY: word: a foreign colony looked at (unit_scout_colony): */
    /* COLONY_SCREEN_DESCRIBED_BUILDING: bytes: what was described while hovering (0xfe: nothing), each
     * before its REDRAW flag */
    BYTES(0x0b9a, colony_screen_described_building_0b9a),
    /* COLONY_SCREEN_REDRAW_BUILDINGS: byte: colony_screen_update: when set after the mouse handling,
     * colony_screen_draw_buildings */
    ZERO(0x0b9b, 1),
    BYTES(0x0b9c, colony_screen_described_goods_0b9c), /* COLONY_SCREEN_DESCRIBED_GOODS */
    ZERO(0x0b9d, 1), /* COLONY_SCREEN_REDRAW_GOODS: byte: colony_screen_update: colony_screen_draw_goods */
    BYTES(0x0b9e, colony_screen_described_tile_0b9e), /* COLONY_SCREEN_DESCRIBED_TILE: y * 8 + x */
    ZERO(0x0b9f, 1), /* COLONY_SCREEN_REDRAW_LAND: byte: colony_screen_update: colony_screen_draw_land */
    STRING(0x0ba0, "COLONY"),
    STRING(0x0ba7, "/"), /* DESCRIPTION_SEPARATOR_RIVER */
    STRING(0x0ba9, "/"), /* DESCRIPTION_SEPARATOR_ROAD */
    STRING(0x0bab, "/"), /* DESCRIPTION_SEPARATOR_PLOWED */
    STRING(0x0bad, "TUTORIAL16"), /* COLONY_SHORTAGE_SECTION */
    /* COLONY_SCREEN_JOB_TILE_SET: word: colony_screen_set_job_tile sets it;
     * selected_colony_approve_job_change checks the tile's */
    ZERO(0x0bb8, 2),
    STRING(0x0bba, "KEEPSTOCKADE"),
    STRING(0x0bc7, "MORETHANTHREE"),
    STRING(0x0bd5, "ONE_ENTER"),
    STRING(0x0bdf, "ONE_LEAVE"),
    STRING(0x0be9, "FULL"),
    STRING(0x0bee, "ABANDON"),
    STRING(0x0bf6, "2"), /* ABANDON_SECTION_SUFFIX */
    STRING(0x0bf8, "GRADUATE"),
    STRING(0x0c01, "DROPOUT"),
    STRING(0x0c09, "NOMATCH"),
    STRING(0x0c11, "NOSCHOOL"),
    STRING(0x0c1a, "UNIV3"),
    STRING(0x0c20, "COLLEGE2"),
    STRING(0x0c29, "SCHOOL1"),
    STRING(0x0c31, "NOTEACHER"),
    STRING(0x0c3b, "NEEDCOLLEGE"),
    STRING(0x0c47, "NEEDUNIVERSITY"),
    STRING(0x0c56, "ASSEMBLY"),
    STRING(0x0c5f, "TOWNHALL"),
    STRING(0x0c68, "MEETINGHALL"),
    STRING(0x0c74, "NODOCKS"),
    STRING(0x0c7c, "SIEGE"),
    STRING(0x0c82, "INDIANLAND"),
    STRING(0x0c8d, "INDIANBRIBE"),
    STRING(0x0c99, "TUTORIAL7"),
    STRING(0x0ca3, "|   "), /* PRODUCTION_MENU_SEPARATOR_2 */
    STRING(0x0ca8, " = "), /* JOB_MENU_EQUALS */
    STRING(0x0cac, "/"), /* JOB_MENU_SLASH */
    STRING(0x0cae, "LOBOTOMIZE"), /* DEMOTE_SECTION */
    STRING(0x0cb9, "CUSTOM"), /* CUSTOM_HOUSE_SECTION */
    STRING(0x0cc0, "!"), /* EXCLAMATION_MARK */
    STRING(0x0cc2, "!"), /* EXCLAMATION_MARK_2 */
    STRING(0x0cc4, "HOWMUCH1"), /* LOAD_AMOUNT_SECTION */
    STRING(0x0ccd, "HOWMUCH2"), /* UNLOAD_AMOUNT_SECTION */
    STRING(0x0cd6, "WAREHOUSEFULL"), /* WAREHOUSE_FULL_SECTION */
    STRING(0x0ce4, "HOWMUCH3"), /* TRANSFER_AMOUNT_SECTION */
    STRING(0x0ced, "COLONYUNIT"), /* COLONY_UNIT_SECTION */
    STRING(0x0cf8, "SHIPOPTIONS"), /* SHIP_OPTIONS_SECTION */
    /* COLONY_SCREEN_SHIP_AT_PRESS: word: the selected ship when the button went down */
    WORDS(0x0d04, colony_screen_ship_at_press_0d04),
    STRING(0x0d06, "COLONYUNIT"), /* COLONY_UNIT_SECTION_2 */
    STRING(0x0d11, "UNITOPTIONS"), /* UNIT_OPTIONS_SECTION */
    STRING(0x0d1d, "|   "), /* PRODUCTION_MENU_SEPARATOR */
    STRING(0x0d22, "BUYME1"), /* BUY_SECTION */
    STRING(0x0d29, "BUYME0"), /* BUY_UNAFFORDABLE_SECTION */
    STRING(0x0d30, "RENAMECOLONY"), /* COLONY_NAME_SECTION */
    STRING(0x0d3d, "TUTORIAL4"), /* COLONY_TUTORIAL_SECTION */
    STRING(0x0d47, "TUTORIAL12"), /* SHIP_TUTORIAL_SECTION */
    STRING(0x0d52, "NOMOREWAREHOUSE"), /* NO_MORE_WAREHOUSE_SECTION */
    STRING(0x0d62, "NOMOREWAGONS"), /* NO_MORE_WAGONS_SECTION */
    STRING(0x0d6f, "BUILT"), /* BUILT_SECTION */
    STRING(0x0d75, "DEPLETION"), /* DEPLETION_SECTION */
    STRING(0x0d7f, "FORTFIRE"), /* FORT_FIRE_SECTION */
    STRING(0x0d88, "."), /* FULL_STOP_TEXT */
    STRING(0x0d8a, "REBELMAJORITY"), /* REBEL_MAJORITY_SECTION */
    STRING(0x0d98, "REBELUNANIMOUS"), /* REBEL_UNANIMOUS_SECTION */
    STRING(0x0da7, "TORYMINORITY"), /* TORY_MINORITY_SECTION */
    STRING(0x0db4, "TORYMAJORITY"), /* TORY_MAJORITY_SECTION */
    STRING(0x0dc1, "SONSUP"), /* SONS_UP_SECTION */
    STRING(0x0dc8, "SONSDOWN"), /* SONS_DOWN_SECTION */
    STRING(0x0dd1, "INEFFICIENT"), /* INEFFICIENT_SECTION */
    STRING(0x0ddd, "EFFICIENT"), /* EFFICIENT_SECTION */
    STRING(0x0de7, "TRAINFAIL"), /* TRAIN_FAIL_SECTION */
    STRING(0x0df1, "TRAINCRIMINAL"), /* TRAIN_CRIMINAL_SECTION */
    STRING(0x0dff, "TRAININDENTURED"), /* TRAIN_INDENTURED_SECTION */
    STRING(0x0e0f, "TRAINPROFESSION"), /* TRAIN_PROFESSION_SECTION */
    STRING(0x0e1f, "TRAINPROFESSION"), /* TRAIN_NATIVE_SECTION */
    STRING(0x0e2f, "NEWCOLONIST"), /* NEW_COLONIST_SECTION */
    STRING(0x0e3b, "FOOD1"), /* FOOD_1_SECTION */
    STRING(0x0e41, "FOOD2"), /* FOOD_2_SECTION */
    STRING(0x0e47, "VANISH"), /* VANISH_SECTION */
    STRING(0x0e4e, "STARVE1"), /* STARVE_1_SECTION */
    STRING(0x0e56, "STARVE2"), /* STARVE_2_SECTION */
    STRING(0x0e5e, "FOODLOW"), /* FOOD_LOW_SECTION */
    STRING(0x0e66, "LUMBER"), /* LUMBER_SECTION */
    STRING(0x0e6d, "COTTON"), /* COTTON_SECTION */
    STRING(0x0e74, "TOBACCO"), /* TOBACCO_SECTION */
    STRING(0x0e7c, "CANESUGAR"), /* CANE_SUGAR_SECTION */
    STRING(0x0e86, "FURS"), /* FURS_SECTION */
    STRING(0x0e8b, "ORE"), /* ORE_SECTION */
    STRING(0x0e8f, "TOOLS"), /* TOOLS_SECTION */
    STRING(0x0e95, "ALREADYHAVE"), /* ALREADY_HAVE_SECTION */
    STRING(0x0ea1, "NEEDTOOLS"), /* NEED_TOOLS_SECTION */
    STRING(0x0eab, "0"), /* NEED_TOOLS_NONE_SUFFIX */
    STRING(0x0ead, "SPOIL1"), /* SPOIL_1_SECTION */
    STRING(0x0eb4, "SPOIL2"), /* SPOIL_2_SECTION */
    STRING(0x0ebb, "CARGOREADY0"), /* CARGO_READY_SECTION */
    STRING(0x0ec7, "TUTORIAL6"), /* CARGO_READY_TUTORIAL_SECTION */
    STRING(0x0ed1, "TOOMANYCOLONIES"), /* COLONY_CREATE_TOO_MANY_SECTION */
    ZERO(0x0ee1, 1),
    STRING(0x0ee2, "DEADCONVERTS"), /* DEAD_CONVERTS_SECTION */
    STRING(0x0eef, "REFIT"), /* REFIT_SECTION */
    STRING(0x0ef5, "KINGFRIGATE"), /* KING_FRIGATE_SECTION */
    STRING(0x0f01, "KINGTAX"), /* KING_FRIGATE_TAX_SECTION */
    STRING(0x0f09, "LOSENOCOLONIES"), /* LOSE_NO_COLONIES_SECTION */
    STRING(0x0f18, "WINNING"), /* WINNING_SECTION */
    STRING(0x0f20, "KINGLOSE"), /* KING_LOSE_SECTION */
    STRING(0x0f29, "LOSING0"), /* LOSING_SECTION */
    STRING(0x0f31, "KINGWIN"), /* KING_WIN_SECTION */
    STRING(0x0f39, "WARN0"), /* WARN_SECTION */
    STRING(0x0f3f, "INDEPENDENT"), /* OTHER_COUNTRY_NAMES_SECTION */
    STRING(0x0f4b, "NAMES"), /* OTHER_COUNTRY_NAMES_FILE */
    STRING(0x0f51, "OTHERGRANTED"), /* OTHER_GRANTED_SECTION */
    STRING(0x0f5e, "OTHERMIGHT"), /* OTHER_MIGHT_SECTION */
    STRING(0x0f69, "OTHERLESS"), /* OTHER_LESS_SECTION */
    STRING(0x0f73, "SOONRETIRING"), /* SOON_RETIRING_SECTION */
    STRING(0x0f80, "RETIRING"), /* RETIRING_SECTION */
    STRING(0x0f89, "RETIRING2"), /* RETIRING_2_SECTION */
    STRING(0x0f93, "SCORED"), /* SCORED_SECTION */
    /* EUROPE_SCREEN_FOCUS: word: 0 market, 1 docks, 2 dock units: which europe_screen_blink redraws; set
     * by the click */
    ZERO(0x0f9a, 4),
    ZERO(0x0f9e, 4), /* EUROPE_SCREEN_SELECTED_GOODS: byte: the goods outlined in the market */
    ZERO(0x0fa2, 2), /* EUROPE_SHIP_COUNT: word: the nation's ships in Europe */
    ZERO(0x0fa4, 2), /* EUROPE_DAMAGED_SHIP_COUNT: word: europe_count_ships' ships under repair */
    /* EUROPE_MARKET_DESCRIBED: byte: the goods described while hovered (0xfe: none) */
    BYTES(0x0fa6, europe_market_described_0fa6),
    ZERO(0x0fa7, 1), /* EUROPE_MARKET_HOVERED: byte: set while the mouse hovers over the market (the */
    STRING(0x0fa8, "PRICEUP"), /* PRICE_UP_SECTION */
    STRING(0x0fb0, "PRICEDOWN"), /* PRICE_DOWN_SECTION */
    STRING(0x0fba, "EUROPE"),
    STRING(0x0fc1, "/"),
    STRING(0x0fc3, "("),
    STRING(0x0fc5, ")"),
    ZERO(0x0fc7, 1),
    /* EUROPE_SCREEN_RECEIPT_Y: word: the y of the next line of the buy/sell receipt
     * (europe_screen_receipt_clear/_next_line) */
    WORDS(0x0fc8, europe_screen_receipt_y_0fc8),
    STRING(0x0fca, "!"), /* EUROPE_NO_SHIP_MARK */
    STRING(0x0fcc, "!"), /* EUROPE_NO_ROOM_MARK */
    STRING(0x0fce, "HOWMUCH4"), /* BUY_AMOUNT_SECTION */
    STRING(0x0fd7, "("), /* EUROPE_OPEN_PARENTHESIS */
    STRING(0x0fd9, ")"), /* EUROPE_CLOSE_PARENTHESIS */
    STRING(0x0fdb, "TUTORIAL18"), /* NOT_ENOUGH_GOLD_SECTION */
    STRING(0x0fe6, "HOWMUCH5"), /* SELL_AMOUNT_SECTION */
    STRING(0x0fef, "."), /* EUROPE_FULL_STOP */
    STRING(0x0ff1, "!"), /* EUROPE_TRANSFER_NO_ROOM_MARK */
    STRING(0x0ff3, "HOWMUCH3"), /* EUROPE_TRANSFER_AMOUNT_SECTION */
    STRING(0x0ffc, "SAILAWAY"), /* SAIL_AWAY_SECTION */
    STRING(0x1005, "EUROPESHIPCLICK"), /* EUROPE_SHIP_CLICK_SECTION */
    STRING(0x1015, "EUROPESHIPOPTIONS"), /* EUROPE_SHIP_OPTIONS_SECTION */
    STRING(0x1027, "SOMEBOYCOTT"), /* SOME_BOYCOTT_SECTION */
    STRING(0x1033, "KISSUP"), /* LIFT_BOYCOTT_SECTION */
    STRING(0x103a, "KISSSORRY"), /* LIFT_BOYCOTT_UNAFFORDABLE_SECTION */
    /* EUROPE_PRESSED_SHIP: word: EUROPE_SELECTED_SHIP at the press on a ship */
    WORDS(0x1044, europe_pressed_ship_1044),
    STRING(0x1046, "("), /* EUROPE_ARM_OPEN_PARENTHESIS */
    STRING(0x1048, ")"), /* EUROPE_ARM_CLOSE_PARENTHESIS */
    STRING(0x104a, "EUROPEARM"), /* EUROPE_ARM_SECTION */
    STRING(0x1054, "ARMOPTIONS"), /* ARM_OPTIONS_SECTION */
    STRING(0x105f, "TAXOPTIONS"), /* TAX_OPTIONS_SECTION */
    STRING(0x106a, "TEAPARTY"), /* TEA_PARTY_SECTION */
    STRING(0x1073, "KINGRECRUIT"), /* KING_RECRUIT_SECTION */
    STRING(0x107f, "|   "), /* COST_SEPARATOR */
    STRING(0x1084, "KINGNO"), /* KING_NO_SECTION */
    STRING(0x108b, "KINGFUND"), /* KING_FUND_SECTION */
    STRING(0x1094, "KINGTAX"), /* KING_TAX_SECTION */
    STRING(0x109c, "KINGNOTHING"), /* KING_NOTHING_SECTION */
    STRING(0x10a8, "KINGLOWER"), /* KING_LOWER_SECTION */
    STRING(0x10b2, "KINGRAISE"), /* KING_RAISE_SECTION */
    STRING(0x10bc, "KINGWELCOME0"),
    STRING(0x10c9, "KINGGOAWAY"),
    STRING(0x10d4, "AUDIENCE"),
    STRING(0x10dd, "KINGBLESS"),
    STRING(0x10e7, "KINGLAUGH"),
    STRING(0x10f1, "LOSTCITY0"), /* LOST_CITY_RECRUIT_SECTION */
    STRING(0x10fb, "RECRUITCHOOSE"), /* RECRUIT_CHOOSE_SECTION */
    STRING(0x1109, "RECRUIT"), /* RECRUIT_SECTION */
    STRING(0x1111, "PURCHASE"), /* PURCHASE_SECTION */
    STRING(0x111a, "|   "), /* COST_SEPARATOR_2 */
    STRING(0x111f, "REALLYBUY"), /* REALLY_BUY_SECTION */
    STRING(0x1129, "TUTORIAL17"), /* EUROPE_TUTORIAL_SECTION */
    STRING(0x1134, "KINGNEWWAR"), /* KING_NEW_WAR_SECTION */
    STRING(0x113f, "KINGVICTORY"), /* KING_VICTORY_SECTION */
    STRING(0x114b, "COUNTRIES"), /* COUNTRIES_SECTION */
    STRING(0x1155, "KINGWIFE"), /* KING_WIFE_SECTION */
    STRING(0x115e, "ORDINAL"), /* ORDINAL_SECTION */
    STRING(0x1166, "KINGWAR"), /* KING_WAR_SECTION */
    STRING(0x116e, "COUNTRIES"), /* COUNTRIES_SECTION_2 */
    STRING(0x1178, "KINGNAVACT"), /* KING_NAVIGATION_ACT_SECTION */
    STRING(0x1183, "KINGSTAMPACT"), /* KING_STAMP_ACT_SECTION */
    STRING(0x1190, "UNREST"), /* UNREST_SECTION */
    STRING(0x1197, "TUTORIAL5"), /* IMMIGRANT_TUTORIAL_SECTION */
    ZERO(0x11a1, 1),
    STRING(0x11a2, "REPORT"), /* REPORT_PICTURE_NAME */
    STRING(0x11a9, "(%d of %d)"), /* REPORT_OF_FORMAT */
    STRING(0x11b4, "$"), /* REPORT_DOLLAR */
    STRING(0x11b6, "FOREIGNNOTAVAIL"), /* FOREIGN_NOT_AVAILABLE_SECTION */
    STRING(0x11c6, "WOODPANL"), /* SCORE_PICTURE_NAME */
    STRING(0x11cf, "SCORE"), /* EXPLOITS_SPRITE_PREFIX */
    STRING(0x11d5, "0"), /* EXPLOITS_SPRITE_ZERO */
    STRING(0x11d7, "WOODPAN2"), /* EXPLOITS_PICTURE_NAME */
    STRING(0x11e0, "EXPLOITS"), /* EXPLOITS_SECTION */
    STRING(0x11e9, "SCORE"), /* EXPLOITS_RANKS_SECTION */
    STRING(0x11ef, "rb"), /* HALL_OF_FAME_READ_MODE */
    STRING(0x11f2, "HALLFAME.DAT"), /* HALL_OF_FAME_FILE */
    STRING(0x11ff, "WOODPANL"), /* HALL_OF_FAME_PICTURE_NAME */
    STRING(0x1208, "INDEPENDENT"), /* INDEPENDENT_SECTION */
    STRING(0x1214, "NAMES"), /* NAMES_FILE_NAME */
    STRING(0x121a, "--- "), /* HALL_OF_FAME_RATING_BEFORE */
    STRING(0x121f, " ---"), /* HALL_OF_FAME_RATING_AFTER */
    STRING(0x1224, "wb"), /* HALL_OF_FAME_WRITE_MODE */
    STRING(0x1227, "HALLFAME.DAT"), /* HALL_OF_FAME_FILE_2 */
    STRING(0x1234, "CC-"), /* CONGRESS_SPRITE_PREFIX */
    STRING(0x1238, "0"), /* CONGRESS_SPRITE_ZERO */
    /* FATHER_DISPLAY_ORDER: a byte per father: the Continental Congress's order */
    BYTES(0x123a, father_display_order_123a),
    STRING(0x1253, "CCBKGD"), /* CONGRESS_PICTURE_NAME */
    STRING(0x125a, "FREEDOM"), /* FREEDOM_SECTION */
    STRING(0x1262, "WHICHFREEDOM"), /* WHICH_FREEDOM_SECTION */
    STRING(0x126f, "AMBUSHHINT"), /* AMBUSH_HINT_SECTION */
    STRING(0x127a, "CONSIDER"), /* CONSIDER_SECTION */
    ZERO(0x1283, 1),
    STRING(0x1284, "SEIZURE"), /* SEIZURE_SECTION */
    STRING(0x128c, "SUCCESSION"), /* SUCCESSION_SECTION */
    STRING(0x1297, "SEIZURESEA"), /* SEIZURE_SEA_SECTION */
    STRING(0x12a2, "SEIZURELAND"), /* SEIZURE_LAND_SECTION */
    STRING(0x12ae, "TORYUPRISING"), /* TORY_UPRISING_SECTION */
    STRING(0x12bb, "INVASION"), /* INVASION_SECTION */
    STRING(0x12c4, "INTERVENE"), /* INTERVENE_SECTION */
    STRING(0x12ce, "MERCS"), /* MERCS_SECTION */
    STRING(0x12d4, "FRIEND"), /* FRIEND_SECTION */
    STRING(0x12db, "INTERVENTION"), /* INTERVENTION_SECTION */
    STRING(0x12e8, "DECOIND"), /* DECLARATION_PICTURE_NAME */
    STRING(0x12f0, "DEC-UPP0"), /* DECLARATION_UPPER_SPRITE */
    STRING(0x12f9, "DEC-LOW0"), /* DECLARATION_LOWER_SPRITE */
    STRING(0x1302, "DEC-SQIG"), /* DECLARATION_FLOURISH_SPRITE */
    STRING(0x130b, "INDEPENDENCE"), /* INDEPENDENCE_SECTION */
    STRING(0x1318, "KINGBUY"), /* KING_BUY_SECTION */
    STRING(0x1320, "KINGMOBILIZE"), /* KING_MOBILIZE_SECTION */
    STRING(0x132d, "MOBILIZE"), /* MOBILIZE_SECTION */
    STRING(0x1336, "MOBILIZE2"), /* MOBILIZE_2_SECTION */
    STRING(0x1340, "MERCENARIES"), /* MERCENARIES_SECTION */
    STRING(0x134c, "MERCENARIES"), /* MERCENARIES_SECTION_2 */
    STRING(0x1358, "REBELUP50"), /* REBEL_UP_50_SECTION */
    STRING(0x1362, "REBELUP"), /* REBEL_UP_SECTION */
    STRING(0x136a, "REBELDOWN"), /* REBEL_DOWN_SECTION */
    STRING(0x1374, "ALREADYREVOLUTION"), /* ALREADY_REVOLUTION_SECTION */
    STRING(0x1386, "TOOTORY"), /* TOO_TORY_SECTION */
    STRING(0x138e, "MULTIREV"), /* MULTI_REVOLUTION_SECTION */
    STRING(0x1397, "DECLARE"), /* DECLARE_SECTION */
    ZERO(0x139f, 1),
    STRING(0x13a0, "CANNOTATTACK"),
    STRING(0x13ad, "WHACKINDIANS"),
    STRING(0x13ba, "HAVETREATY"),
    STRING(0x13c5, "SNEAK"),
    STRING(0x13cb, "CANCELPEACE"),
    STRING(0x13d7, "DECLAREWAR"),
    STRING(0x13e2, "NODOCKS"),
    STRING(0x13ea, "LANDFALL"),
    STRING(0x13f3, "LANDFALL2"),
    STRING(0x13fd, "EUROPENOTLEAVE"),
    STRING(0x140c, "SAILHOME"),
    STRING(0x1415, "SHIPCOMBAT"),
    STRING(0x1420, "SHIPLAKE"),
    STRING(0x1429, "LANDFIRST"),
    ZERO(0x1433, 1),
    STRING(0x1434, "\?"), /* COLONY_NAME_UNKNOWN */
    STRING(0x1436, "ENGLISH"), /* COLONY_NAMES_ENGLISH */
    STRING(0x143e, "FRENCH"),
    STRING(0x1445, "SPANISH"),
    STRING(0x144d, "DUTCH"),
    STRING(0x1453, "COLONY"), /* COLONY_NAMES_FILE */
    STRING(0x145a, "USEDUPTOOLS"), /* USED_UP_TOOLS_SECTION */
    STRING(0x1466, "CLEARCUT"), /* CLEAR_CUT_SECTION */
    STRING(0x146f, "COLONY"), /* NAME_COLONY_SECTION */
    STRING(0x1476, "ROUTELOOP"), /* ROUTE_LOOP_SECTION */
    STRING(0x1480, "WAREHOUSEFULL"), /* WAREHOUSE_FULL_SECTION_2 */
    STRING(0x148e, "LOOTCASH"), /* LOOT_CASH_SECTION */
    BYTES(0x1497, unnamed_1497),
    ZERO(0x14ba, 2), /* STATUS_BACKGROUND: word: a surface record under the status line, or 0 */
    STRING(0x14bc, "MENUCOLR.SS"),
    STRING(0x14c8, "INDIANBURN"), /* INDIAN_BURN_SECTION (natives.h) */
    ZERO(0x14d3, 1),
    STRING(0x14d4, "EXTINCT"), /* EXTINCT_SECTION (natives.h) */
    STRING(0x14dc, "INDIANSURPRISE"), /* INDIAN_SURPRISE_SECTION (natives.h) */
    STRING(0x14eb, "Tribe: %d\n"),
    STRING(0x14f6, "INDIANGRUDGE"), /* TORY_TRIBE_SECTION (natives.h) */
    STRING(0x1503, "Village %d\n"),
    STRING(0x150f, "Stats\n"),
    STRING(0x1516, "Unit %d (%d, %d)\n"),
    STRING(0x1528, "Finished\n"),
    STRING(0x1532, "MISSION0"),
    STRING(0x153b, "HERESY0"), /* HERESY_WON_SECTION (natives.h) */
    STRING(0x1543, "HERESY1"), /* HERESY_LOST_SECTION (natives.h) */
    STRING(0x154b, "%Fs %d %d\n"),
    STRING(0x1556, "TRADEWHICH"),
    STRING(0x1561, "BADCARGO"),
    STRING(0x156a, "BADHAGGLE1"),
    STRING(0x1575, "TRADE0"),
    STRING(0x157c, "BADHAGGLE0"),
    STRING(0x1587, "BRING"),
    STRING(0x158d, "BADHAGGLE3"),
    STRING(0x1598, "DEFICIT"),
    STRING(0x15a0, "BUYWHICH"),
    STRING(0x15a9, "BUY0"),
    STRING(0x15ae, "NOTENOUGH"),
    STRING(0x15b8, "BADHAGGLE2"),
    STRING(0x15c3, "KILLWAGONS"), /* KILL_WAGONS_SECTION (natives.h) */
    STRING(0x15ce, "MADATWAGONS"), /* MAD_AT_WAGONS_SECTION (natives.h) */
    STRING(0x15da, "GRUDGEWAGONS"), /* GRUDGE_WAGONS_SECTION (natives.h) */
    STRING(0x15e7, "MAD"),
    STRING(0x15eb, "CRIMINAL"),
    STRING(0x15f4, "TEACHCONVERT"), /* TEACH_CONVERT_SECTION (natives.h) */
    STRING(0x1601, "MASTER"),
    STRING(0x1608, "ALREADY"),
    STRING(0x1610, "SLOW"),
    STRING(0x1615, "LEARNSTAY"), /* LEARN_STAY_SECTION (natives.h) */
    STRING(0x161f, "LATER"),
    STRING(0x1625, "DONE"),
    STRING(0x162a, "LEARN"),
    STRING(0x1630, "CHIEFHOWDY"), /* CHIEF_HOWDY_SECTION (natives.h) */
    STRING(0x163b, "CHIEFGUIDES"), /* CHIEF_GUIDES_SECTION (natives.h) */
    STRING(0x1647, "WELLSEASONED"), /* WELL_SEASONED_SECTION (natives.h) */
    STRING(0x1654, "CHIEFAREA"), /* CHIEF_AREA_SECTION (natives.h) */
    STRING(0x165e, "CHIEFGIFT"), /* CHIEF_GIFT_SECTION (natives.h) */
    STRING(0x1668, "CHIEFKILL"), /* CHIEF_KILL_SECTION (natives.h) */
    STRING(0x1672, "CHIEFBORED"), /* CHIEF_BORED_SECTION (natives.h) */
    STRING(0x167d, "EXTORTLAUGH"), /* EXTORT_LAUGH_SECTION (natives.h) */
    STRING(0x1689, "EXTORTNO"), /* EXTORT_NO_SECTION (natives.h) */
    STRING(0x1692, "EXTORTPOOR"), /* EXTORT_POOR_SECTION (natives.h) */
    STRING(0x169d, "EXTORTSTUFF"), /* EXTORT_STUFF_SECTION (natives.h) */
    STRING(0x16a9, "INDIANWARPATH"), /* WAR_PATH_SECTION (natives.h) */
    STRING(0x16b7, "NOCONTACT"), /* NO_CONTACT_SECTION (natives.h) */
    STRING(0x16c1, "INDIANWARPATH2"), /* WAR_PATH_PRICE_SECTION (natives.h) */
    STRING(0x16d0, "UNFORTUNATE"), /* UNFORTUNATE_SECTION (natives.h) */
    STRING(0x16dc, "ALREADYSMITE"), /* ALREADY_SMITE_SECTION (natives.h) */
    STRING(0x16e9, "INDIANWARFARE"), /* INDIAN_WARFARE_SECTION (natives.h) */
    STRING(0x16f7, "DONTKNOWSHIPS"), /* DONT_KNOW_SHIPS_SECTION (natives.h) */
    STRING(0x1705, "MADATSHIPS"), /* MAD_AT_SHIPS_SECTION (natives.h) */
    STRING(0x1710, "VILLAGE"),
    STRING(0x1718, "WAR"),
    STRING(0x171c, "BAD"),
    STRING(0x1720, "MEDIUM"),
    STRING(0x1727, "SAVAGE"),
    STRING(0x172e, "HAPPY"),
    ZERO(0x1734, 8), /* AI_COLONIES_WITH_GOODS: a word per European nation: counted up for each colony */
    ZERO(0x173c, 2), /* AI_REGIONS_TO_TAKE: words: a bit per land region: foreign colonies the nation */
    ZERO(0x173e, 2), /* AI_REGIONS_TO_SETTLE: or settle next to (settlers wanted) */
    ZERO(0x1740, 2), /* AI_UNKNOWN_1740: word: cleared at each computer player's turn */
    STRING(0x1742, "AI1"),
    STRING(0x1746, "AI2"),
    STRING(0x174a, "AI3"),
    STRING(0x174e, "AI4"),
    STRING(0x1752, "AI5"),
    STRING(0x1756, "AI6"),
    STRING(0x175a, "AI7"),
    STRING(0x175e, "AI8"),
    STRING(0x1762, "a"),
    STRING(0x1764, "b"),
    STRING(0x1766, "c"),
    STRING(0x1768, "d"),
    STRING(0x176a, "e"),
    STRING(0x176c, "h"),
    STRING(0x176e, "i"),
    STRING(0x1770, "j"),
    STRING(0x1772, "k"),
    STRING(0x1774, "l"),
    STRING(0x1776, "m"),
    STRING(0x1778, "AI9"),
    STRING(0x177c, "AI10"),
    STRING(0x1781, "AI11"),
    STRING(0x1786, "LOOTFOREIGN"),
    STRING(0x1792, "AI12"),
    STRING(0x1797, "AI13"),
    STRING(0x179c, "AI14"),
    STRING(0x17a1, "AI15"),
    STRING(0x17a6, "AI16"),
    STRING(0x17ab, "AI17"),
    STRING(0x17b0, "AI18"),
    STRING(0x17b5, "AI19"),
    STRING(0x17ba, "Pass, Unit, Special"),
    STRING(0x17ce, "CLASS, Locx, Locy"),
    STRING(0x17e0, "KINGTAX"),
    STRING(0x17e8, "USA"), /* USA_SUFFIX (diplomacy.h) */
    STRING(0x17ec, "INDIANPEACE"), /* INDIAN_PEACE_SECTION (diplomacy.h) */
    STRING(0x17f8, "INDIANCOME"), /* INDIAN_COME_SECTION (diplomacy.h) */
    STRING(0x1803, "INDIANWELCOME"), /* INDIAN_WELCOME_SECTION (diplomacy.h) */
    STRING(0x1811, "INDIANSHUN"), /* INDIAN_SHUN_SECTION (diplomacy.h) */
    STRING(0x181c, "INDIANBEGFOOD"), /* INDIAN_BEG_FOOD_SECTION (diplomacy.h) */
    STRING(0x182a, "INDIANSCONVERT"), /* INDIANS_CONVERT_SECTION (diplomacy.h) */
    STRING(0x1839, "INDIANGIVEFOOD"), /* INDIAN_GIVE_FOOD_SECTION (diplomacy.h) */
    STRING(0x1848, "INDIANGIVESTUFF"), /* INDIAN_GIVE_STUFF_SECTION (diplomacy.h) */
    STRING(0x1858, "INDIANCOMMENT"), /* INDIAN_COMMENT_SECTION (diplomacy.h) */
    STRING(0x1866, "INDIANCITY"), /* INDIAN_CITY_SECTION (diplomacy.h) */
    STRING(0x1871, "INDIANWAGONS"), /* INDIAN_WAGONS_SECTION (diplomacy.h) */
    STRING(0x187e, "GREAT"), /* GREAT_SECTION (diplomacy.h) */
    STRING(0x1884, "MEEKNESS"), /* MEEKNESS_SECTION (diplomacy.h) */
    STRING(0x188d, "SIGNTREATY"), /* SIGN_TREATY_SECTION (diplomacy.h) */
    STRING(0x1898, "CANCELTREATY"), /* CANCEL_TREATY_SECTION (diplomacy.h) */
    STRING(0x18a5, "DECLAREWAR"), /* DECLARE_WAR_SECTION (diplomacy.h) */
    STRING(0x18b0, "MEEK"), /* MEEK_SUFFIX (diplomacy.h) */
    STRING(0x18b5, "MANLY"), /* MANLY_SUFFIX (diplomacy.h) */
    STRING(0x18bb, "KINGS"), /* KINGS_SUFFIX (diplomacy.h) */
    STRING(0x18c1, "DEEDS"), /* DEEDS_SUFFIX (diplomacy.h) */
    STRING(0x18c7, "HELLO"), /* HELLO_SECTION (diplomacy.h) */
    STRING(0x18cd, "AHOY"), /* AHOY_SUFFIX (diplomacy.h) */
    STRING(0x18d2, "FIRST"), /* FIRST_SUFFIX (diplomacy.h) */
    STRING(0x18d8, "HELLOUSA"), /* HELLO_USA_SECTION (diplomacy.h) */
    STRING(0x18e1, "APOSTATES"), /* APOSTATES_SECTION (diplomacy.h) */
    STRING(0x18eb, "HEATHEN"), /* HEATHEN_SECTION (diplomacy.h) */
    STRING(0x18f3, "LEADER"), /* LEADER_SUFFIX (diplomacy.h) */
    STRING(0x18fa, "PIRACY"), /* PIRACY_SECTION (diplomacy.h) */
    STRING(0x1901, "LEADER"), /* LEADER_SUFFIX_2 (diplomacy.h) */
    STRING(0x1908, "SIEGES"), /* SIEGES_SECTION (diplomacy.h) */
    STRING(0x190f, "LEADER"), /* LEADER_SUFFIX_3 (diplomacy.h) */
    STRING(0x1916, "TRIBUTE"), /* TRIBUTE_SECTION (diplomacy.h) */
    STRING(0x191e, "LEADER2"), /* LEADER2_SUFFIX_2 (diplomacy.h) */
    STRING(0x1926, "WANTSTUFF"), /* WANT_STUFF_SECTION (diplomacy.h) */
    STRING(0x1930, "PROVOKE"), /* PROVOKE_SECTION (diplomacy.h) */
    STRING(0x1938, "LEADER2"), /* LEADER2_SUFFIX_3 (diplomacy.h) */
    STRING(0x1940, "WARMANLY"), /* WAR_MANLY_SECTION (diplomacy.h) */
    STRING(0x1949, "LEADER2"), /* LEADER2_SUFFIX_4 (diplomacy.h) */
    STRING(0x1951, "RID"), /* RID_SECTION (diplomacy.h) */
    STRING(0x1955, "LEADER2"), /* LEADER2_SUFFIX_5 (diplomacy.h) */
    STRING(0x195d, "WORTHY"), /* WORTHY_SECTION (diplomacy.h) */
    STRING(0x1964, "PEACE"), /* PEACE_SECTION (diplomacy.h) */
    STRING(0x196a, "MEEK"), /* MEEK_SUFFIX_2 (diplomacy.h) */
    STRING(0x196f, "GIVECASH"), /* GIVE_CASH_SECTION (diplomacy.h) */
    STRING(0x1978, "WAR"), /* WAR_SECTION (diplomacy.h) */
    STRING(0x197c, "LEADER2"), /* LEADER2_SUFFIX_6 (diplomacy.h) */
    STRING(0x1984, "OLDPEACE"), /* OLD_PEACE_SECTION (diplomacy.h) */
    STRING(0x198d, "PEACEUSA"), /* PEACE_USA_SECTION (diplomacy.h) */
    STRING(0x1996, "NOTHINGWITHDRAW"), /* NOTHING_WITHDRAW_SECTION (diplomacy.h) */
    STRING(0x19a6, "WITHDRAW"), /* WITHDRAW_SECTION (diplomacy.h) */
    STRING(0x19af, "NOTWITHDRAW"), /* NOT_WITHDRAW_SECTION (diplomacy.h) */
    STRING(0x19bb, "MAYBEWITHDRAW"), /* MAYBE_WITHDRAW_SECTION (diplomacy.h) */
    STRING(0x19c9, "WITHDRAW"), /* WITHDRAW_SECTION_2 (diplomacy.h) */
    STRING(0x19d2, "WAR"), /* WAR_SECTION_2 (diplomacy.h) */
    STRING(0x19d6, "MANLY"), /* MANLY_SUFFIX_2 (diplomacy.h) */
    STRING(0x19dc, "LEADER2"), /* LEADER2_SUFFIX_7 (diplomacy.h) */
    STRING(0x19e4, "GIFTS"), /* GIFTS_SECTION (diplomacy.h) */
    STRING(0x19ea, "PROVOKE"), /* PROVOKE_SECTION_2 (diplomacy.h) */
    STRING(0x19f2, "THREATS"), /* THREATS_SECTION (diplomacy.h) */
    STRING(0x19fa, "MILITARY"), /* MILITARY_SECTION (diplomacy.h) */
    STRING(0x1a03, "NOCONTACT"), /* NO_CONTACT_SECTION (diplomacy.h) */
    STRING(0x1a0d, "ALREADYSMITE"), /* ALREADY_SMITE_SECTION (diplomacy.h) */
    STRING(0x1a1a, "SMITEINDIANS"), /* SMITE_INDIANS_SECTION (diplomacy.h) */
    STRING(0x1a27, "SMITEEUROPE"), /* SMITE_EUROPE_SECTION (diplomacy.h) */
    STRING(0x1a33, "UNFORTUNATE"), /* UNFORTUNATE_SECTION (diplomacy.h) */
    STRING(0x1a3f, "MERCENARY"), /* MERCENARY_SECTION (diplomacy.h) */
    STRING(0x1a49, "SHIPRUN"), /* SHIP_RUN_SECTION (diplomacy.h) */
    STRING(0x1a51, "SHIPSLOW"), /* SHIP_SLOW_SECTION (diplomacy.h) */
    STRING(0x1a5a, "SHIPSLOW"), /* SHIP_SLOW_SECTION_2 (diplomacy.h) */
    ZERO(0x1a63, 1),
    STRING(0x1a64, "SCOUTCOLONY"), /* SCOUT_COLONY_SECTION (diplomacy.h) */
    STRING(0x1a70, "NOMAYORSDURINGREV"), /* NO_MAYORS_SECTION (diplomacy.h) */
    STRING(0x1a82, "LOSTOURSCOUTS"), /* LOST_OUR_SCOUTS_SECTION (diplomacy.h) */
    STRING(0x1a90, "LOSTTHEIRSCOUTS"), /* LOST_THEIR_SCOUTS_SECTION (diplomacy.h) */
    STRING(0x1aa0, "TRADEATWAR"), /* TRADE_AT_WAR_SECTION (diplomacy.h) */
    STRING(0x1aab, "LEADER2"), /* LEADER2_SUFFIX (diplomacy.h) */
    STRING(0x1ab3, "TRADEMERCANTILISM"), /* TRADE_MERCANTILISM_SECTION (diplomacy.h) */
    STRING(0x1ac5, "TRADENOCARGO"), /* TRADE_NO_CARGO_SECTION (diplomacy.h) */
    STRING(0x1ad2, "TRADEWHICH"), /* TRADE_WHICH_SECTION (diplomacy.h) */
    STRING(0x1add, "TRADENOWANT"), /* TRADE_NO_WANT_SECTION (diplomacy.h) */
    STRING(0x1ae9, "TRADEWITH"), /* TRADE_WITH_SECTION (diplomacy.h) */
    STRING(0x1af3, "NOWARSDURINGREV"), /* NO_WARS_SECTION (diplomacy.h) */
    ZERO(0x1b03, 1),
    /* COMBAT_ANALYSIS_X: words: where combat_show_analysis shows its box (-1) (combat.h) */
    WORDS(0x1b04, combat_analysis_x_1b04),
    BYTES(0x1b06, combat_analysis_y_1b06), /* COMBAT_ANALYSIS_Y (combat.h) */
    STRING(0x1b08, "PICKACARGO"),
    STRING(0x1b13, "LOOTCAPTURE"),
    STRING(0x1b1f, "WAGONCAPTURE"),
    STRING(0x1b2c, "COLONISTCAPTURE2"),
    STRING(0x1b3d, "COLONISTCAPTURE"),
    STRING(0x1b4d, "DEMOTE"),
    STRING(0x1b54, "ARTILLERY"),
    STRING(0x1b5e, "ARTILLERY2"),
    STRING(0x1b69, "CARGOCAPTURE"),
    STRING(0x1b76, "SHIPDAMAGE"),
    STRING(0x1b81, "SHIPSUNK"),
    STRING(0x1b8a, "RAIDWREAK"),
    STRING(0x1b94, "RAIDSTORES"),
    STRING(0x1b9f, "RAIDBURN"),
    STRING(0x1ba8, "RAIDSHIP"),
    STRING(0x1bb1, "RAIDGOLD"),
    STRING(0x1bba, "RAIDNOTHING"),
    STRING(0x1bc6, "CONTINENTAL"),
    STRING(0x1bd2, "VETERAN"),
    STRING(0x1bda, "VALOR"),
    STRING(0x1be0, "CASHTREASURE"),
    STRING(0x1bed, "KINGGALLEON"), /* COMBAT_KINGGALLEON_SECTION (combat.h) */
    STRING(0x1bf9, "3"),
    STRING(0x1bfb, "2"),
    STRING(0x1bfd, "LOOTCASH"),
    STRING(0x1c06, "HALF"),
    STRING(0x1c0b, "EVASIVE"),
    STRING(0x1c13, "EUROPEWIN"),
    STRING(0x1c1d, "EUROPELOSE"),
    STRING(0x1c28, "BURNED"),
    STRING(0x1c2f, "BURNED2"),
    STRING(0x1c37, "BURNED3"),
    STRING(0x1c3f, "HOWTOWIN"),
    STRING(0x1c48, "CAPTURED3"),
    STRING(0x1c52, "CAPTURED"),
    STRING(0x1c5b, "CAPTURED2"),
    STRING(0x1c65, "INDIANBURNCOLONY"),
    STRING(0x1c76, "INDIANBURNCOLONY2"),
    STRING(0x1c88, "INDIANWINCOLONY"),
    STRING(0x1c98, "INDIANWINCOLONY2"),
    STRING(0x1ca9, "INDIANWIN0"), /* COMBAT_INDIANWIN0_SECTION (combat.h) */
    STRING(0x1cb4, "INDIANLOSE"),
    STRING(0x1cbf, "INDIANSLAVES"),
    STRING(0x1ccc, "LOOT"),
    STRING(0x1cd1, "LOOT2"),
    STRING(0x1cd7, "INDIANBOW"),
    STRING(0x1ce1, "Bad defense"), /* COMBAT_BAD_DEFENSE_TEXT (combat.h) */
    ZERO(0x1ced, 1),
    STRING(0x1cee, "SAILPORT"), /* SAIL_PORT_SECTION */
    STRING(0x1cf7, "TRAVELPLACE"), /* TRAVEL_PLACE_SECTION */
    STRING(0x1d03, "TRADESTART"), /* TRADE_START_SECTION */
    STRING(0x1d0e, "TRADENONE"), /* TRADE_NONE_SECTION */
    STRING(0x1d18, "TRADENONE2"), /* TRADE_NONE_OF_TYPE_SECTION */
    STRING(0x1d23, "SAILPORT"), /* STOP_SAIL_PORT_SECTION */
    STRING(0x1d2c, "TRAVELPLACE"), /* STOP_TRAVEL_PLACE_SECTION */
    STRING(0x1d38, "0.  "), /* TRADE_STOP_NUMBER_WIDTH_TEXT */
    STRING(0x1d3d, "CARGOLOAD"), /* CARGO_LOAD_SECTION */
    STRING(0x1d47, "CARGOUNLOAD"), /* CARGO_UNLOAD_SECTION */
    STRING(0x1d53, "TRADENAME"), /* TRADE_RENAME_SECTION */
    STRING(0x1d5d, "TRADESELECT"), /* TRADE_SELECT_SECTION */
    ZERO(0x1d69, 1), /* TRADE_ROUTE_LAST_EDITED: signed byte: the route the editor last opened */
    STRING(0x1d6a, "TRADEMANY"), /* TRADE_MANY_SECTION */
    STRING(0x1d74, "TRADETYPE"), /* TRADE_TYPE_SECTION */
    STRING(0x1d7e, "TRADENAMES"), /* TRADE_NAMES_SECTION */
    STRING(0x1d89, " A"), /* TRADE_NAME_SUFFIX */
    STRING(0x1d8c, "TRADENAME"), /* TRADE_NAME_SECTION */
    STRING(0x1d96, "TRADEDELETE"), /* TRADE_DELETE_SECTION */
    STRING(0x1da2, "SUREDELETE"), /* SURE_DELETE_SECTION */
    ZERO(0x1dad, 1),
    STRING(0x1dae, "LOSTCITY"), /* LOST_CITY_SECTION */
    STRING(0x1db7, "BURIAL"), /* BURIAL_SECTION */
    STRING(0x1dbe, "SCREWED"), /* SCREWED_SECTION */
    ZERO(0x1dc6, 1), /* RUMOURS_EXPLORED: byte: the rumours explored (and rolls again), all nations */
    /* LOST_CITIES_FOUND: byte: the treasures of lost cities found (at most 7) */
    BYTES(0x1dc7, lost_cities_found_1dc7),
    ZERO(0x1dd2, 2), /* PATH_UNIT_TYPE: word: the unit type moving */
    ZERO(0x1dd4, 2), /* PATH_FLAT_COST: word: every step costs 1 (as on a road) */
    WORDS(0x1dd6, path_nation_1dd6), /* PATH_NATION: word: the nation moving (-1: none) */
    STRING(0x1dd8, "(%d,%d)-(%d,%d) %d == %d"), /* PATH_DEBUG_LOCAL_FORMAT */
    ZERO(0x1df1, 1),
    ZERO(0x1df2, 2), /* PATH_DEBUG_LOCAL: words: show the local search's (the coarse search's) */
    ZERO(0x1df4, 2), /* PATH_DEBUG_COARSE: costs on the map (cleared after each step) */
    STRING(0x1df6, "Far: %d(%d,%d) to (%d,%d) / (%d, %d) off (%d, %d)"), /* PATH_DEBUG_COARSE_FORMAT */
    STRING(0x1e28, "Two"),
    STRING(0x1e2c, "Three"),
    STRING(0x1e32, "Four"),
    STRING(0x1e37, "Five"),
    STRING(0x1e3c, "Six"),
    STRING(0x1e40, "Seven"),
    STRING(0x1e46, "Bachunga\n"), /* REGION_LABELS_FULL_TEXT */
    STRING(0x1e50, "AMERICA.MOV"),
    STRING(0x1e5c, "wb"),
    STRING(0x1e5f, "AMERICA.MOV"),
    BYTES(0x1e6b, unnamed_1e6b),
    STRING(0x1e71, "AMERICA.MOV"),
    ZERO(0x1e7d, 1),
    /* WORLD_OPTIONS: words: the CUSTOMIZE NEW WORLD choice (0-2) per option (Land Mass, Land Form,
     * Temperature, */
    WORDS(0x1e7e, world_options_1e7e),
    STRING(0x1e88, "TRIBES"), /* TRIBES_SECTION_NAME */
    STRING(0x1e8f, "NAMES"), /* TRIBES_NAMES_FILE_NAME */
    STRING(0x1e95, "TRIBE.TXT"), /* TRIBE_FILE_NAME */
    STRING(0x1e9f, "P"), /* TRIBE_FILE_SUFFIX */
    ZERO(0x1ea1, 1),
    /* SELECTED_UNIT_BLINKS: word: the selected unit is drawn blinking (off while */
    WORDS(0x1ea2, selected_unit_blinks_1ea2),
    ZERO(0x1ea4, 1), /* DRAW_SPRITE_OFFSET_X: bytes: added to a full-size PHYS0 sprite's position (the */
    ZERO(0x1ea5, 1), /* DRAW_SPRITE_OFFSET_Y: quarters of a coast tile) */
    ZERO(0x1ea6, 4), /* PEDIA_ENTRY_NAMES: far pointers: a word per entry, a string table index */
    ZERO(0x1eaa, 4), /* PEDIA_ENTRY_KINDS: a byte per entry: 0 goods, 1 unit, 2 terrain, 3 job, 4 building, */
    ZERO(0x1eae, 4), /* PEDIA_ENTRY_SUBTYPES: a byte per entry: which of its kind */
    STRING(0x1eb2, "PEDIA"), /* PEDIA_TEXT_SECTION */
    STRING(0x1eb8, "PEDIA"), /* PEDIA_TEXT_FILE */
    STRING(0x1ebe, "PEDIA"), /* PEDIA_MESSAGE_FILE */
    STRING(0x1ec4, "WOODPANL"), /* WOOD_PANEL_PICTURE */
    STRING(0x1ecd, "CARGO"), /* PEDIA_SECTION_CARGO */
    STRING(0x1ed3, "UNIT"),
    STRING(0x1ed8, "/"), /* PEDIA_SLASH */
    STRING(0x1eda, "/"),
    STRING(0x1edc, "TERRAIN"),
    /* PEDIA_FOREST_SPRITES: 3x3 bytes: the PHYS0.SS forest (hills, mountains) sprite of each */
    BYTES(0x1ee4, pedia_forest_sprites_1ee4),
    STRING(0x1ef1, "BUILDING"),
    STRING(0x1efa, "FATHER"),
    STRING(0x1f01, "MISC"),
    STRING(0x1f06, "WDCUT"), /* WOODCUT_PICTURE_PREFIX */
    STRING(0x1f0c, "SS"), /* WOODCUT_PICTURE_EXTENSION */
    STRING(0x1f0f, "FONT-NP"), /* WOODCUT_FONT_NAME */
    STRING(0x1f17, "WOODFRAM"), /* WOODCUT_FRAME_NAME */
    STRING(0x1f20, "NAMEPLAT"), /* WOODCUT_PLATE_NAME */
    STRING(0x1f29, "WOODCUT"), /* WOODCUT_TEXT_SECTION */
    STRING(0x1f31, "WOODCUT"), /* WOODCUT_TEXT_FILE */
    STRING(0x1f39, ": "), /* WOODCUT_YEAR_SEPARATOR */
    BYTES(0x1f3c, message_colors_1f3c), /* MESSAGE_COLORS */
    BYTES(0x1f4a, message_text_colors_1f4a), /* MESSAGE_TEXT_COLORS: 5 words: the text style's colours */
    ZERO(0x1f54, 2), /* MESSAGE_FLAGS: word: flags 1 to 16 (message_set_flag) */
    ZERO(0x1f56, 2), /* MESSAGE_NEXT_FLAGS: word, reset when used: 4 check boxes, 8 the screen not saved, */
    WORDS(0x1f58, message_next_x_1f58), /* MESSAGE_NEXT_X: words: where the next box goes (-1: centred) */
    BYTES(0x1f5a, message_next_y_1f5a), /* MESSAGE_NEXT_Y */
    /* MESSAGE_TRIBE: word: the tribe whose leader is shown (above 7: the king) */
    WORDS(0x1f5c, message_tribe_1f5c),
    WORDS(0x1f5e, message_advisor_1f5e), /* MESSAGE_ADVISOR: word: the advisor shown (MSSn.SS) */
    /* MESSAGE_EUROPEAN: word: the European nation whose portrait is shown (MYRn.SS) */
    WORDS(0x1f60, message_european_1f60),
    ZERO(0x1f62, 2), /* MESSAGE_HIGHLIGHT: word: text drawn in the highlight colour ('{' to '}') */
    /* MESSAGE_GAME_STYLE: word: 1 with the game's style, 0 with the opening's */
    WORDS(0x1f64, message_game_style_1f64),
    /* MESSAGE_HELP_AVAILABLE: word: set before choice lists (train, recruit, purchase, job and production
     * menus, next */
    ZERO(0x1f66, 2),
    ZERO(0x1f68, 2), /* MESSAGE_HELP_REQUESTED: word: message_run ended with F1 (less certain) */
    ZERO(0x1f6a, 2), /* MESSAGE_SHOW_LATER: word: boxes flagged MESSAGE_LATER are not shown at once */
    ZERO(0x1f6c, 6), /* MESSAGE_BOX_BACKGROUND: word: the surface record tiled behind a message (the */
    STRING(0x1f72, "KING"),
    STRING(0x1f77, "IND0A0"),
    STRING(0x1f7e, "MSS0"),
    STRING(0x1f83, "MYR0"),
    STRING(0x1f88, "2"),
    /* MESSAGE_TRANSPARENT: word: no box: what is under it is BACKGROUND_SURFACE */
    WORDS(0x1f8a, message_transparent_1f8a),
    ZERO(0x1f9e, 4), /* MESSAGE_FONT: far pointer: the font of message_load's messages */
    BYTES(0x1fa2, message_arena_size_1fa2), /* MESSAGE_ARENA_SIZE: word */
    STRING(0x1fab, "NUMBER"),
    STRING(0x1fb2, "HEX"),
    STRING(0x1fb6, "0"),
    STRING(0x1fb8, "COUNTRY"),
    STRING(0x1fc0, "YEAR"),
    STRING(0x1fc5, "%"),
    STRING(0x1fc7, "OPTIONS"),
    STRING(0x1fcf, "PROMPT"), /* MESSAGE_DIRECTIVE_PROMPT */
    STRING(0x1fd6, "TEXT"),
    STRING(0x1fdb, "SMALLFONT"),
    STRING(0x1fe5, "Y"),
    STRING(0x1fe7, "X"),
    STRING(0x1fe9, "WIDTH"),
    STRING(0x1fef, "LENGTH"),
    STRING(0x1ff6, "CHECKBOX"),
    STRING(0x1fff, "DEFAULT"),
    ZERO(0x2007, 1),
    ZERO(0x2008, 2), /* MESSAGE_INPUT_MODE: word: 1 while message_show_text_input runs */
    STRING(0x200a, "TEXTCOLR"),
    ZERO(0x2013, 1),
    ZERO(0x2014, 2), /* TEXT_FILE: word: the FILE of the open text file, or 0 (text_file_close) */
    STRING(0x2016, "TXT"),
    STRING(0x201a, "rt"),
    ZERO(0x201d, 1),
    ZERO(0x201e, 2), /* MULTI_ENVIRONMENT */
    STRING(0x2020, ":"), /* WORLD_OPTION_COLON */
    STRING(0x2022, "CUSTOMIZ"), /* WORLD_OPTIONS_PICTURE */
    STRING(0x202b, ":"),
    STRING(0x202d, "DIFFICUL"), /* DIFFICULTY_PICTURE */
    STRING(0x2036, "DIFFICULTY"), /* DIFFICULTY_SECTION */
    STRING(0x2041, ":"),
    STRING(0x2043, "NATIONS"), /* PLAYER_NATION_PICTURE */
    STRING(0x204b, "PICKNATION"), /* PLAYER_NATION_SECTION */
    STRING(0x2056, "rb"), /* CONFIG_READ_MODE */
    STRING(0x2059, "CONFIG.COL"), /* CONFIG_FILE_NAME */
    STRING(0x2064, "COLONIZE"), /* ENVIRONMENT_NAME */
    STRING(0x206d, "MULTI"), /* ENVIRONMENT_MULTI */
    STRING(0x2073, "-/"), /* OPTION_PREFIXES */
    STRING(0x2076, "viceroy"), /* PROGRAM_MAP_NAME */
    STRING(0x207e, "Exit value: %d\n"), /* EXIT_VALUE_FORMAT */
    STRING(0x208e, "rb"), /* MAP_LOAD_MODE */
    STRING(0x2091, "wb"), /* MAP_SAVE_MODE */
    STRING(0x2094, "rb"), /* MAP_SIZE_READ_MODE */
    ZERO(0x2097, 1),
    STRING(0x2098, "game"),
    STRING(0x209d, "menu"),
    ZERO(0x20a2, 4),
    STRING(0x20a6, "view"),
    ZERO(0x20ab, 4),
    STRING(0x20af, "orders"),
    ZERO(0x20b6, 4),
    STRING(0x20ba, "reports"),
    ZERO(0x20c2, 3),
    STRING(0x20c5, "trade"),
    STRING(0x20cb, "cup"),
    ZERO(0x20cf, 4),
    STRING(0x20d3, "pedia"),
    ZERO(0x20d9, 1),
    STRING(0x20da, "terrain"), /* TERRAIN_SHEET_NAME */
    STRING(0x20e2, "COLONY"), /* SAVE_FILE_PREFIX */
    STRING(0x20e9, ".SAV"), /* SAVE_FILE_SUFFIX */
    STRING(0x20ee, "(EMPTY)"), /* SAVE_SLOT_EMPTY */
    STRING(0x20f6, "SAVEGAME"), /* SAVE_GAME_SECTION */
    STRING(0x20ff, "SAVEGOOD"), /* SAVE_GOOD_SECTION */
    STRING(0x2108, "SAVEMEM"), /* SAVE_MEMORY_SECTION */
    STRING(0x2110, "SAVEERROR"), /* SAVE_ERROR_SECTION */
    STRING(0x211a, "LOADGAME"), /* LOAD_GAME_SECTION */
    STRING(0x2123, "LOADGOOD"), /* LOAD_GOOD_SECTION */
    STRING(0x212c, "LOADNOT"), /* LOAD_NOT_SECTION */
    STRING(0x2134, "LOADOLD"), /* LOAD_OLD_SECTION */
    STRING(0x213c, "LOADSIZE"), /* LOAD_SIZE_SECTION */
    STRING(0x2145, "SAVEMEM"), /* LOAD_MEMORY_SECTION */
    STRING(0x214d, "LOADERROR"), /* LOAD_ERROR_SECTION */
    ZERO(0x2157, 1),
    STRING(0x2158, "(More)"), /* FILE_LIST_PREVIOUS */
    STRING(0x215f, "(More)"), /* FILE_LIST_NEXT */
    STRING(0x2166, "AMER2.MP"),
    ZERO(0x216f, 5),
    /* CUSTOM_MAP_CHOSEN: word: a map file other than AMER2.MP was chosen,; MAP_FILE_CHOSEN: word: another
     * map file than AMER2.MP was chosen */
    ZERO(0x2174, 2),
    STRING(0x2176, "wb"), /* FILE_MODE_WRITE */
    ZERO(0x2179, 1),
    STRING(0x217a, "COLONIZE"), /* SAVE_FILE_SIGNATURE */
    STRING(0x2183, "rb"), /* FILE_MODE_READ */
    STRING(0x2186, "rb"), /* FILE_MODE_READ_2 */
    STRING(0x2189, "WOODPANL"), /* WOOD_PANEL_PICTURE_3 */
    STRING(0x2192, "LEADERNAME"), /* LEADER_NAME_SECTION */
    STRING(0x219d, "NATION0A"), /* NATION_INTRODUCTION_SECTION */
    STRING(0x21a6, "MULTI"), /* MULTIPLAYER_SECTION */
    STRING(0x21ac, "SEASONS"), /* NAMES_SEASONS_SECTION */
    STRING(0x21b4, "UNFORESTED"), /* NAMES_UNFORESTED_SECTION */
    STRING(0x21bf, "FORESTED"), /* NAMES_FORESTED_SECTION */
    STRING(0x21c8, "OTHER"), /* NAMES_OTHER_SECTION */
    STRING(0x21ce, "OTHER_NAMES"), /* NAMES_OTHER_NAMES_SECTION */
    STRING(0x21da, "RESOURCE"), /* NAMES_RESOURCE_SECTION */
    STRING(0x21e3, "COUNTRY"), /* NAMES_COUNTRY_SECTION */
    STRING(0x21eb, "NATIONALITY"), /* NAMES_NATIONALITY_SECTION */
    STRING(0x21f7, "NATIONABBREV"), /* NAMES_NATION_ABBREVIATION_SECTION */
    STRING(0x2204, "HOMEPORT"), /* NAMES_HOME_PORT_SECTION */
    STRING(0x220d, "COLONYNAME"), /* NAMES_COLONY_NAME_SECTION */
    STRING(0x2218, "LEADERNAME"), /* NAMES_LEADER_NAME_SECTION */
    STRING(0x2223, "MISSION"), /* NAMES_MISSION_SECTION */
    STRING(0x222b, "DIFFICULTY"), /* NAMES_DIFFICULTY_SECTION */
    STRING(0x2236, "CLASS"), /* NAMES_CLASS_SECTION */
    STRING(0x223c, "BUILDING"), /* NAMES_BUILDING_SECTION */
    STRING(0x2245, "SCENARIO"), /* NAMES_SCENARIO_SECTION */
    STRING(0x224e, "JOB"), /* NAMES_JOB_SECTION */
    STRING(0x2252, "CARGO"), /* NAMES_CARGO_SECTION */
    STRING(0x2258, "UNIT"), /* NAMES_UNIT_SECTION */
    STRING(0x225d, "ORDERS"), /* NAMES_ORDERS_SECTION */
    STRING(0x2264, "ACTIONS"), /* NAMES_ACTIONS_SECTION */
    STRING(0x226c, "VALUES"), /* NAMES_VALUES_SECTION */
    STRING(0x2273, "ATTITUDE"), /* NAMES_ATTITUDE_SECTION */
    STRING(0x227c, "ATTITUDINAL"), /* NAMES_ATTITUDINAL_SECTION */
    STRING(0x2288, "LEVELS"), /* NAMES_LEVELS_SECTION */
    STRING(0x228f, "TRIBES"), /* NAMES_TRIBES_SECTION */
    STRING(0x2296, "FOUNDING"), /* NAMES_FOUNDING_SECTION */
    STRING(0x229f, "FATHERS"), /* NAMES_FATHERS_SECTION */
    STRING(0x22a7, "COLORS"), /* NAMES_COLORS_SECTION */
    STRING(0x22ae, "INFO"), /* LABELS_INFO_SECTION */
    STRING(0x22b3, "MISC"), /* LABELS_MISC_SECTION */
    STRING(0x22b8, "ROUTE"), /* LABELS_ROUTE_SECTION */
    STRING(0x22be, "CMISC"), /* LABELS_COLONY_MISC_SECTION */
    STRING(0x22c4, "CTITLE"), /* LABELS_COLONY_TITLE_SECTION */
    STRING(0x22cb, "CMESSAGE"), /* LABELS_COLONY_MESSAGE_SECTION */
    STRING(0x22d4, "EUROLABEL"), /* LABELS_EUROPE_SECTION */
    STRING(0x22de, "MISCELLANEOUS"), /* PEDIA_MISCELLANEOUS_SECTION */
    STRING(0x22ec, "PEDIA"), /* PEDIA_TEXT_FILE_2 */
    STRING(0x22f2, "KINGLSS"), /* KING_BACKGROUND_PICTURE */
    STRING(0x22fa, "ENGLND"), /* KING_COUNTRY_SHEETS */
    STRING(0x2301, "FRANCE"),
    STRING(0x2308, "SPAIN"),
    STRING(0x230e, "DUTCH"),
    STRING(0x2314, "KING1"), /* KING_SHEET */
    STRING(0x231a, "KINGLOSE"), /* KING_LOSE_SHEET */
    STRING(0x2323, "KINGWIN"), /* KING_WIN_SHEET */
    STRING(0x232b, "FONTKING"), /* KING_FONT_NAME */
    STRING(0x2334, "VICEROY"), /* VICEROY_SECTION */
    STRING(0x233c, "OPENMENU"), /* OPENING_PICTURE */
    STRING(0x2345, "BEGINMENU"), /* BEGIN_MENU_SECTION */
    STRING(0x234f, "AMERICA"), /* AMERICA_SECTION */
    STRING(0x2357, "*.MP"), /* MAP_FILE_PATTERN */
    STRING(0x235c, "MAPTOLOAD"), /* MAP_TO_LOAD_SECTION */
    STRING(0x2366, "GAME"), /* GAME_TEXT_FILE_2 */
    STRING(0x236b, "WOODPANL"), /* WOOD_PANEL_PICTURE_2 */
    STRING(0x2374, "OPENMENU"), /* OPENING_PICTURE_2 */
    STRING(0x237d, "viceroy.pal"), /* PALETTE_FILE_NAME */
    STRING(0x2389, "fontintr"), /* LARGE_FONT_NAME */
    STRING(0x2392, "fonttiny"), /* TINY_FONT_NAME */
    STRING(0x239b, "cursor"), /* MOUSE_ARROW_SHEET_NAME */
    STRING(0x23a2, "woodtile"), /* WOOD_TILE_SHEET_NAME */
    STRING(0x23ab, "parch"), /* PARCHMENT_SHEET_NAME */
    STRING(0x23b1, "opentile"), /* OPENING_TILE_SHEET_NAME */
    STRING(0x23ba, "#SOUND.COL"), /* SOUND_DRIVER_FILE_NAME */
    ZERO(0x23c5, 1),
    ZERO(0x23c6, 4), /* SPRITE_ARENA: far pointer: the block (sprite_arena_create) */
    ZERO(0x23ca, 4), /* SPRITE_ARENA_FREE: long: bytes left */
    ZERO(0x23ce, 2), /* SPRITE_ARENA_COUNT: word: the sheets in it */
    STRING(0x23d0, "phys0"),
    STRING(0x23d6, "icons"),
    STRING(0x23dc, "building"),
    ZERO(0x23e5, 1),
    STRING(0x23e6, ".SS"),
    STRING(0x23ea, "S$"),
    STRING(0x23ed, "rb"),
    /* SPRITE_LOAD_ERROR: word: -1 not opened, -2 not read, -4 no memory (sprite_sheet_load) */
    ZERO(0x23f0, 2),
    ZERO(0x23f2, 8), /* SPRITE_PALETTE_DESTINATION: far pointer: where sprite_sheet_load puts the palette */
    STRING(0x23fa, "PIK"),
    STRING(0x23fe, "rb"),
    ZERO(0x2401, 1),
    STRING(0x2402, "PIK"),
    STRING(0x2406, "rb"),
    ZERO(0x2409, 1),
    BYTES(0x240a, madspack_signature_240a), /* MADSPACK_SIGNATURE */
    ZERO(0x242e, 44), /* MADSPACK_FILES_OPENED: long */
    ZERO(0x245a, 4), /* MADSPACK_WORK_BUFFER: far pointer: a buffer the caller lends (0: allocate one) */
    /* MADSPACK_WORK_BUFFER_RELEASE: far: madspack_set_work_buffer's second argument (the first, the
     * buffer, at DS:245a); */
    ZERO(0x245e, 4),
    STRING(0x2462, "$pack$"), /* MADSPACK_BUFFER_NAME */
    ZERO(0x2469, 1),
    STRING(0x246a, "rt"),
    BYTES(0x246d, unnamed_246d),
    ZERO(0x2477, 81),
    STRING(0x24c8, "rt"),
    BYTES(0x24cb, unnamed_24cb),
    STRING(0x24cf, "Error \""),
    STRING(0x24d7, "\" in module \""),
    STRING(0x24e5, "\" data: "),
    BYTES(0x24ee, unnamed_24ee),
    STRING(0x24f0, "Tried to allocate "),
    STRING(0x2503, " bytes when only "),
    STRING(0x2515, " bytes were free."),
    BYTES(0x2527, unnamed_2527),
    STRING(0x2529, "Most recent memory check: "),
    STRING(0x2544, "Most recent DOS error:    "),
    STRING(0x255f, "Stack use indicator:      "),
    BYTES(0x257a, unnamed_257a),
    STRING(0x257c, "*warn0.dat"),
    STRING(0x2587, "*warn6.dat"),
    STRING(0x2592, "*ERRORS.DB"),
    STRING(0x259d, "*MODULES.DB"),
    BYTES(0x25a9, unnamed_25a9),
    STRING(0x25b4, "DANGER"), /* DEBUG_WARNING_SECTION */
    STRING(0x25bb, "DEBUG"), /* DEBUG_TEXT_FILE */
    STRING(0x25c1, "wt"),
    STRING(0x25c4, "VICEROY.LOG"), /* DEBUG_LOG_NAME */
    STRING(0x25d0, "at"),
    STRING(0x25d3, "VICEROY.LOG"), /* DEBUG_LOG_NAME_AGAIN */
    STRING(0x25df, "(%d, %d, %d) %s\n"), /* DEBUG_LOG_FORMAT */
    ZERO(0x25f0, 2), /* DEBUG_LOG_OPENED: byte: VICEROY.LOG was made this run (appended to after) */
    STRING(0x25f2, "rb"), /* READ_BINARY_MODE */
    ZERO(0x25f5, 1),
    STRING(0x25f6, "rb"), /* CYCLES_FILE_MODE */
    STRING(0x25f9, "CYCLE.DAT"), /* CYCLES_FILE_NAME */
    ZERO(0x2603, 1),
    /* SOUND_DRIVER_SEGMENT: word: the loaded sound driver's segment (sound_driver_load), 0 when none */
    ZERO(0x2604, 2),
    /* SOUND_DRIVER_PATH_GIVEN: word: the driver's name is a path (not in the game's folder); OPTION_L:
     * word: -L, passed on as "l" to OPENING.EXE and CLOSING.EXE */
    ZERO(0x2606, 2),
    /* SOUND_DRIVER_LETTER: byte: replaces '#' in "#SOUND.COL" (sound_initialize); set by a command line
     * option */
    BYTES(0x2608, sound_driver_letter_2608),
    /* SOUND_CONFIG: CONFIG.COL: 7 words read in turn (config_load): sound_initialize's DX (the first) and
     * stack */
    BYTES(0x260a, sound_config_260a),
    BYTES(0x260c, sound_config_card_260c), /* SOUND_CONFIG_CARD */
    STRING(0x2618, "$preserv"),
    BYTES(0x2621, unnamed_2621),
    STRING(0x2630, "wb"),
    ZERO(0x2633, 1),
    STRING(0x2634, "$MPOP.$"),
    ZERO(0x263c, 12),
    STRING(0x2648, "rb"),
    BYTES(0x264b, unnamed_264b),
    STRING(0x2674, "$sys$"),
    /* CLOCK_SOURCE: far pointer: the long clock_ticks reads (TIMER_CLOCK, or the */
    BYTES(0x267a, clock_source_267a),
    STRING(0x2682, ".FF"),
    STRING(0x2686, "rb"),
    ZERO(0x2689, 1),
    ZERO(0x268a, 20), /* LARGE_FONT: FONTINTR */
    BYTES(0x269e, unnamed_269e),
    ZERO(0x26a2, 9), /* SOUND_DRIVER_LINKED: byte: set by sound_driver_link, read by sound_driver_linked */
    STRING(0x26ab, "$sound$ "),
    ZERO(0x26b4, 21),
    ZERO(0x26c9, 1), /* MADSPACK_METHODS_READY: byte: madspack_init_methods ran */
    /* MADSPACK_COMPRESSION: word: the current entry's compression (0: stored) */
    WORDS(0x26ca, madspack_compression_26ca),
    ZERO(0x26d4, 4), /* MADSPACK_COMPRESS_FAB */
    ZERO(0x26d8, 4), /* MADSPACK_DECOMPRESS_FAB */
    ZERO(0x26dc, 4), /* MADSPACK_DECOMPRESS_FAB_TO_FILE */
    ZERO(0x26e0, 4), /* MADSPACK_DECOMPRESS_FAB_FROM_MEMORY */
    /* XMS_AVAILABLE: word: nonzero when the XMS driver's entry (far pointer DS:26e8) can be called */
    ZERO(0x26e4, 2),
    /* XMS_DISABLED: word: set by program_main: xms_initialize does not look for XMS (XMS_AVAILABLE stays
     * 0) */
    ZERO(0x26e6, 2),
    BYTES(0x26e8, xms_entry_26e8), /* XMS_ENTRY */
    /* XMS_UPPER_BLOCK_COUNT: word: the UMB segments kept at DS:a66a (16 at most) */
    BYTES(0x2770, xms_upper_block_count_2770),
    ZERO(0x277b, 21),
    STRING(0x2790, "_C_FILE_INFO="),
    ZERO(0x279e, 14),
    BYTES(0x27ac, crt_errno_27ac), /* CRT_ERRNO: word: crt_fseek sets 0x16 (EINVAL) for a bad origin */
    /* CRT_HANDLE_FLAGS: bytes: Microsoft C _osfile: a byte per DOS handle (0x40 device, 2 ...) tested by
     * crt_ftbuf, */
    BYTES(0x27bb, crt_handle_flags_27bb),
    ZERO(0x27c0, 19),
    /* CRT_ENVIRON: word: passed by crt_execv as the environment to the exec code (Microsoft C environ)
     * (less */
    BYTES(0x27d3, crt_environ_27d3),
    /* STACK_LIMIT: word: the stack's lowest address: stack_clear_unused / stack_measure_unused work from
     * it to SP */
    BYTES(0x27e6, stack_limit_27e6),
    BYTES(0x27ed, ctype_classes_27ed), /* CTYPE_CLASSES */
    ZERO(0x286d, 129),
    BYTES(0x28ee, unnamed_28ee),
    ZERO(0x2936, 120),
    BYTES(0x29ae, unnamed_29ae),
    ZERO(0x29b2, 156),
    BYTES(0x2a4e, unnamed_2a4e),
    STRING(0x2ab9, " PATH"),
    STRING(0x2abf, "\\"),
    BYTES(0x2ac1, unnamed_2ac1),
    STRING(0x2ae2, "COMSPEC"),
    STRING(0x2aea, ".bat"),
    STRING(0x2aef, ".exe"),
    STRING(0x2af4, ".com"),
    BYTES(0x2af9, unnamed_2af9),
    STRING(0x2b02, "/c "),
    BYTES(0x2b06, unnamed_2b06),
    ZERO(0x2b07, 17),
    BYTES(0x2b18, unnamed_2b18),
    STRING(0x2b44, "R6000\r\n- stack overflow\r\n"),
    BYTES(0x2b5e, unnamed_2b5e),
    STRING(0x2b60, "R6003\r\n- integer divide by 0\r\n"),
    BYTES(0x2b7f, unnamed_2b7f),
    STRING(0x2b81, "R6009\r\n- not enough space for environment\r\n"),
    BYTES(0x2bad, unnamed_2bad),
    STRING(0x2bb4, "run-time error "),
    BYTES(0x2bc4, unnamed_2bc4),
    STRING(0x2bc6, "R6002\r\n- floating-point support not loaded\r\n"),
    BYTES(0x2bf3, unnamed_2bf3),
    STRING(0x2bf5, "R6001\r\n- null pointer assignment\r\n"),
    BYTES(0x2c18, unnamed_2c18),
    STRING(0x2c1a, "\r\nrun-time error R6005\r\n- not enough memory on exec\r\n$"),
    BYTES(0x2c51, unnamed_2c51),
    STRING(0x2c53, "\r\nrun-time error R6006\r\n- invalid format on exec\r\n$"),
    BYTES(0x2c87, unnamed_2c87),
    STRING(0x2c89, "\r\nrun-time error R6007\r\n- invalid environment on exec\r\n$"),
    BYTES(0x2cc2, unnamed_2cc2),
};

/* The words at these offsets hold a segment of the program's image (relative to it): far pointers
 * to its code (the C library's start-up and exit tables). */
static const uint16_t relocations[] = {
    0x27d7, 0x2ac6, 0x2aca, 0x2ace, 0x2ad2, 0x2ad6, 0x2ada, 0x2b22, 0x2b34, 0x2b38};

int data_segment_init(uint8_t *dgroup, uint16_t load_segment)
{
    uint32_t at = 0;
    memset(dgroup, 0, DATA_SEGMENT_INIT_SIZE);
    for (size_t i = 0; i < sizeof items / sizeof *items; i++) {
        const DataItem *item = &items[i];
        if (item->offset != at || item->offset + item->size > DATA_SEGMENT_INIT_SIZE)
            return -1;      /* (the items cover the image's part exactly, in order) */
        if (item->kind == KIND_WORDS) {
            const uint16_t *words = item->data;
            for (unsigned k = 0; k < item->size / 2u; k++) {
                dgroup[item->offset + 2 * k] = (uint8_t)words[k];
                dgroup[item->offset + 2 * k + 1] = (uint8_t)(words[k] >> 8);
            }
        } else if (item->kind != KIND_ZERO) {
            memcpy(dgroup + item->offset, item->data, item->size);
        }
        at = item->offset + item->size;
    }
    if (at != DATA_SEGMENT_INIT_SIZE)
        return -1;
    for (size_t i = 0; i < sizeof relocations / sizeof *relocations; i++) {
        uint8_t *p = dgroup + relocations[i];
        uint16_t v = (uint16_t)((p[0] | p[1] << 8) + load_segment);
        p[0] = (uint8_t)v;
        p[1] = (uint8_t)(v >> 8);
    }
    return 0;
}
