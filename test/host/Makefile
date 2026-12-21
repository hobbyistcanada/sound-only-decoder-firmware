# Host (PC) tests: DCC decoder unit tests and the sound engine simulator.
#   make -C test/host test     # unit tests
#   make -C test/host simrun   # build a pack from sounds/emd-diesel and render sim.wav
ROOT := ../..
CXX ?= g++
CXXFLAGS ?= -std=gnu++17 -O2 -Wall -Wextra -Werror -fsanitize=address,undefined -g
INC := -I$(ROOT)/lib/DccCore/src -I$(ROOT)/lib/SoundCore/src
CORE := $(ROOT)/lib/DccCore/src/DccDecoder.cpp $(wildcard $(ROOT)/lib/SoundCore/src/*.cpp)
B := build

all: test simrun

$(B):
	mkdir -p $(B)

$(B)/dcc_tests: dcc_tests.cpp $(CORE) | $(B)
	$(CXX) $(CXXFLAGS) $(INC) $^ -o $@

$(B)/sim: sim.cpp $(CORE) | $(B)
	$(CXX) $(CXXFLAGS) $(INC) $^ -o $@

test: $(B)/dcc_tests
	./$(B)/dcc_tests

simrun: $(B)/sim
	python3 $(ROOT)/tools/soundpack.py build $(ROOT)/sounds/emd-diesel -o $(B)/pcm.bin
	python3 $(ROOT)/tools/soundpack.py build $(ROOT)/sounds/emd-diesel -o $(B)/adpcm.bin --format adpcm
	./$(B)/sim $(B)/pcm.bin $(B)/sim_pcm.wav
	./$(B)/sim $(B)/adpcm.bin $(B)/sim_adpcm.wav

clean:
	rm -rf $(B)

.PHONY: all test simrun clean
