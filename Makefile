CXXFLAGS = -std=c++17 -O2 -Wall -Wextra -pedantic
DATA ?= CG13/Utah Teapot Bezier Patch Data.txt
STEP ?= $(HOME)/.local/share/CompG-AlgoAutumn/OCCT-7.9.2
REFS ?= $(HOME)/.cache/CompG-AlgoAutumn
MODE ?= auto

OCCT ?= $(firstword $(wildcard $(HOME)/.local/opt/occt-7.9.2-step/usr $(HOME)/.local/opt/occt-7.9.2/usr) /usr)
LIB = $(OCCT)/lib/x86_64-linux-gnu

.PHONY: check grid

check: build/check build/grid
	build/check

grid: check $(STEP)/linkrods.step $(STEP)/screw.step
	build/grid "$(DATA)" "$(STEP)" "$(REFS)" "$(MODE)" build/grid.svg > build/grid.csv
	rsvg-convert -z 2 build/grid.svg -o build/grid.png
	cat build/grid.csv

$(STEP)/%.step:
	mkdir -p "$(@D)"
	curl -fsSL --remove-on-error "https://raw.githubusercontent.com/Open-Cascade-SAS/OCCT/V7_9_2/data/step/$(@F)" -o "$@"

build/grid: bench/model.cpp bench/model.hpp bench/hlr.cpp bench/hlr.hpp bench/reference.cpp bench/reference.hpp
build/grid: CXXFLAGS += -isystem $(OCCT)/include/opencascade
build/grid: LDLIBS = -L$(LIB) -Wl,--disable-new-dtags,-rpath,$(LIB) \
	-lTKDESTEP -lTKXSBase -lTKHLR -lTKOffset -lTKTopAlgo -lTKBRep -lTKG3d -lTKG2d -lTKMath -lTKernel

build/%: bench/%.cpp bench/scores.hpp src/surface.hpp src/pipeline.hpp src/visibility.hpp
	mkdir -p build
	$(CXX) $(CXXFLAGS) $(filter %.cpp,$^) -o $@ $(LDLIBS)

.PHONY: check-staged
check-staged:
	git diff --cached --check >/dev/null
	git hook run pre-commit || { echo "See https://github.com/Winfred666/multica-featssship/blob/9364521d034826dea2c187a00d41faa9139aa38a/.githooks/featssship-check.py" >&2; exit 1; }
