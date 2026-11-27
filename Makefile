# reCol: reconstruction of Sid Meier's Colonization (DOS).
# The game's files are not in the repository: point GAME at your installed copy
# (the folder with VICEROY.EXE, e.g. GOG's MPS/COLONIZE).
GAME   ?= extracted/MPS/COLONIZE
PYTHON ?= $(if $(wildcard .venv/bin/python),.venv/bin/python,python3)
GHIDRA_VERSION ?= 11.4.3
GHIDRA ?= toolchain/ghidra_$(GHIDRA_VERSION)_PUBLIC
export GHIDRA_MAXMEM ?= 1500M

.PHONY: all flat decomp assets venv clean

all: flat

venv:
	python3 -m venv .venv && .venv/bin/pip install -q capstone pillow numpy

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
