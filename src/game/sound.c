/* Sound (segments 029f, 02d8): commands to the music driver (*SOUND.COL) and the choice of the
 * music. The options: background music, event music, sound effects. */
#include "game.h"
#include "lift.h"

/* Sends a command to the sound driver: those below 16 always, the others if they are event music
 * or a sound effect and that is switched on. The driver gets the original's registers (CX the
 * command, BX, DX and DI the tests) and flags (it saves them), and its frame where the original
 * puts it (after the saved DI). */
LIFTED_FAR(sound_command) /* void (int command in AX) */
{
    uint16_t command = AX, saved = SP, saved_di = DI;
    uint16_t always = 0, effect = 0, event = 0;
    PUSH(DI);
    CX = command;
    FLAGS(F_SUB16, 0, 0, 0);
    always = (int16_t)command < 0x10;
    FLAGS(F_SUB16, command, 0x10, (uint32_t)command - 0x10);
    FLAGS(F_LOG8, 0, 0, command & SOUND_EFFECT);
    effect = (command & SOUND_EFFECT) != 0;
    FLAGS(F_LOG8, 0, 0, command & SOUND_EVENT_MUSIC);
    event = (command & SOUND_EVENT_MUSIC) != 0;
    BX = always;
    DX = event;
    DI = effect;
    int send = 0;
    FLAGS(F_LOG16, 0, 0, always);
    if (always)
        send = 1;
    else {
        FLAGS(F_LOG16, 0, 0, event);
        if (event) {
            FLAGS(F_SUB16, data_word(EVENT_MUSIC_ON), 0, data_word(EVENT_MUSIC_ON));
            if (data_word(EVENT_MUSIC_ON) != 0)
                send = 1;
        }
        if (!send) {
            FLAGS(F_LOG16, 0, 0, effect);
            if (effect) {
                FLAGS(F_SUB16, data_word(SOUND_EFFECTS_ON), 0, data_word(SOUND_EFFECTS_ON));
                if (data_word(SOUND_EFFECTS_ON) != 0)
                    send = 1;
            }
        }
    }
    if (send) {
        call_far_function(sound_driver_command, 1, command);
        FLAGS(F_ADD16, (uint16_t)(SP - 2), 2, (uint32_t)(uint16_t)(SP - 2) + 2);
    }
    DI = saved_di;
    SP = saved;
    return_nothing();
}

LIFTED_FAR(music_set_next_mood) /* void (int mood) */
{
    set_data_word(MUSIC_NEXT_MOOD, arg_far(0));
    AX = arg_far(0);
    return_nothing();
}

LIFTED_FAR(music_set_mood_after) /* void (int mood) */
{
    set_data_word(MUSIC_MOOD_AFTER, arg_far(0));
    AX = arg_far(0);
    return_nothing();
}

static void mark_play_once(void)
{
    if (data_word(EVENT_MUSIC_ON) && !data_word(BACKGROUND_MUSIC_ON))
        set_data_word(MUSIC_PLAY_ONCE, 1);
}

static void next_track(void)
{
    AX = SOUND_NEXT_TRACK;
    call_far_function(sound_command, 0);
}

/* Changes the mood now: the track playing ends if it is of another mood. */
LIFTED_FAR(music_change_mood) /* void (int mood) */
{
    uint16_t mood = arg_far(0);
    set_data_word(MUSIC_NEXT_MOOD, mood);
    if (data_word(MUSIC_MOOD) != mood) {
        mark_play_once();
        next_track();
    }
    return_nothing();
}

/* Plays a track (ending the one playing), unless it is playing already; -1 only requests. */
LIFTED_FAR(music_play_track) /* void (int track) */
{
    int16_t track = (int16_t)arg_far(0);
    return_nothing();
    if (track == (int16_t)data_word(MUSIC_TRACK))
        return;
    set_data_word(MUSIC_REQUESTED_TRACK, (uint16_t)track);
    mark_play_once();
    if (track >= 0)
        next_track();
}

/* The music for an event: at once when only the event music is on, else after this track. */
LIFTED_FAR(music_event_mood) /* void (int mood) */
{
    if (data_word(EVENT_MUSIC_ON) && !data_word(BACKGROUND_MUSIC_ON))
        call_far_function(music_change_mood, 1, arg_far(0));
    else
        call_far_function(music_set_next_mood, 1, arg_far(0));
    return_nothing();
}
