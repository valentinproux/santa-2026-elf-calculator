# Outils C++ des expériences. Les solveurs de src/elfcalc et src/zero se compilent tout seuls au
# premier lancement. Linux x86-64 seulement ; gros_hasard, zero et registres demandent AVX-512.

CXX ?= g++
CXXFLAGS ?= -O3 -march=native -std=c++20 -pthread
ENGINE = $(wildcard src/blocs/engine/*)

TOOLS = blocs echanges candidats test5 sonde prets

.PHONY: all test lint score clean
all: $(addprefix build/,$(TOOLS))

build:
	mkdir -p build

build/blocs: src/blocs/blocs.cpp $(ENGINE) | build
	$(CXX) $(CXXFLAGS) $< -o $@

build/echanges: experiments/echanges/echanges.cpp | build
	$(CXX) $(CXXFLAGS) $< -o $@

build/candidats: experiments/apprentissage/candidats.cpp | build
	$(CXX) $(CXXFLAGS) $< -o $@

build/test5: experiments/gros_hasard/test5.cpp experiments/gros_hasard/probe5.h | build
	$(CXX) $(CXXFLAGS) $< -o $@

build/sonde: experiments/gros_hasard/sonde.cpp experiments/gros_hasard/probe5.h $(ENGINE) | build
	$(CXX) $(CXXFLAGS) -Isrc/blocs $< -o $@

# Le moteur de blocs, avec walk.patch par-dessus.
build/prets: experiments/prets/prets.cpp experiments/prets/walk.patch $(ENGINE) | build
	rm -rf build/prets_src && mkdir -p build/prets_src && cp -r src/blocs/engine build/prets_src/
	patch -s build/prets_src/engine/walk.h experiments/prets/walk.patch
	$(CXX) $(CXXFLAGS) -Ibuild/prets_src $< -o $@

# Séparé : demande libhwy-dev.
build/ensemble: src/registres/ensemble.cpp src/registres/profond.hpp | build
	$(CXX) $(CXXFLAGS) $< -o $@ -lhwy_contrib -lhwy

test:
	python -m pytest -q

lint:
	ruff check .

score:
	PYTHONPATH=src python -m elfcalc.score submissions/base_123806.csv

clean:
	rm -rf build
