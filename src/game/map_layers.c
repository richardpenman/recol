/* The map's file and layers (overlay 25): the map is four layers of a byte per tile (terrain,
 * flags, occupation, visibility), each a far block of MAP_LAYER_BYTES, with a surface record over
 * each (the map generator draws into them). The map file (MAP_FILE_NAME with ".mp", e.g. AMER2.MP
 * for the America map) holds the size, a version word (4) and the first three layers.
 *
 * Each of these sets MAP_ERROR and returns 0 when it succeeded, 1 when not. The file functions are
 * checked against the originals with the DOS calls replayed (lift.c). */
#include <string.h>

#include "reports.h"
#include "helpers.h"

static uint32_t map_tile_count(void)
{
    return data_word(MAP_TILE_COUNT) | (uint32_t)data_word(MAP_TILE_COUNT + 2) << 16;
}
static void set_map_tile_count(uint32_t count)
{
    set_data_word(MAP_TILE_COUNT, (uint16_t)count);
    set_data_word(MAP_TILE_COUNT + 2, (uint16_t)(count >> 16));
}
/* The width times the height (a signed 16-bit multiplication with its 32-bit product). */
static void count_map_tiles(void)
{
    set_map_tile_count((uint32_t)((int32_t)(int16_t)data_word(MAP_HEIGHT) * (int16_t)data_word(MAP_WIDTH)));
}

/* ---- the layers as data (frame.h: the standalone build's map generator) ----
 * At the address the drawing primitives give a pixel of a surface record: its segment, and the
 * 16-bit offset y * width + offset + x. */

#ifdef RECOL_STANDALONE
typedef struct {
    int16_t height, width;
    uint16_t offset, segment;
} LayerRecord;

static LayerRecord layer_record(uint16_t surface)
{
    LayerRecord r = {(int16_t)data_word(surface), (int16_t)data_word((uint16_t)(surface + 2)),
                     data_word((uint16_t)(surface + 4)), data_word((uint16_t)(surface + 6))};
    return r;
}

static uint8_t *layer_byte(const LayerRecord *r, uint16_t offset) { return &mem[LIN(r->segment, offset)]; }

uint8_t map_layer_get(uint16_t surface, int16_t x, int16_t y)
{
    LayerRecord r = layer_record(surface);
    return *layer_byte(&r, (uint16_t)(y * r.width + r.offset + x));
}

void map_layer_set(uint16_t surface, int16_t x, int16_t y, uint8_t value)
{
    LayerRecord r = layer_record(surface);
    *layer_byte(&r, (uint16_t)(y * r.width + r.offset + x)) = value;
}

/* fill_rectangle's: clipped to the grid; its rows one after the other from the first pixel's
 * address (the segment moved on as the offset passes 0x8000: linear). */
void map_layer_fill(uint16_t surface, int16_t x, int16_t y, int16_t width, int16_t height, uint8_t value)
{
    LayerRecord r = layer_record(surface);
    if (x < 0) {
        width = (int16_t)(width + x);
        x = 0;
    }
    if (y < 0) {
        height = (int16_t)(height + y);
        y = 0;
    }
    int16_t right = (int16_t)(width + x - 1), bottom = (int16_t)(height + y - 1);
    if (right > (int16_t)(r.width - 1))
        right = (int16_t)(r.width - 1);
    if (bottom > (int16_t)(r.height - 1))
        bottom = (int16_t)(r.height - 1);
    width = (int16_t)(right - x + 1);
    height = (int16_t)(bottom - y + 1);
    if (width <= 0 || height <= 0 || !(r.segment | r.offset))
        return;
    uint32_t at = LIN(r.segment, (uint16_t)(y * r.width + r.offset + x));
    for (uint16_t row = 0; row < (uint16_t)height; row++)
        memset(&mem[at + (uint32_t)row * (uint16_t)r.width], value, (uint16_t)width);
}

/* The lines' runs: `count` bytes `step` apart from the offset (16-bit; 0 is 65536, and a run
 * stops where the offset comes back to 0). */
static void layer_run(const LayerRecord *r, uint16_t offset, uint16_t step, uint16_t count, uint8_t value)
{
    do {
        *layer_byte(r, offset) = value;
        offset = (uint16_t)(offset + step);
    } while (--count && offset);
}

static void layer_horizontal(const LayerRecord *r, int16_t left, int16_t right, int16_t y, uint8_t value)
{
    if (y < 0 || y >= r->height)
        return;
    if (left < 0)
        left = 0;
    if (right > (int16_t)(r->width - 1))
        right = (int16_t)(r->width - 1);
    layer_run(r, (uint16_t)((uint16_t)(r->width * y + left) + r->offset), 1, (uint16_t)(right - left + 1), value);
}

static void layer_vertical(const LayerRecord *r, int16_t x, int16_t top, int16_t bottom, uint8_t value)
{
    if (x < 0 || x >= r->width)
        return;
    if (top < 0)
        top = 0;
    if (bottom > (int16_t)(r->height - 1))
        bottom = (int16_t)(r->height - 1);
    /* (without the pixels' offset, as the primitive) */
    layer_run(r, (uint16_t)(r->width * top + x), (uint16_t)r->width, (uint16_t)(bottom - top + 1), value);
}

/* draw_rectangle_outline's: the corners in either order. */
void map_layer_outline(uint16_t surface, int16_t left, int16_t top, int16_t right, int16_t bottom, uint8_t value)
{
    LayerRecord r = layer_record(surface);
    if (right < left) {
        int16_t swap = left;
        left = right;
        right = swap;
    }
    if (bottom < top) {
        int16_t swap = top;
        top = bottom;
        bottom = swap;
    }
    layer_horizontal(&r, left, right, top, value);
    layer_horizontal(&r, left, right, bottom, value);
    layer_vertical(&r, left, top, bottom, value);
    layer_vertical(&r, right, top, bottom, value);
}
#endif

/* ---- the layers ---- */

/* The surface records over the layers: each MAP_WIDTH pixels wide, MAP_HEIGHT high. */
static void init_layer_surfaces(void)
{
    static const uint16_t surfaces[] = {TERRAIN_LAYER_SURFACE, FLAGS_LAYER_SURFACE, OCCUPATION_LAYER_SURFACE,
                                        MAPGEN_SCRATCH_SURFACE};
    static const uint16_t layers[] = {MAP_TERRAIN_LAYER, MAP_FLAGS_LAYER, MAP_OCCUPATION_LAYER, MAP_VISIBILITY_LAYER};
    for (int i = 3; i >= 0; i--)
        set_data_word(U(surfaces[i] + 2), data_word(MAP_WIDTH));
    for (int i = 3; i >= 0; i--)
        set_data_word(surfaces[i], data_word(MAP_HEIGHT));
    for (int i = 0; i < 4; i++) {
        set_data_word(U(surfaces[i] + 4), data_word(layers[i]));
        set_data_word(U(surfaces[i] + 6), data_word(U(layers[i] + 2)));
    }
    AX = data_word(MAP_VISIBILITY_LAYER);
    DX = data_word(MAP_VISIBILITY_LAYER + 2);
}

NATIVE_NEAR void map_layers_init_surfaces_native(void)
{
    init_layer_surfaces();
}

/* Allocates the four layers: MAP_TILE_COUNT bytes each (the low word of the width times the
 * height), MAP_LARGE_LAYER_BYTES when the map is large, MAP_SMALL_LAYER_BYTES when AX is set; and
 * sets the view's area on the screen (240 x 192 pixels). Stops at the first that cannot be had. */
NATIVE_FAR_REGISTERS(AX) uint16_t map_allocate_layers_native(uint16_t small)
{
    uint32_t bytes;
    if (data_word(MAP_LARGE))
        bytes = MAP_LARGE_LAYER_BYTES;
    else
        bytes = (uint32_t)(int32_t)(int16_t)(data_word(MAP_HEIGHT) * data_word(MAP_WIDTH));
    if (small)
        bytes = MAP_SMALL_LAYER_BYTES;
    set_data_word(MAP_LAYER_BYTES, (uint16_t)bytes);
    set_data_word(MAP_LAYER_BYTES + 2, (uint16_t)(bytes >> 16));
    set_data_word(VIEW_PIXEL_WIDTH, 0xf0);
    set_data_word(VIEW_PIXEL_HEIGHT, 0xc0);
    static const uint16_t layers[] = {MAP_TERRAIN_LAYER, MAP_FLAGS_LAYER, MAP_OCCUPATION_LAYER, MAP_VISIBILITY_LAYER};
    for (int i = 0; i < 4; i++) {
        FarPointer layer = c_memory_allocate((uint16_t)bytes, (uint16_t)(bytes >> 16));
        set_data_word(layers[i], layer.offset);
        set_data_word(U(layers[i] + 2), layer.segment);
        if (far_pointer_is_null(layer))
            return 1;
    }
    init_layer_surfaces();
    return 0;
}

/* MAP_LARGE: more tiles than MAP_LARGE_TILES (then MAP_ERROR says so and the result is 1). */
NATIVE_FAR uint16_t map_update_large_flag_native(void)
{
    int large = (int32_t)map_tile_count() > MAP_LARGE_TILES;
    set_data_word(MAP_LARGE, (uint16_t)large);
    if (large)
        set_data_word(MAP_ERROR, MAP_ERROR_TOO_LARGE);
    return (uint16_t)large;
}

/* ---- the map file ---- */

enum { RESULT = 2, VERSION = 4, OPEN_FILE = 6 };   /* the file functions' locals (BP - n) */

/* MAP_FILE_NAME with the extension ".mp", opened in the mode given. */
static uint16_t open_map_file(uint16_t mode)
{
    c_file_name_set_extension(far_pointer(DS, MAP_FILE_EXTENSION), far_pointer(DS, MAP_FILE_NAME), far_pointer(DS, MAP_FILE_NAME));
    return c_game_file_open(mode, far_pointer(DS, MAP_FILE_NAME));
}

/* A layer read from (written to) the file: MAP_TILE_COUNT bytes; 0 when it could not be. */
static int transfer_layer(uint32_t (*transfer)(uint16_t, uint16_t, uint16_t, uint32_t, FarPointer), uint16_t layer,
                          uint32_t bytes)
{
    return transfer((uint16_t)bytes, (uint16_t)(bytes >> 16), local_word(OPEN_FILE), 1, data_far_pointer(layer)) != 0;
}

/* Reads the map file: its size, its version (4, or any while MAP_VERSION is negative), then
 * (unless the map is too large) the terrain, flags and occupation layers into the layers
 * allocated before. */
NATIVE_FAR uint16_t map_load_native(void)
{
    frame_enter(6);
    set_local_word(RESULT, 1);
    set_local_word(OPEN_FILE, open_map_file(MAP_LOAD_MODE));
    if (!local_word(OPEN_FILE)) {
        set_data_word(MAP_ERROR, MAP_ERROR_NOT_OPENED);
        goto close;
    }
    if (!c_crt_fread(MAP_WIDTH, 4, 1, local_word(OPEN_FILE)) || !c_crt_fread(local_address(VERSION), 2, 1, local_word(OPEN_FILE))) {
        set_data_word(MAP_ERROR, MAP_ERROR_HEADER);
        goto close;
    }
    if (local_int(VERSION) != MAP_FILE_VERSION && (int16_t)data_word(MAP_VERSION) >= 0) {
        set_data_word(MAP_ERROR, MAP_ERROR_VERSION);
        goto close;
    }
    set_data_word(MAP_VERSION, local_word(VERSION));
    count_map_tiles();
    if (c_map_update_large_flag())
        goto close;
    if (!data_word(MAP_LARGE)) {
        static const uint16_t layers[] = {MAP_TERRAIN_LAYER, MAP_FLAGS_LAYER, MAP_OCCUPATION_LAYER};
        static const uint16_t errors[] = {MAP_ERROR_TERRAIN, MAP_ERROR_FLAGS, MAP_ERROR_OCCUPATION};
        for (int i = 0; i < 3; i++)
            if (!transfer_layer(c_file_read_far_block, layers[i], map_tile_count())) {
                set_data_word(MAP_ERROR, errors[i]);
                goto close;
            }
    }
    set_local_word(RESULT, 0);
    set_data_word(MAP_ERROR, 0);
    init_layer_surfaces();
close:
    if (local_word(OPEN_FILE))
        c_crt_fclose(local_word(OPEN_FILE));
    uint16_t result = local_word(RESULT);
    frame_leave();
    return result;
}

/* Writes the map file (as map_load reads it); a large map's layers are not written. A third
 * layer that cannot be written is reported as the second's (MAP_ERROR_FLAGS), as the original
 * does. */
NATIVE_FAR uint16_t map_save_native(void)
{
    frame_enter(6);
    set_local_word(RESULT, 1);
    set_local_word(OPEN_FILE, open_map_file(MAP_SAVE_MODE));
    if (!local_word(OPEN_FILE)) {
        set_data_word(MAP_ERROR, MAP_ERROR_NOT_OPENED);
        goto close;
    }
    if (!c_crt_fwrite(MAP_WIDTH, 4, 1, local_word(OPEN_FILE))) {
        set_data_word(MAP_ERROR, MAP_ERROR_HEADER);
        goto close;
    }
    set_local_word(VERSION, data_word(MAP_VERSION));
    if (!c_crt_fwrite(local_address(VERSION), 2, 1, local_word(OPEN_FILE))) {
        set_data_word(MAP_ERROR, MAP_ERROR_HEADER);
        goto close;
    }
    count_map_tiles();
    if (!data_word(MAP_LARGE)) {
        static const uint16_t layers[] = {MAP_TERRAIN_LAYER, MAP_FLAGS_LAYER, MAP_OCCUPATION_LAYER};
        static const uint16_t errors[] = {MAP_ERROR_TERRAIN, MAP_ERROR_FLAGS, MAP_ERROR_FLAGS};
        for (int i = 0; i < 3; i++)
            if (!transfer_layer(c_file_write_far_block, layers[i], map_tile_count())) {
                set_data_word(MAP_ERROR, errors[i]);
                goto close;
            }
    }
    set_local_word(RESULT, 0);
    set_data_word(MAP_ERROR, 0);
close:
    if (local_word(OPEN_FILE))
        c_crt_fclose(local_word(OPEN_FILE));
    uint16_t result = local_word(RESULT);
    frame_leave();
    return result;
}

/* An empty map of the size given: the terrain layer filled with MAP_EMPTY_TERRAIN, the flags and
 * occupation layers with 0 (as many bytes as the low word of the tile count). */
NATIVE_FAR uint16_t map_create_empty_native(uint16_t width, uint16_t height)
{
    uint16_t result = 1;
    set_data_word(MAP_WIDTH, width);
    set_data_word(MAP_HEIGHT, height);
    count_map_tiles();
    if (!c_map_update_large_flag()) {
        if (!data_word(MAP_LARGE)) {
            uint16_t bytes = data_word(MAP_TILE_COUNT);
            c_crt_far_memset(data_far_pointer(MAP_TERRAIN_LAYER), MAP_EMPTY_TERRAIN, bytes);
            c_crt_far_memset(data_far_pointer(MAP_FLAGS_LAYER), 0, bytes);
            c_crt_far_memset(data_far_pointer(MAP_OCCUPATION_LAYER), 0, bytes);
        }
        result = 0;
        set_data_word(MAP_ERROR, 0);
        set_data_word(MAP_VERSION, MAP_FILE_VERSION);
    }
    return result;
}

/* The map's size from the map file (MAP_DEFAULT_WIDTH x MAP_DEFAULT_HEIGHT if it cannot be read;
 * kept as it is when MAP_GENERATED), then the layers allocated for it (AX: as map_allocate_layers'). */
NATIVE_FAR_REGISTERS(AX) uint16_t map_load_size_and_allocate_native(uint16_t small)
{
    enum { SIZE_FILE = 4, SMALL = 6 };
    frame_enter(4);
    PUSH(small);    /* (at BP - 6) */
    set_local_word(RESULT, 1);
    set_local_word(SIZE_FILE, 0);
    if (!data_word(MAP_GENERATED)) {
        set_local_word(SIZE_FILE, open_map_file(MAP_SIZE_READ_MODE));
        set_data_word(MAP_WIDTH, MAP_DEFAULT_WIDTH);
        set_data_word(MAP_HEIGHT, MAP_DEFAULT_HEIGHT);
        set_map_tile_count(MAP_DEFAULT_WIDTH * MAP_DEFAULT_HEIGHT);
        if (local_word(SIZE_FILE) && c_crt_fread(MAP_WIDTH, 4, 1, local_word(SIZE_FILE)))
            count_map_tiles();
    }
    if (!c_map_update_large_flag()) {
        if (c_map_allocate_layers(local_word(SMALL)))
            set_data_word(MAP_ERROR, MAP_ERROR_NO_MEMORY);
        else
            set_local_word(RESULT, 0);
    }
    if (local_word(SIZE_FILE))
        c_crt_fclose(local_word(SIZE_FILE));
    uint16_t result = local_word(RESULT);
    frame_leave();
    return result;
}

