CXXFLAGS = -std=c++17 -O2 -Wall -Wextra -pedantic
DATA ?= CG13/Utah Teapot Bezier Patch Data.txt

.PHONY: check grid

check: build/check build/grid
	build/check

grid: check
	build/grid "$(DATA)" build/grid.svg > build/grid.csv
	rsvg-convert -z 2 build/grid.svg -o build/grid.png
	cat build/grid.csv

build/%: bench/%.cpp src/surface.hpp src/visibility.hpp
	mkdir -p build
	$(CXX) $(CXXFLAGS) $< -o $@
