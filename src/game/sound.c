/* Sound (segments 029f, 02d8): commands to the music driver (*SOUND.COL) and the choice of the
 * music. The options: background music, event music, sound effects. */
#include "game.h"
#include "lift.h"

/* Sends a command to the sound driver: those below 16 always, the others if they are event music
 * or a sound effect and that is switched on. */
LIFTED_FAR(sound_command) /* void (int command in AX) */
{
    uint16_t command = AX;
    int always = (int16_t)command < 0x10;
    int effect = (command & SOUND_EFFECT) != 0, event = (command & SOUND_EVENT_MUSIC) != 0;
    if (always || (event && data_word(EVENT_MUSIC_ON)) || (effect && data_word(SOUND_EFFECTS_ON))) {
        /* the driver is entered with the original's registers: some of its commands read them
         * (CX the command, BX DX DI the three conditions) */
        uint16_t saved_di = DI;
        CX = command;
        BX = (uint16_t)always;
        DX = (uint16_t)event;
        DI = (uint16_t)effect;
        call_far_function(sound_driver_command, 1, command);
        DI = saved_di;
    }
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
