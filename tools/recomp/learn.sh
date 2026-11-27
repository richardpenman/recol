#!/bin/sh
# Run the game until it stops at code the recompiler has not seen, add that entry point,
# rebuild, and repeat (development aid). Usage: tools/recomp/learn.sh GAME_DIR [SECONDS]
game=${1:-run/game}; secs=${2:-20}
while :; do
    before=$(wc -l < re/entry_points.txt)
    make -s build/recol GAME=${GAME:-extracted/MPS/COLONIZE} >/dev/null || exit 1
    RECOL_LEARN=re/entry_points.txt SDL_VIDEODRIVER=${SDL_VIDEODRIVER:-offscreen} timeout $secs build/recol $game 2>&1 | tail -3
    [ "$(wc -l < re/entry_points.txt)" = "$before" ] && break
done
