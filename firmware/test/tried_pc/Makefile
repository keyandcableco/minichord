# What's been tried (include/tried_core.h) tested on a computer: see README.md.
#   make            build the harness and run it
#   make BUILD=dir  build in dir instead of ./build
FIRMWARE := $(abspath ../..)
BUILD    ?= build
CXX      ?= g++
CXXFLAGS ?= -std=c++17 -O1 -g -Wall -Wextra -Werror -fsanitize=address,undefined -fno-sanitize-recover=undefined

.PHONY: test clean
test: $(BUILD)/harness
	$(BUILD)/harness

$(BUILD)/harness: harness.cpp $(FIRMWARE)/include/tried_core.h | $(BUILD)
	$(CXX) $(CXXFLAGS) -I$(FIRMWARE)/include harness.cpp -o $@

$(BUILD):
	mkdir -p $@

clean:
	rm -rf $(BUILD)
