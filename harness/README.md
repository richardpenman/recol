# Reference harness

Runs the original game in DOSBox-X on a virtual X display, drives it with scripted input and
records screenshots: the reference that the reconstruction is compared with.

```sh
sudo apt install dosbox-x            # Debian/Ubuntu; Xvfb (xvfb) too
make venv                            # python-xlib, Pillow ...
python harness/refrun.py harness/scripts/start.txt run/ref-start [--game DIR] [--trace]
```

- `--game` is a copy of the game folder the run may write to (default `run/ref-game`; GOG's
  `COLONIZE.GOG` CD image can be a symbolic link). `make ref-game GAME=...` makes it, with the
  fixed random seed below.
- Scripts: `wait SECONDS`, `key NAME...` (X keysyms, combinations as `Control_L+F5`), `type TEXT`,
  `click X Y [right]`, `move X Y` (the game's 320x200 coordinates), `shot NAME` (320x200 PNG).
- `--trace` keeps DOSBox-X's log of the program's DOS calls and file I/O in the output folder.
- Each run takes a free X display (from :140) and its own temporary folder.

Notes:

- The game waits for its sound hardware: DOSBox-X must emulate what `CONFIG.COL` selects (GOG's:
  General MIDI on an MPU-401 at 0x330, effects on a Sound Blaster at 0x220, IRQ 7, DMA 1). Without
  the MPU-401 it shows a black screen and keeps reopening `COLDIG.BIN`. The sound is emulated
  but played to SDL's dummy audio device.
- **Random seed**: the game seeds `rand()` (Microsoft C's, `0d1d:0e04`; seed at DGROUP:`28ee`)
  from the BIOS tick count in `09ef:0008`. `patch_seed.py` replaces that with a fixed seed in
  the harness's copy (`make ref-game` uses `SEED`, default 1). With it, the same script gives the
  same game: two runs of `scripts/newgame.txt` reach the same map, the same ship and the same
  panel; seed 2 gives a different one.
- **Timing**: animations (the ocean's waves, blinking) still follow DOSBox-X's real-time clock, so
  two runs' screenshots differ where something is animated (the waves near the ship in
  `newgame.txt`). Compare game logic through saved games (`.SAV`, byte for byte) and screens
  with animated areas masked, until the clock is virtualised.
- The opening voyage cannot be skipped: `newgame.txt` waits about 50 s after the King's audience.
