CXXFLAGS = -std=c++17 -O2 -Wall -Wextra -pedantic
DATA ?= CG13/Utah Teapot Bezier Patch Data.txt
STEP ?= $(HOME)/.local/share/CompG-AlgoAutumn/OCCT-7.9.2
REFS ?= $(HOME)/.cache/CompG-AlgoAutumn
MODE ?= auto
VARIANT ?= B2
SOLVER := src/$(VARIANT)
BUILD := $(if $(filter B2,$(VARIANT)),build,build/$(VARIANT))
GRID := $(BUILD)/grid

OCCT ?= $(firstword $(wildcard $(HOME)/.local/opt/occt-7.9.2-step/usr $(HOME)/.local/opt/occt-7.9.2/usr) /usr)
LIB = $(OCCT)/lib/x86_64-linux-gnu

.PHONY: check grid help

check: $(BUILD)/check $(GRID)
	$<

grid: check $(STEP)/linkrods.step $(STEP)/screw.step
	$(GRID) "$(DATA)" "$(STEP)" "$(REFS)" "$(MODE)" $(GRID).svg > $(GRID).csv
	rsvg-convert -z 2 $(GRID).svg -o $(GRID).png
	cat $(GRID).csv

help:
	@echo 'make grid DATA="path/to/Utah Teapot Bezier Patch Data.txt" VARIANT=B2'
	@echo 'src/B0  Draw every segment'
	@echo 'src/B1  Cast a ray from each segment midpoint'
	@echo 'src/B2  Clip curves against projected triangles (default)'

$(STEP)/%.step:
	mkdir -p "$(@D)"
	curl -fsSL --remove-on-error "https://raw.githubusercontent.com/Open-Cascade-SAS/OCCT/V7_9_2/data/step/$(@F)" -o "$@"

$(GRID): bench/model.cpp bench/model.hpp bench/hlr.cpp bench/hlr.hpp bench/reference.cpp bench/reference.hpp
$(GRID): CXXFLAGS += -isystem $(OCCT)/include/opencascade
$(GRID): LDLIBS = -L$(LIB) -Wl,--disable-new-dtags,-rpath,$(LIB) \
	-lTKDESTEP -lTKXSBase -lTKHLR -lTKOffset -lTKTopAlgo -lTKBRep -lTKG3d -lTKG2d -lTKMath -lTKernel

$(BUILD)/%: bench/%.cpp bench/scores.hpp src/surface.hpp $(wildcard $(SOLVER)/*.hpp)
	mkdir -p $(@D)
	$(CXX) $(CXXFLAGS) -I$(SOLVER) $(filter %.cpp,$^) -o $@ $(LDLIBS)

.PHONY: check-staged
check-staged:
	git diff --cached --check >/dev/null
	git hook run pre-commit || { echo "See https://github.com/Winfred666/multica-featssship/blob/9364521d034826dea2c187a00d41faa9139aa38a/.githooks/featssship-check.py" >&2; exit 1; }
