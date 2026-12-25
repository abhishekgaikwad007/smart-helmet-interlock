CXX ?= g++
CXXFLAGS ?= -std=c++11 -Wall -Wextra -O2
all: test demo
build/test_core: tests/test_core.cpp core/smart_helmet_core.h sim/traces.h
	@mkdir -p build && $(CXX) $(CXXFLAGS) tests/test_core.cpp -o $@
build/demo: sim/demo.cpp core/smart_helmet_core.h sim/traces.h
	@mkdir -p build && $(CXX) $(CXXFLAGS) sim/demo.cpp -o $@
test: build/test_core
	./build/test_core
demo: build/demo
	./build/demo
clean:
	rm -rf build
.PHONY: all test demo clean
