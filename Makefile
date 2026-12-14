CXXFLAGS = -std=c++17 -O2 -Wall -Wextra -pedantic
DATA ?= CG13/Utah Teapot Bezier Patch Data.txt

OCCT ?= $(or $(wildcard $(HOME)/.local/opt/occt-7.9.2/usr),/usr)
LIB = $(OCCT)/lib/x86_64-linux-gnu

.PHONY: check grid

check: build/check build/grid
	build/check

grid: check
	build/grid "$(DATA)" build/grid.svg > build/grid.csv
	rsvg-convert -z 2 build/grid.svg -o build/grid.png
	cat build/grid.csv

build/grid: bench/hlr.cpp bench/hlr.hpp
build/grid: CXXFLAGS += -isystem $(OCCT)/include/opencascade
build/grid: LDLIBS = -L$(LIB) -Wl,--disable-new-dtags,-rpath,$(LIB) \
	-lTKHLR -lTKOffset -lTKTopAlgo -lTKBRep -lTKG3d -lTKG2d -lTKMath -lTKernel

build/%: bench/%.cpp bench/scores.hpp src/surface.hpp src/visibility.hpp
	mkdir -p build
	$(CXX) $(CXXFLAGS) $(filter %.cpp,$^) -o $@ $(LDLIBS)
