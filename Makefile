# reCol: reconstruction of Sid Meier's Colonization (DOS).
# The game's files are not in the repository: point GAME at your installed copy
# (the folder with VICEROY.EXE, e.g. GOG's MPS/COLONIZE).
GAME   ?= extracted/MPS/COLONIZE
PYTHON ?= $(if $(wildcard .venv/bin/python),.venv/bin/python,python3)
GHIDRA_VERSION ?= 11.4.3
GHIDRA ?= toolchain/ghidra_$(GHIDRA_VERSION)_PUBLIC
export GHIDRA_MAXMEM ?= 1500M

.PHONY: FORCE test-pointer all build recomp run build/recol windows macos web-independent standalone web-standalone web-freecol freecol-assets windows-independent macos-independent windows-standalone macos-standalone custom-template insn-test test test-web ref-game web serve flat decomp assets venv clean

all: build

# ---- The game (C + SDL2) ----
CC      ?= cc
CFLAGS  ?= -O2 -g
CFLAGS  += -std=c11 -Wall -Wextra -Wno-unused-parameter -D_DEFAULT_SOURCE
SDL_CFLAGS := $(shell pkg-config --cflags sdl2 2>/dev/null || sdl2-config --cflags)
SDL_LIBS   := $(shell pkg-config --libs sdl2 2>/dev/null || sdl2-config --libs)
HDR := $(wildcard src/*.h src/engine/*.h src/platform/*.h src/dos/*.h src/game/*.h src/third_party/*)
# The platform, with the custom files (src/platform/custom.c: PNG pictures through lodepng, the
# game's MADSPACK containers through src/engine/madspack.c)
PLATFORM_SRC := $(wildcard src/platform/*.c) src/engine/madspack.c
ENGINE_SRC := $(filter-out src/engine/madspack.c,$(wildcard src/engine/*.c)) $(PLATFORM_SRC)
DOS_SRC := $(wildcard src/dos/*.c)
GAME_SRC := $(wildcard src/game/*.c)
# The glue of the functions with native C signatures (docs/NATIVE_SIGNATURES.md), made from their
# NATIVE_ definitions in src/game: their entries and the c_NAME that C callers call.
src/game/native.h src/game/native_adapters.c &: $(filter-out src/game/native_adapters.c,$(GAME_SRC)) tools/native_glue.py
	$(PYTHON) tools/native_glue.py

build: build/recol-independent build/recol-viewer

# The game: the program's own code, recompiled to C from your VICEROY.EXE (build/recomp, not in
# the repository), running on the emulated PC of src/dos.
RECOMP_DIR := build/recomp
RECOMP_STAMP := $(RECOMP_DIR)/.stamp
RECOMP_CFLAGS ?= -O1 -g0 -w
# The recompiler only needs to run again when the set of functions replaced in src/game changes
# (they are generated as orig_NAME), not on every edit to src/game: $(LIFTED_LIST) is rewritten
# only when that set changes.
LIFTED_LIST := $(RECOMP_DIR)/lifted.txt
$(LIFTED_LIST): FORCE
	@$(PYTHON) tools/recomp/lifted.py $@
FORCE:
$(RECOMP_STAMP): $(GAME)/VICEROY.EXE $(wildcard tools/recomp/*.py) tools/rtlink.py $(wildcard re/entry_points.txt re/names.txt) $(LIFTED_LIST)
	@mkdir -p $(RECOMP_DIR)
	$(PYTHON) tools/recomp/recomp.py $< $(RECOMP_DIR)
	touch $@
recomp: $(RECOMP_STAMP)

# (the generator rewrites only the units that changed, so only those are compiled again)
RECOMP_OBJS = $(patsubst %.c,%.o,$(wildcard $(RECOMP_DIR)/*.c))
$(RECOMP_DIR)/%.o: $(RECOMP_DIR)/%.c src/dos/cpu.h
	$(CC) $(RECOMP_CFLAGS) -I src -I $(RECOMP_DIR) -c -o $@ $<

build/recol: $(RECOMP_STAMP)
	$(MAKE) build/recol-link
build/recol-link: $(RECOMP_OBJS) src/game_main.c $(DOS_SRC) $(GAME_SRC) $(PLATFORM_SRC) $(HDR)
	$(CC) $(CFLAGS) $(SDL_CFLAGS) -I src -I $(RECOMP_DIR) -o build/recol src/game_main.c $(DOS_SRC) $(GAME_SRC) $(PLATFORM_SRC) \
	  $(RECOMP_OBJS) $(SDL_LIBS) -lm
	touch $@

# The independent build: no game files needed to build it. The program's own code, loaded from
# the player's VICEROY.EXE at run time, runs in the interpreter, with the replacements of src/game
# at their addresses (tools/lift_table.py makes the glue from re/names.txt and src/game).
INDEP_DIR := build/independent
$(INDEP_DIR)/lift_table.c: re/names.txt $(GAME_SRC) tools/lift_table.py
	$(PYTHON) tools/lift_table.py $(INDEP_DIR)
build/recol-independent: $(INDEP_DIR)/lift_table.c src/game_main.c $(DOS_SRC) $(GAME_SRC) $(PLATFORM_SRC) $(HDR)
	$(CC) $(CFLAGS) -DRECOL_INDEPENDENT $(SDL_CFLAGS) -I src -I $(INDEP_DIR) -o $@ src/game_main.c $(DOS_SRC) \
	  $(GAME_SRC) $(PLATFORM_SRC) $(INDEP_DIR)/lift_table.c $(SDL_LIBS) -lm

# The standalone build (docs/STANDALONE.md): no VICEROY.EXE at all, no recompiled code and no
# interpreter: the C of src/game alone, every call by address dispatched to it, the data segment
# from src/game/data_segment.c. It still reads the game's pictures, sounds and texts at run time.
SA_DIR := build/standalone
$(SA_DIR)/lift_table.c: re/names.txt $(GAME_SRC) tools/lift_table.py
	$(PYTHON) tools/lift_table.py --standalone $(SA_DIR)
# Its drawing is the HD renderer's alone (docs/RENDERER.md): RENDER_8BIT=1 compiles the 8-bit
# renderer in too (RECOL_RENDERER=vga or tee, for debugging). build/recol-standalone-8bit is that
# build, the 8-bit reference tests/hd_test.py compares the standalone build's pictures with.
SA_RENDER := $(if $(RENDER_8BIT),-DRECOL_RENDER_8BIT)
standalone: build/recol-standalone
build/recol-standalone: $(SA_DIR)/lift_table.c src/game_main.c $(DOS_SRC) $(GAME_SRC) $(PLATFORM_SRC) $(HDR)
	$(CC) $(CFLAGS) -DRECOL_STANDALONE $(SA_RENDER) $(SDL_CFLAGS) -I src -I $(SA_DIR) -o $@ src/game_main.c $(DOS_SRC) \
	  $(GAME_SRC) $(PLATFORM_SRC) $(SA_DIR)/lift_table.c $(SDL_LIBS) -lm
build/recol-standalone-8bit: $(SA_DIR)/lift_table.c src/game_main.c $(DOS_SRC) $(GAME_SRC) $(PLATFORM_SRC) $(HDR)
	$(CC) $(CFLAGS) -DRECOL_STANDALONE -DRECOL_RENDER_8BIT $(SDL_CFLAGS) -I src -I $(SA_DIR) -o $@ src/game_main.c \
	  $(DOS_SRC) $(GAME_SRC) $(PLATFORM_SRC) $(SA_DIR)/lift_table.c $(SDL_LIBS) -lm

# The asset viewer (pictures, sprite sets) from the reconstructed MADS engine code.
build/recol-viewer: src/viewer.c $(ENGINE_SRC) $(HDR)
	@mkdir -p build
	$(CC) $(CFLAGS) $(SDL_CFLAGS) -o $@ src/viewer.c $(ENGINE_SRC) $(SDL_LIBS) -lm

run: build/recol-independent
	build/recol-independent $(GAME)

# The C and Python decoders must agree on every picture, sprite set and font of the game.
build/asset_checksums: tests/asset_checksums.c $(ENGINE_SRC) $(HDR)
	@mkdir -p build
	$(CC) $(CFLAGS) $(SDL_CFLAGS) -o $@ $< $(ENGINE_SRC) $(SDL_LIBS) -lm
test: build/asset_checksums
	build/asset_checksums $(GAME) > build/checksums_c.txt
	$(PYTHON) tools/asset_checksums.py $(GAME) > build/checksums_py.txt
	diff build/checksums_c.txt build/checksums_py.txt && echo "assets: C and Python decoders agree on $$(wc -l < build/checksums_c.txt) files"

# The recompiler's translation and the interpreter, instruction by instruction, against Unicorn.
insn-test:
	$(PYTHON) tools/recomp/insn_test.py $(GAME)/VICEROY.EXE

# A copy of the game for the reference runs to write to (saves, settings); the CD image is linked.
ref-game:
	@mkdir -p run/ref-game
	cp -r $(GAME)/. run/ref-game/
	@if [ -f $(GAME)/COLONIZE.GOG ]; then rm -f run/ref-game/COLONIZE.GOG; ln -s $(abspath $(GAME))/COLONIZE.GOG run/ref-game/COLONIZE.GOG; fi
	$(PYTHON) harness/patch_seed.py run/ref-game/VICEROY.EXE $(or $(SEED),1)

# ---- Browser build (Emscripten, in toolchain/emsdk or on PATH) ----
EMSDK ?= toolchain/emsdk
EMCC  ?= $(if $(wildcard $(EMSDK)/upstream/emscripten/emcc),$(EMSDK)/upstream/emscripten/emcc,emcc)
WEBCFLAGS := -O2 -std=c11 -D_DEFAULT_SOURCE -sUSE_SDL=2
WEBLDFLAGS := -O2 -sUSE_SDL=2 -sSTACK_SIZE=4MB -sALLOW_MEMORY_GROWTH \
	-sINVOKE_RUN=0 -sEXPORTED_RUNTIME_METHODS=FS,callMain,ENV -sENVIRONMENT=web -lidbfs.js
# The game waits for the browser (emscripten_sleep, EM_ASYNC_JS) from deep in its calls. Two
# builds of it: recol-jspi.js with JSPI (WebAssembly's promise integration: the game runs about a
# third faster), for the browsers that have it, and recol.js with ASYNCIFY (every function that
# may be on the stack instrumented) for the others; web/index.html loads the one the browser can run.
WEB_ASYNCIFY := -sASYNCIFY -sASYNCIFY_STACK_SIZE=65536
WEB_JSPI := -sJSPI
WEB_RECOMP_OBJS = $(patsubst %.c,%.wo,$(wildcard $(RECOMP_DIR)/*.c))

$(RECOMP_DIR)/%.wo: $(RECOMP_DIR)/%.c src/dos/cpu.h
	$(EMCC) $(WEBCFLAGS) -w -I src -I $(RECOMP_DIR) -c -o $@ $<

web: $(RECOMP_STAMP)
	$(MAKE) build/web/index.html
build/web/index.html: $(WEB_RECOMP_OBJS) src/game_main.c $(DOS_SRC) $(GAME_SRC) $(PLATFORM_SRC) $(HDR) web/index.html
	@mkdir -p build/web
	$(EMCC) $(WEBCFLAGS) $(WEBLDFLAGS) $(WEB_ASYNCIFY) -I src -I $(RECOMP_DIR) -o build/web/recol.js src/game_main.c \
	  $(DOS_SRC) $(GAME_SRC) $(PLATFORM_SRC) $(WEB_RECOMP_OBJS)
	$(EMCC) $(WEBCFLAGS) $(WEBLDFLAGS) $(WEB_JSPI) -I src -I $(RECOMP_DIR) -o build/web/recol-jspi.js src/game_main.c \
	  $(DOS_SRC) $(GAME_SRC) $(PLATFORM_SRC) $(WEB_RECOMP_OBJS)
	cp web/index.html build/web/index.html

# The browser version of the independent build (no game files needed to build it): build/web-independent.
web-independent: build/web-independent/index.html
build/web-independent/index.html: $(INDEP_DIR)/lift_table.c src/game_main.c $(DOS_SRC) $(GAME_SRC) $(PLATFORM_SRC) $(HDR) web/index.html
	@mkdir -p build/web-independent
	$(EMCC) $(WEBCFLAGS) -DRECOL_INDEPENDENT $(WEBLDFLAGS) $(WEB_ASYNCIFY) -I src -I $(INDEP_DIR) \
	  -o build/web-independent/recol.js src/game_main.c $(DOS_SRC) $(GAME_SRC) $(PLATFORM_SRC) $(INDEP_DIR)/lift_table.c
	$(EMCC) $(WEBCFLAGS) -DRECOL_INDEPENDENT $(WEBLDFLAGS) $(WEB_JSPI) -I src -I $(INDEP_DIR) \
	  -o build/web-independent/recol-jspi.js src/game_main.c $(DOS_SRC) $(GAME_SRC) $(PLATFORM_SRC) $(INDEP_DIR)/lift_table.c
	cp web/index.html build/web-independent/index.html

# The browser version of the standalone build: build/web-standalone, with the free asset pack
# (assets/, docs/ASSETS.md) in its files: it starts without Colonization (the page offers the
# player's folder as an option).
PACK_FILES := $(shell find assets -type f 2>/dev/null)
WEB_PACK := --preload-file assets@/assets --exclude-file 'assets/art_spec.*' --exclude-file assets/placeholders.txt
# (what a data file packed apart, FreeCol's below, needs of the program)
WEB_PACKAGES := -sFORCE_FILESYSTEM \
	-sEXPORTED_RUNTIME_METHODS=FS,callMain,ENV,FS_createPath,FS_createDataFile,FS_createPreloadedFile,addRunDependency,removeRunDependency
web-standalone: build/web-standalone/index.html
build/web-standalone/index.html: $(PACK_FILES) $(SA_DIR)/lift_table.c src/game_main.c $(DOS_SRC) $(GAME_SRC) $(PLATFORM_SRC) $(HDR) web/index.html
	@mkdir -p build/web-standalone
	$(EMCC) $(WEBCFLAGS) -DRECOL_STANDALONE $(SA_RENDER) $(WEBLDFLAGS) $(WEB_PACKAGES) $(WEB_ASYNCIFY) $(WEB_PACK) -I src -I $(SA_DIR) \
	  -o build/web-standalone/recol.js src/game_main.c $(DOS_SRC) $(GAME_SRC) $(PLATFORM_SRC) $(SA_DIR)/lift_table.c
	$(EMCC) $(WEBCFLAGS) -DRECOL_STANDALONE $(SA_RENDER) $(WEBLDFLAGS) $(WEB_PACKAGES) $(WEB_JSPI) $(WEB_PACK) -I src -I $(SA_DIR) \
	  -o build/web-standalone/recol-jspi.js src/game_main.c $(DOS_SRC) $(GAME_SRC) $(PLATFORM_SRC) $(SA_DIR)/lift_table.c
	sed 's/data-standalone="0"/data-standalone="1"/' web/index.html > build/web-standalone/index.html

# FreeCol's music and sounds in the browser: a data file of their own next to the page
# (freecol.data, with freecol.js, which the page loads before the program when it is there), never
# compiled into the program: `make freecol-assets web-standalone web-freecol`. The music is not in
# it: tools/freecol_web.py converts the pieces smaller (mono 22,050 Hz Ogg Vorbis: soundfile and
# numpy in $(MUSIC_PYTHON); without them they are served as they are) into
# build/web-standalone/freecol/sound/music/, fetched by the game when it first plays each one;
# freecol.data (build/freecol-web) has the rest and their index.
FILE_PACKAGER ?= $(if $(findstring /,$(EMCC)),$(dir $(EMCC))tools/file_packager,file_packager)
MUSIC_PYTHON ?= $(PYTHON)
web-freecol: build/web-standalone/freecol.data
build/web-standalone/freecol.data: build/freecol/CREDITS.txt tools/freecol_web.py
	@mkdir -p build/web-standalone
	$(MUSIC_PYTHON) tools/freecol_web.py --src build/freecol --pack build/freecol-web --served build/web-standalone/freecol
	$(FILE_PACKAGER) $@ --preload build/freecol-web@/freecol --js-output=build/web-standalone/freecol.js --no-node

# FreeCol's music and sounds (docs/ASSETS.md): downloaded from FreeCol's repository at the commit
# tools/freecol_assets.txt pins, checked against its checksums, into build/freecol with their
# licences and credits (never into the repository). Downloads are kept in build/freecol-cache.
freecol-assets: build/freecol/CREDITS.txt
build/freecol/CREDITS.txt: tools/freecol_assets.txt tools/fetch_freecol.py tools/freecol_map.py
	$(PYTHON) tools/fetch_freecol.py

# The browser build in headless Chromium (Playwright): choose the game folder, start, screenshot.
test-web: web
	$(PYTHON) tests/web_smoke.py $(GAME) build/web-title.png

serve: web
	cd build/web && python3 -m http.server $${PORT:-8000}

# The game's pictures and sprites as PNGs to edit, laid out as the custom folder wants them
# (src/platform/custom.c): build/custom
custom-template:
	$(PYTHON) tools/export_custom.py $(GAME) build/custom
# The game's full-screen pictures as a wider window shows them, with RECOL_SIDES's sides (or the side
# art in custom/sidebar): build/sides_preview GAME OUT_DIR
build/sides_preview: tools/sides_preview.c $(ENGINE_SRC) $(HDR)
	@mkdir -p build
	$(CC) $(CFLAGS) $(SDL_CFLAGS) -I src -o $@ tools/sides_preview.c $(ENGINE_SRC) $(SDL_LIBS) -lm
# The system's mouse pointer over the window (tests/pointer_sidebar.c): no game files needed.
build/pointer_sidebar: tests/pointer_sidebar.c $(PLATFORM_SRC) $(HDR)
	@mkdir -p build
	$(CC) $(CFLAGS) $(SDL_CFLAGS) -I src -o $@ tests/pointer_sidebar.c $(PLATFORM_SRC) $(SDL_LIBS) -lm
test-pointer: build/pointer_sidebar
	build/pointer_sidebar
build/custom_files: tests/custom_files.c $(PLATFORM_SRC) $(HDR)
	$(CC) $(CFLAGS) $(SDL_CFLAGS) -I src -o $@ tests/custom_files.c $(PLATFORM_SRC) $(SDL_LIBS) -lm

venv:
	python3 -m venv .venv && .venv/bin/pip install -q capstone unicorn pillow numpy playwright python-xlib soundfile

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

# ---- Windows build, cross-compiled with Zig (toolchain/zig) and SDL2's MinGW release
# (toolchain/sdl2-mingw); the result runs on Windows, or under Wine ----
ZIG ?= toolchain/zig/zig
WINARCH ?= x86_64
SDL_MINGW ?= toolchain/sdl2-mingw/$(if $(filter x86,$(WINARCH)),i686,x86_64)-w64-mingw32
WINCC = $(ZIG) cc -target $(WINARCH)-windows-gnu
WIN_CFLAGS = -O2 -std=c11 -D_DEFAULT_SOURCE -I $(SDL_MINGW)/include/SDL2 -Dmain=SDL_main
WIN_RECOMP_OBJS = $(patsubst %.c,%.$(WINARCH).wino,$(wildcard $(RECOMP_DIR)/*.c))

$(RECOMP_DIR)/%.$(WINARCH).wino: $(RECOMP_DIR)/%.c src/dos/cpu.h
	$(WINCC) -O1 -w -I src -I $(RECOMP_DIR) -c -o $@ $<

windows: $(RECOMP_STAMP)
	$(MAKE) build/windows-$(WINARCH)/recol.exe
build/windows-$(WINARCH)/recol.exe: $(WIN_RECOMP_OBJS) src/game_main.c $(DOS_SRC) $(GAME_SRC) $(PLATFORM_SRC) $(HDR)
	@mkdir -p build/windows-$(WINARCH)
	$(WINCC) $(WIN_CFLAGS) -I src -I $(RECOMP_DIR) -o $@ src/game_main.c $(DOS_SRC) $(GAME_SRC) $(PLATFORM_SRC) \
	  $(WIN_RECOMP_OBJS) $(SDL_MINGW)/lib/libSDL2main.a $(SDL_MINGW)/lib/libSDL2.dll.a
	cp $(SDL_MINGW)/bin/SDL2.dll build/windows-$(WINARCH)/

# The independent Windows build (no game files needed to build it): build/windows-independent-$(WINARCH).
WIN_INDEP = build/windows-independent-$(WINARCH)
windows-independent: $(WIN_INDEP)/recol.exe
$(WIN_INDEP)/recol.exe: $(INDEP_DIR)/lift_table.c src/game_main.c $(DOS_SRC) $(GAME_SRC) $(PLATFORM_SRC) $(HDR)
	@mkdir -p $(WIN_INDEP)
	$(WINCC) $(WIN_CFLAGS) -DRECOL_INDEPENDENT -I src -I $(INDEP_DIR) -o $@ src/game_main.c $(DOS_SRC) $(GAME_SRC) \
	  $(PLATFORM_SRC) $(INDEP_DIR)/lift_table.c $(SDL_MINGW)/lib/libSDL2main.a $(SDL_MINGW)/lib/libSDL2.dll.a
	cp $(SDL_MINGW)/bin/SDL2.dll $(WIN_INDEP)/

# ---- macOS build, cross-compiled with Zig and SDL2's macOS framework (toolchain/sdl2-macos,
# from SDL2's .dmg): build/macos-$(MACARCH)/reCol.app (MACARCH aarch64 or x86_64) ----
MACARCH ?= aarch64
SDL_MACOS ?= toolchain/sdl2-macos/SDL2
MACCC = $(ZIG) cc -target $(MACARCH)-macos
MAC_CFLAGS = -O2 -std=c11 -D_DEFAULT_SOURCE -I $(SDL_MACOS)/SDL2.framework/Headers
MAC_RECOMP_OBJS = $(patsubst %.c,%.$(MACARCH).maco,$(wildcard $(RECOMP_DIR)/*.c))
MAC_APP = build/macos-$(MACARCH)/reCol.app

$(RECOMP_DIR)/%.$(MACARCH).maco: $(RECOMP_DIR)/%.c src/dos/cpu.h
	$(MACCC) -O1 -w -I src -I $(RECOMP_DIR) -c -o $@ $<

define MAC_PLIST
	printf '%s\n' '<?xml version="1.0" encoding="UTF-8"?>' \
	  '<!DOCTYPE plist PUBLIC "-//Apple//DTD PLIST 1.0//EN" "http://www.apple.com/DTDs/PropertyList-1.0.dtd">' \
	  '<plist version="1.0"><dict>' \
	  '<key>CFBundleExecutable</key><string>recol</string>' \
	  '<key>CFBundleIdentifier</key><string>org.recol.reCol</string>' \
	  '<key>CFBundleName</key><string>reCol</string>' \
	  '<key>CFBundlePackageType</key><string>APPL</string>' \
	  '<key>CFBundleShortVersionString</key><string>0.1</string>' \
	  '<key>NSHighResolutionCapable</key><true/>' \
	  '</dict></plist>' > $(1)/Contents/Info.plist
endef

macos: $(RECOMP_STAMP)
	$(MAKE) $(MAC_APP)/Contents/MacOS/recol
$(MAC_APP)/Contents/MacOS/recol: $(MAC_RECOMP_OBJS) src/game_main.c $(DOS_SRC) $(GAME_SRC) $(PLATFORM_SRC) $(HDR)
	@mkdir -p $(MAC_APP)/Contents/MacOS $(MAC_APP)/Contents/Frameworks
	cp -R $(SDL_MACOS)/SDL2.framework $(MAC_APP)/Contents/Frameworks/
	$(MACCC) $(MAC_CFLAGS) -I src -I $(RECOMP_DIR) -o $@ src/game_main.c $(DOS_SRC) $(GAME_SRC) $(PLATFORM_SRC) \
	  $(MAC_RECOMP_OBJS) -F $(SDL_MACOS) -framework SDL2 -Wl,-rpath,@executable_path/../Frameworks
	$(call MAC_PLIST,$(MAC_APP))

# The independent macOS build (no game files needed to build it): build/macos-independent-$(MACARCH)/reCol.app.
MAC_INDEP_APP = build/macos-independent-$(MACARCH)/reCol.app
macos-independent: $(MAC_INDEP_APP)/Contents/MacOS/recol
$(MAC_INDEP_APP)/Contents/MacOS/recol: $(INDEP_DIR)/lift_table.c src/game_main.c $(DOS_SRC) $(GAME_SRC) $(PLATFORM_SRC) $(HDR)
	@mkdir -p $(MAC_INDEP_APP)/Contents/MacOS $(MAC_INDEP_APP)/Contents/Frameworks
	cp -R $(SDL_MACOS)/SDL2.framework $(MAC_INDEP_APP)/Contents/Frameworks/
	$(MACCC) $(MAC_CFLAGS) -DRECOL_INDEPENDENT -I src -I $(INDEP_DIR) -o $@ src/game_main.c $(DOS_SRC) $(GAME_SRC) \
	  $(PLATFORM_SRC) $(INDEP_DIR)/lift_table.c -F $(SDL_MACOS) -framework SDL2 -Wl,-rpath,@executable_path/../Frameworks
	$(call MAC_PLIST,$(MAC_INDEP_APP))

# The standalone builds for Windows and macOS (no game files needed to build or to play them:
# docs/STANDALONE.md): build/windows-standalone-$(WINARCH)/recol.exe and
# build/macos-standalone-$(MACARCH)/reCol.app. The pack (assets/) and FreeCol's files
# (build/freecol) go next to the program: the releases (.github/workflows/build.yml) put them there.
WIN_SA = build/windows-standalone-$(WINARCH)
windows-standalone: $(WIN_SA)/recol.exe
$(WIN_SA)/recol.exe: $(SA_DIR)/lift_table.c src/game_main.c $(DOS_SRC) $(GAME_SRC) $(PLATFORM_SRC) $(HDR)
	@mkdir -p $(WIN_SA)
	$(WINCC) $(WIN_CFLAGS) -DRECOL_STANDALONE $(SA_RENDER) -I src -I $(SA_DIR) -o $@ src/game_main.c $(DOS_SRC) $(GAME_SRC) \
	  $(PLATFORM_SRC) $(SA_DIR)/lift_table.c $(SDL_MINGW)/lib/libSDL2main.a $(SDL_MINGW)/lib/libSDL2.dll.a
	cp $(SDL_MINGW)/bin/SDL2.dll $(WIN_SA)/

MAC_SA_APP = build/macos-standalone-$(MACARCH)/reCol.app
macos-standalone: $(MAC_SA_APP)/Contents/MacOS/recol
$(MAC_SA_APP)/Contents/MacOS/recol: $(SA_DIR)/lift_table.c src/game_main.c $(DOS_SRC) $(GAME_SRC) $(PLATFORM_SRC) $(HDR)
	@mkdir -p $(MAC_SA_APP)/Contents/MacOS $(MAC_SA_APP)/Contents/Frameworks
	cp -R $(SDL_MACOS)/SDL2.framework $(MAC_SA_APP)/Contents/Frameworks/
	$(MACCC) $(MAC_CFLAGS) -DRECOL_STANDALONE $(SA_RENDER) -I src -I $(SA_DIR) -o $@ src/game_main.c $(DOS_SRC) $(GAME_SRC) \
	  $(PLATFORM_SRC) $(SA_DIR)/lift_table.c -F $(SDL_MACOS) -framework SDL2 -Wl,-rpath,@executable_path/../Frameworks
	$(call MAC_PLIST,$(MAC_SA_APP))
