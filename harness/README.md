# Reference harness

Runs the original game in DOSBox-X on a virtual X display, drives it with scripted input and
records screenshots: the reference that the reconstruction is compared with.

```sh
sudo apt install dosbox-x            # Debian/Ubuntu; Xvfb (xvfb) too
make venv                            # python-xlib, Pillow ...
python harness/refrun.py harness/scripts/start.txt run/ref-start [--game DIR] [--trace]
```

- `--game` is a copy of the game folder the run may write to (default `run/ref-game`; GOG's
  `COLONIZE.GOG` CD image can be a symbolic link). `make ref-game` makes it.
- Scripts: `wait SECONDS`, `key NAME...` (X keysyms, combinations as `Control_L+F5`), `type TEXT`,
  `click X Y [right]`, `move X Y` (the game's 320x200 coordinates), `shot NAME` (320x200 PNG).
- `--trace` keeps DOSBox-X's log of the program's DOS calls and file I/O in the output folder.
- Each run takes a free X display (from :140) and its own temporary folder.

Notes:

- The game waits for its sound hardware: DOSBox-X must emulate what `CONFIG.COL` selects (GOG's:
  General MIDI on an MPU-401 at 0x330, effects on a Sound Blaster at 0x220, IRQ 7, DMA 1). Without
  the MPU-401 it shows a black screen and keeps reopening `COLDIG.BIN`. The sound is emulated
  but played to SDL's dummy audio device.
- Not deterministic yet: the game's random seed and DOSBox-X's timing follow the host's clock.
