/* The map's file and layers (overlay 25): the map is four layers of a byte per tile (terrain,
 * flags, occupation, visibility), each a far block of MAP_LAYER_BYTES, with a surface record over
 * each (the map generator draws into them). The map file (MAP_FILE_NAME with ".mp", e.g. AMER2.MP
 * for the America map) holds the size, a version word (4) and the first three layers.
 *
 * Each of these sets MAP_ERROR and returns 0 when it succeeded, 1 when not. The file functions are
 * checked against the originals with the DOS calls replayed (lift.c). The functions reached
 * through segment 0 (the *_alias names) are the same code. */
#include "reports.h"

/* TODO: overlay 26's game.h names (reconciled when merging): remove these then */
#define MAP_ERROR 0x0158        /* word: map_load's failing step (MAP_ERROR_*), copied to STARTUP_ERROR */
#define MAP_TILE_COUNT 0x85a4   /* long: MAP_WIDTH * MAP_HEIGHT */
#define MAP_GENERATED 0x018c    /* word: the map is generated, its size not read from a .MP file */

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

LIFTED_NEAR(map_layers_init_surfaces) /* void (void) */
{
    init_layer_surfaces();
}

/* (the same code reached from segment 0) */
LIFTED_NEAR(map_layers_init_surfaces_alias) /* void (void) */
{
    init_layer_surfaces();
}

/* Allocates the four layers: MAP_TILE_COUNT bytes each (the low word of the width times the
 * height), MAP_LARGE_LAYER_BYTES when the map is large, MAP_SMALL_LAYER_BYTES when AX is set; and
 * sets the view's area on the screen (240 x 192 pixels). Stops at the first that cannot be had. */
static void allocate_layers(void)
{
    uint16_t small = AX;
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
        AX = (uint16_t)bytes;
        DX = (uint16_t)(bytes >> 16);
        call_far_function(memory_allocate, 0);
        set_data_word(layers[i], AX);
        set_data_word(U(layers[i] + 2), DX);
        if (!(AX | DX)) {
            AX = 1;
            return;
        }
    }
    init_layer_surfaces();
    AX = 0;
}

LIFTED_FAR(map_allocate_layers) /* int (int small in AX) */
{
    allocate_layers();
}

LIFTED_FAR(map_allocate_layers_alias) /* int (int small in AX) */
{
    allocate_layers();
}

/* MAP_LARGE: more tiles than MAP_LARGE_TILES (then MAP_ERROR says so and the result is 1). */
LIFTED_FAR(map_update_large_flag) /* int (void) */
{
    int large = (int32_t)map_tile_count() > MAP_LARGE_TILES;
    set_data_word(MAP_LARGE, (uint16_t)large);
    if (large)
        set_data_word(MAP_ERROR, MAP_ERROR_TOO_LARGE);
    AX = (uint16_t)large;
}

/* ---- the map file ---- */

enum { RESULT = 2, VERSION = 4, OPEN_FILE = 6 };   /* the file functions' locals (BP - n) */

/* MAP_FILE_NAME with the extension ".mp", opened in the mode given. */
static uint16_t open_map_file(uint16_t mode)
{
    call_far_function_popping(file_name_set_extension, 6, MAP_FILE_EXTENSION, DS, MAP_FILE_NAME, DS,
                              MAP_FILE_NAME, DS);
    BX = mode;
    return call_far_function_popping(game_file_open, 2, MAP_FILE_NAME, DS);
}

/* A layer read from (written to) the file: MAP_TILE_COUNT bytes; 0 when it could not be. */
static int transfer_layer(RecompFn transfer, uint16_t layer, uint32_t bytes)
{
    AX = (uint16_t)bytes;
    DX = (uint16_t)(bytes >> 16);
    BX = lw(OPEN_FILE);
    call_far_function_popping(transfer, 4, 1, 0, data_word(layer), data_word(U(layer + 2)));
    return (AX | DX) != 0;
}

/* Reads the map file: its size, its version (4, or any while MAP_VERSION is negative), then
 * (unless the map is too large) the terrain, flags and occupation layers into the layers
 * allocated before. */
static void load_map(void)
{
    frame_enter(6);
    slw(RESULT, 1);
    slw(OPEN_FILE, open_map_file(MAP_LOAD_MODE));
    if (!lw(OPEN_FILE)) {
        set_data_word(MAP_ERROR, MAP_ERROR_NOT_OPENED);
        goto close;
    }
    if (!CF(crt_fread, MAP_WIDTH, 4, 1, lw(OPEN_FILE)) || !CF(crt_fread, lea(VERSION), 2, 1, lw(OPEN_FILE))) {
        set_data_word(MAP_ERROR, MAP_ERROR_HEADER);
        goto close;
    }
    if (li(VERSION) != MAP_FILE_VERSION && (int16_t)data_word(MAP_VERSION) >= 0) {
        set_data_word(MAP_ERROR, MAP_ERROR_VERSION);
        goto close;
    }
    set_data_word(MAP_VERSION, lw(VERSION));
    count_map_tiles();
    if (call_far_function(map_update_large_flag, 0))
        goto close;
    if (!data_word(MAP_LARGE)) {
        static const uint16_t layers[] = {MAP_TERRAIN_LAYER, MAP_FLAGS_LAYER, MAP_OCCUPATION_LAYER};
        static const uint16_t errors[] = {MAP_ERROR_TERRAIN, MAP_ERROR_FLAGS, MAP_ERROR_OCCUPATION};
        for (int i = 0; i < 3; i++)
            if (!transfer_layer(file_read_far_block, layers[i], map_tile_count())) {
                set_data_word(MAP_ERROR, errors[i]);
                goto close;
            }
    }
    slw(RESULT, 0);
    set_data_word(MAP_ERROR, 0);
    init_layer_surfaces();
close:
    if (lw(OPEN_FILE))
        CF(crt_fclose, lw(OPEN_FILE));
    AX = lw(RESULT);
    frame_leave();
}

LIFTED_FAR(map_load) /* int (void) */
{
    load_map();
}

LIFTED_FAR(map_load_alias) /* int (void) */
{
    load_map();
}

/* Writes the map file (as map_load reads it); a large map's layers are not written. A third
 * layer that cannot be written is reported as the second's (MAP_ERROR_FLAGS), as the original
 * does. */
LIFTED_FAR(map_save) /* int (void) */
{
    frame_enter(6);
    slw(RESULT, 1);
    slw(OPEN_FILE, open_map_file(MAP_SAVE_MODE));
    if (!lw(OPEN_FILE)) {
        set_data_word(MAP_ERROR, MAP_ERROR_NOT_OPENED);
        goto close;
    }
    if (!CF(crt_fwrite, MAP_WIDTH, 4, 1, lw(OPEN_FILE))) {
        set_data_word(MAP_ERROR, MAP_ERROR_HEADER);
        goto close;
    }
    slw(VERSION, data_word(MAP_VERSION));
    if (!CF(crt_fwrite, lea(VERSION), 2, 1, lw(OPEN_FILE))) {
        set_data_word(MAP_ERROR, MAP_ERROR_HEADER);
        goto close;
    }
    count_map_tiles();
    if (!data_word(MAP_LARGE)) {
        static const uint16_t layers[] = {MAP_TERRAIN_LAYER, MAP_FLAGS_LAYER, MAP_OCCUPATION_LAYER};
        static const uint16_t errors[] = {MAP_ERROR_TERRAIN, MAP_ERROR_FLAGS, MAP_ERROR_FLAGS};
        for (int i = 0; i < 3; i++)
            if (!transfer_layer(file_write_far_block, layers[i], map_tile_count())) {
                set_data_word(MAP_ERROR, errors[i]);
                goto close;
            }
    }
    slw(RESULT, 0);
    set_data_word(MAP_ERROR, 0);
close:
    if (lw(OPEN_FILE))
        CF(crt_fclose, lw(OPEN_FILE));
    AX = lw(RESULT);
    frame_leave();
}

/* An empty map of the size given: the terrain layer filled with MAP_EMPTY_TERRAIN, the flags and
 * occupation layers with 0 (as many bytes as the low word of the tile count). */
LIFTED_FAR(map_create_empty) /* int (int width, int height) */
{
    uint16_t result = 1;
    set_data_word(MAP_WIDTH, arg_far(0));
    set_data_word(MAP_HEIGHT, arg_far(1));
    count_map_tiles();
    if (!call_far_function(map_update_large_flag, 0)) {
        if (!data_word(MAP_LARGE)) {
            uint16_t bytes = data_word(MAP_TILE_COUNT);
            CF(crt_far_memset, data_word(MAP_TERRAIN_LAYER), data_word(MAP_TERRAIN_LAYER + 2), MAP_EMPTY_TERRAIN, bytes);
            CF(crt_far_memset, data_word(MAP_FLAGS_LAYER), data_word(MAP_FLAGS_LAYER + 2), 0, bytes);
            CF(crt_far_memset, data_word(MAP_OCCUPATION_LAYER), data_word(MAP_OCCUPATION_LAYER + 2), 0, bytes);
        }
        result = 0;
        set_data_word(MAP_ERROR, 0);
        set_data_word(MAP_VERSION, MAP_FILE_VERSION);
    }
    AX = result;
}

/* The map's size from the map file (MAP_DEFAULT_WIDTH x MAP_DEFAULT_HEIGHT if it cannot be read;
 * kept as it is when MAP_GENERATED), then the layers allocated for it (AX: as map_allocate_layers'). */
static void load_size_and_allocate(void)
{
    enum { SIZE_FILE = 4, SMALL = 6 };
    frame_enter(4);
    PUSH(AX);   /* (the argument, at BP - 6) */
    slw(RESULT, 1);
    slw(SIZE_FILE, 0);
    if (!data_word(MAP_GENERATED)) {
        slw(SIZE_FILE, open_map_file(MAP_SIZE_READ_MODE));
        set_data_word(MAP_WIDTH, MAP_DEFAULT_WIDTH);
        set_data_word(MAP_HEIGHT, MAP_DEFAULT_HEIGHT);
        set_map_tile_count(MAP_DEFAULT_WIDTH * MAP_DEFAULT_HEIGHT);
        if (lw(SIZE_FILE) && CF(crt_fread, MAP_WIDTH, 4, 1, lw(SIZE_FILE)))
            count_map_tiles();
    }
    if (!call_far_function(map_update_large_flag, 0)) {
        AX = lw(SMALL);
        if (call_far_function(map_allocate_layers, 0))
            set_data_word(MAP_ERROR, MAP_ERROR_NO_MEMORY);
        else
            slw(RESULT, 0);
    }
    if (lw(SIZE_FILE))
        CF(crt_fclose, lw(SIZE_FILE));
    AX = lw(RESULT);
    frame_leave();
}

LIFTED_FAR(map_load_size_and_allocate) /* int (int small in AX) */
{
    load_size_and_allocate();
}

LIFTED_FAR(map_load_size_and_allocate_alias) /* int (int small in AX) */
{
    load_size_and_allocate();
}
