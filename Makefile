# reCol: reconstruction of Sid Meier's Colonization (DOS).
# The game's files are not in the repository: point GAME at your installed copy
# (the folder with VICEROY.EXE, e.g. GOG's MPS/COLONIZE).
GAME   ?= extracted/MPS/COLONIZE
PYTHON ?= $(if $(wildcard .venv/bin/python),.venv/bin/python,python3)
GHIDRA_VERSION ?= 11.4.3
GHIDRA ?= toolchain/ghidra_$(GHIDRA_VERSION)_PUBLIC
export GHIDRA_MAXMEM ?= 1500M

.PHONY: all build run test test-web ref-game web serve flat decomp assets venv clean

all: build

# ---- The game (C + SDL2) ----
CC      ?= cc
CFLAGS  ?= -O2 -g
CFLAGS  += -std=c11 -Wall -Wextra -Wno-unused-parameter -D_DEFAULT_SOURCE
SDL_CFLAGS := $(shell pkg-config --cflags sdl2 2>/dev/null || sdl2-config --cflags)
SDL_LIBS   := $(shell pkg-config --libs sdl2 2>/dev/null || sdl2-config --libs)
SRC := $(wildcard src/*.c src/engine/*.c src/platform/*.c)
HDR := $(wildcard src/*.h src/engine/*.h src/platform/*.h)

build: build/recol
build/recol: $(SRC) $(HDR)
	@mkdir -p build
	$(CC) $(CFLAGS) $(SDL_CFLAGS) -o $@ $(SRC) $(SDL_LIBS) -lm

run: build/recol
	build/recol $(GAME)

# The C and Python decoders must agree on every picture, sprite set and font of the game.
ENGINE_SRC := $(wildcard src/engine/*.c src/platform/*.c)
build/asset_checksums: tests/asset_checksums.c $(ENGINE_SRC) $(HDR)
	@mkdir -p build
	$(CC) $(CFLAGS) $(SDL_CFLAGS) -o $@ $< $(ENGINE_SRC) $(SDL_LIBS) -lm
test: build/asset_checksums
	build/asset_checksums $(GAME) > build/checksums_c.txt
	$(PYTHON) tools/asset_checksums.py $(GAME) > build/checksums_py.txt
	diff build/checksums_c.txt build/checksums_py.txt && echo "assets: C and Python decoders agree on $$(wc -l < build/checksums_c.txt) files"

# A copy of the game for the reference runs to write to (saves, settings); the CD image is linked.
ref-game:
	@mkdir -p run/ref-game
	cp -r $(GAME)/. run/ref-game/
	@if [ -f $(GAME)/COLONIZE.GOG ]; then rm -f run/ref-game/COLONIZE.GOG; ln -s $(abspath $(GAME))/COLONIZE.GOG run/ref-game/COLONIZE.GOG; fi
	$(PYTHON) harness/patch_seed.py run/ref-game/VICEROY.EXE $(or $(SEED),1)

# ---- Browser build (Emscripten, in toolchain/emsdk or on PATH) ----
EMSDK ?= toolchain/emsdk
EMCC  ?= $(if $(wildcard $(EMSDK)/upstream/emscripten/emcc),$(EMSDK)/upstream/emscripten/emcc,emcc)
WEBFLAGS := -O2 -std=c11 -D_DEFAULT_SOURCE -sUSE_SDL=2 -sASYNCIFY -sALLOW_MEMORY_GROWTH \
	-sINVOKE_RUN=0 -sEXPORTED_RUNTIME_METHODS=FS,callMain -sENVIRONMENT=web -lidbfs.js

web: build/web/index.html
build/web/index.html: $(SRC) $(HDR) web/index.html
	@mkdir -p build/web
	$(EMCC) $(WEBFLAGS) -o build/web/recol.js $(SRC)
	cp web/index.html build/web/index.html

# The browser build in headless Chromium (Playwright): choose the game folder, start, screenshot.
test-web: web
	$(PYTHON) tests/web_smoke.py $(GAME) build/web-title.png

serve: web
	cd build/web && python3 -m http.server $${PORT:-8000}

venv:
	python3 -m venv .venv && .venv/bin/pip install -q capstone pillow numpy playwright python-xlib

# One flat MZ executable with the RTLink overlays in place, and the overlay/thunk map
flat: build/viceroy_flat.exe
build/viceroy_flat.exe build/viceroy_map.json: $(GAME)/VICEROY.EXE tools/rtlink.py
	@mkdir -p build
	$(PYTHON) tools/rtlink.py $< -o build/viceroy_flat.exe -m build/viceroy_map.json

# Ghidra project + decompiled C of every function (build/decomp, functions.tsv)
decomp: build/viceroy_flat.exe
	@test -x $(GHIDRA)/support/analyzeHeadless || { echo "Ghidra $(GHIDRA_VERSION) not found in $(GHIDRA) (needs JDK 21)"; exit 1; }
	@mkdir -p build/ghidra
	rm -rf build/decomp
	$(GHIDRA)/support/analyzeHeadless build/ghidra viceroy -import build/viceroy_flat.exe -overwrite \
	  -scriptPath re/ghidra_scripts -preScript SeedOverlays.java $(CURDIR)/build/viceroy_map.json \
	  -postScript ExportDecomp.java $(CURDIR)/build/decomp -analysisTimeoutPerFile 3000

# Every picture and sprite set as PNG, for inspection (build/assets)
assets:
	$(PYTHON) tools/render_assets.py $(GAME) build/assets

clean:
	rm -rf build
