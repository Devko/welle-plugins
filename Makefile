# make            the checker and the three templates, into build/
# make check      checks the templates and every folder of plugins/ that has been built
CXX ?= g++
# -march=goldmont: what the Maschine+ has (SSE4.2, no AVX). The C++ library goes into the plug-in, so that it runs on any system.
PLUGIN := -std=c++17 -O2 -march=goldmont -fPIC -shared -fvisibility=hidden -static-libstdc++ -static-libgcc -Wall -Wextra -Wno-missing-field-initializers -Iinclude
KINDS := synth effect notes

all: build/host $(KINDS:%=build/small-%/plugin.clap)
build/host: tools/host.cpp
	@mkdir -p $(@D); $(CXX) -std=c++17 -O2 -Wall -Wextra -Wno-missing-field-initializers -Iinclude -o $@ $< -ldl -pthread
build/small-%/plugin.clap: template/%/plugin.cpp template/%/plugin.txt template/plugin.hpp build/host
	@mkdir -p $(@D); cp template/$*/plugin.txt $(@D)/; rm -f $(@D)/sounds.txt; $(CXX) $(PLUGIN) -o $@ $<; build/host sounds $(@D)
check: all
	python3 tools/check.py $(KINDS:%=build/small-%)
clean:
	rm -rf build
.PHONY: all check clean
