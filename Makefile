CXXFLAGS = -std=c++17 -O2 -Wall -Wextra -pedantic
DATA ?= CG13/Utah Teapot Bezier Patch Data.txt
STEP ?= $(HOME)/.local/share/CompG-AlgoAutumn/OCCT-7.9.2
REFS ?= $(HOME)/.cache/CompG-AlgoAutumn
MODE ?= auto
PLATES ?= build/plates
POMNI ?= build/pomni
VARIANT ?= B2
SOLVER := src/$(VARIANT)
BUILD := $(if $(filter B2,$(VARIANT)),build,build/$(VARIANT))
GRID := $(BUILD)/grid
PREDICT := build/B0/predict build/B1/predict build/B2/predict

OCCT ?= $(firstword $(wildcard $(HOME)/.local/opt/occt-7.9.2-step/usr $(HOME)/.local/opt/occt-7.9.2/usr) /usr)
PNG ?= $(firstword $(wildcard $(HOME)/.local/opt/compg-png/usr) /usr)
LIB = $(OCCT)/lib/x86_64-linux-gnu

.PHONY: check grid figures help pomni-pilot pomni-freeze pomni-run pomni-plot pomni-sensitivity

check: $(BUILD)/check $(GRID)
	$<

grid: check $(STEP)/linkrods.step $(STEP)/screw.step
	$(GRID) "$(DATA)" "$(STEP)" "$(REFS)" "$(MODE)" $(GRID).svg > $(GRID).csv
	rsvg-convert -z 2 $(GRID).svg -o $(GRID).png
	cat $(GRID).csv

figures: $(BUILD)/figures
	mkdir -p "$(PLATES)"
	$< "$(DATA)" "$(REFS)" "$(MODE)" "$(PLATES)" "$(MIXED)" > "$(PLATES)/scores.csv"
	for f in utah occlusion; do rsvg-convert -w 1800 "$(PLATES)/$$f.svg" -o "$(PLATES)/$$f.png" || exit 1; done
	cat "$(PLATES)/scores.csv"

pomni-pilot pomni-run: $(PREDICT)

pomni-pilot pomni-freeze pomni-run pomni-plot pomni-sensitivity: $(BUILD)/dense
	$(BUILD)/dense $(@:pomni-%=%) "$(POMNI)$(if $(filter pomni-pilot,$@),/pilot)"
	$(if $(filter pomni-plot pomni-sensitivity,$@),for f in "$(POMNI)$(if $(filter pomni-sensitivity,$@),/sensitivity)"/plates/*.svg; do rsvg-convert -w 3780 "$$f" -o "$${f%.svg}.png" || exit 1; done)

help:
	@echo 'make grid DATA="path/to/Utah Teapot Bezier Patch Data.txt" VARIANT=B2'
	@echo 'src/B0  Draw every segment'
	@echo 'src/B1  Cast a ray from each segment midpoint'
	@echo 'src/B2  Clip curves against projected triangles (default)'
	@echo 'make figures DATA="path/to/Utah Teapot Bezier Patch Data.txt" (B2, libpng-dev)'
	@echo 'MIXED="..." overrides the 32 space-separated per-patch interior counts'
	@echo 'make pomni-pilot (independent view, 5 s checkpoint, 900 s limit)'
	@echo 'make pomni-freeze, make pomni-run, make pomni-plot (POMNI=build/pomni)'
	@echo 'make pomni-sensitivity POMNI=path/to/R1038 (segments and tables from the published batch)'

$(STEP)/%.step:
	mkdir -p "$(@D)"
	curl -fsSL --remove-on-error "https://raw.githubusercontent.com/Open-Cascade-SAS/OCCT/V7_9_2/data/step/$(@F)" -o "$@"

$(BUILD)/dense: bench/dense.cpp bench/dense.hpp bench/pomni.cpp bench/pomni.hpp bench/measurements.cpp bench/plates.cpp bench/sensitivity.cpp
$(GRID) $(BUILD)/figures $(BUILD)/dense: bench/model.cpp bench/model.hpp bench/hlr.cpp bench/hlr.hpp bench/reference.cpp bench/reference.hpp
$(GRID) $(BUILD)/figures $(BUILD)/dense $(PREDICT): CXXFLAGS += -isystem $(OCCT)/include/opencascade
$(GRID) $(BUILD)/figures $(BUILD)/dense $(PREDICT): LDLIBS = -L$(LIB) -Wl,--disable-new-dtags,-rpath,$(LIB) \
	-lTKDESTEP -lTKXSBase -lTKHLR -lTKOffset -lTKTopAlgo -lTKBRep -lTKG3d -lTKG2d -lTKMath -lTKernel

$(BUILD)/figures: bench/drawing.hpp bench/lines.cpp bench/shade.cpp $(wildcard src/B2/*.hpp)
$(BUILD)/figures: CXXFLAGS += -isystem $(PNG)/include
$(BUILD)/figures: LDLIBS += -L$(PNG)/lib/x86_64-linux-gnu -lpng

build/B2/predict: CXXFLAGS += -DDENSE_B2
$(PREDICT): build/%/predict: bench/predict.cpp bench/pomni.cpp bench/pomni.hpp bench/model.cpp bench/model.hpp bench/reference.hpp src/surface.hpp $(wildcard src/B*/*.hpp)
	mkdir -p $(@D)
	$(CXX) $(CXXFLAGS) -Isrc/$* $(filter %.cpp,$^) -o $@ $(LDLIBS)

$(BUILD)/%: bench/%.cpp bench/scores.hpp src/surface.hpp $(wildcard $(SOLVER)/*.hpp)
	mkdir -p $(@D)
	$(CXX) $(CXXFLAGS) -I$(SOLVER) $(filter %.cpp,$^) -o $@ $(LDLIBS)

.PHONY: check-staged
check-staged:
	git diff --cached --check >/dev/null
	git hook run pre-commit || { echo "See https://github.com/Winfred666/multica-featssship/blob/9364521d034826dea2c187a00d41faa9139aa38a/.githooks/featssship-check.py" >&2; exit 1; }
