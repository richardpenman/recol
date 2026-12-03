/* Sorting keys with a byte each (segments 0e08, 0e15): the keys (words or bytes) put in ascending
 * order, their bytes moved with them. Each key found smaller than the one before it is taken out
 * and put back in before the first key not smaller, the others moved up (the original's string
 * moves); the scan then goes on from where it was. */
#include "frame.h"

typedef struct {
    FarPointer keys, bytes;
    uint16_t size;              /* of a key: 2 or 1 */
} Sorted;

static uint16_t key_at(const Sorted *sorted, uint16_t index)
{
    return sorted->size == 2 ? far_word(sorted->keys, (uint16_t)(index * 2)) : far_byte(sorted->keys, index);
}
static void set_key_at(const Sorted *sorted, uint16_t index, uint16_t key)
{
    if (sorted->size == 2)
        set_far_word(sorted->keys, (uint16_t)(index * 2), key);
    else
        set_far_byte(sorted->keys, index, (uint8_t)key);
}

static void sort_body(const Sorted *sorted)
{
    enum { COUNT = 0x12, POSITION = 0x10 };
    int16_t last = (int16_t)(local_word(COUNT) - 1);
    set_local_word(POSITION, 0);
    for (;;) {
        int16_t i = (int16_t)local_word(POSITION);
        while (i < last && key_at(sorted, (uint16_t)(i + 1)) >= key_at(sorted, (uint16_t)i))
            set_local_word(POSITION, ++i);
        if (i >= last)
            return;
        /* the key at i + 1 taken out, those after it moved down */
        uint16_t taken = (uint16_t)(i + 1), after = (uint16_t)(last - i - 1);
        uint16_t key = key_at(sorted, taken);
        uint8_t byte = far_byte(sorted->bytes, taken);
        for (uint16_t k = 0; k < after; k++) {
            set_key_at(sorted, (uint16_t)(taken + k), key_at(sorted, (uint16_t)(taken + k + 1)));
            set_far_byte(sorted->bytes, (uint16_t)(taken + k), far_byte(sorted->bytes, (uint16_t)(taken + k + 1)));
        }
        /* put back before the first key not smaller (among the first `last`), those from there
           moved up */
        int16_t place = 0;
        while (place < last && key > key_at(sorted, (uint16_t)place))
            place++;
        for (int16_t k = last; k > place; k--) {
            set_key_at(sorted, (uint16_t)k, key_at(sorted, (uint16_t)(k - 1)));
            set_far_byte(sorted->bytes, (uint16_t)k, far_byte(sorted->bytes, (uint16_t)(k - 1)));
        }
        set_far_byte(sorted->bytes, (uint16_t)place, byte);
        set_key_at(sorted, (uint16_t)place, key);
    }
}

/* (the original's frame: the count kept at bp - 0x12, the position at bp - 0x10) */
static void sort_keys(uint16_t size, uint16_t count, FarPointer keys, FarPointer bytes)
{
    frame_enter(0x10);
    PUSH(count);
    PUSH(DI);
    PUSH(SI);
    PUSH(DS);
    Sorted sorted = {keys, bytes, size};
    sort_body(&sorted);
    DS = POP();
    SI = POP();
    DI = POP();
    frame_leave();
}

NATIVE_FAR_POPPING(AX) void sort_keys_with_bytes_native(uint16_t count, FarPointer keys, FarPointer bytes)
{
    sort_keys(2, count, keys, bytes);
}

NATIVE_FAR_POPPING(AX) void sort_byte_keys_with_bytes_native(uint16_t count, FarPointer keys, FarPointer bytes)
{
    sort_keys(1, count, keys, bytes);
}
