CXX ?= c++
CXXFLAGS ?= -O2 -g
WITH_PASSES ?= 0
COMMON := -std=c++17 -Wall -Wextra -Wpedantic -fno-exceptions -fno-rtti -I.
CORE := libtcpp.cpp tcppmem.cpp tcpptype.cpp tcppmangle.cpp tcpplex.cpp tcpppp.cpp tcppparse.cpp x86_64-gen.cpp tcppelf.cpp
PLAIN := $(CORE:%.cpp=build/plain/%.o)
PASSES := $(CORE:%.cpp=build/passes/%.o) build/passes/passes/stats.o build/passes/passes/layout.o
LINUX := build/plain/tcpp.o build/passes/tcpp.o build/plain/tcpplink.o build/passes/tcpplink.o

ifeq ($(WITH_PASSES),1)
SELECTED := build/passes
else ifeq ($(WITH_PASSES),0)
SELECTED := build/plain
else
$(error WITH_PASSES must be 0 or 1)
endif

.PHONY: all core tcpp check clean bootstrap-probe
all: tcpp
core: $(SELECTED)/libtcpp.a

# Always select the requested variant, even when switching back without clean.
tcpp: $(SELECTED)/tcpp
	cp $< $@

build/plain/libtcpp.a: $(PLAIN)
	$(AR) rcs $@ $^

build/passes/libtcpp.a: $(PASSES)
	$(AR) rcs $@ $^

build/%/tcpp: build/%/tcpp.o build/%/tcpplink.o build/%/libtcpp.a
	$(CXX) $(CXXFLAGS) $(LDFLAGS) $^ $(LDLIBS) -o $@

build/plain/%.o: %.cpp
	@mkdir -p $(@D)
	$(CXX) $(CPPFLAGS) $(CXXFLAGS) $(COMMON) -MMD -MP -c $< -o $@

build/passes/%.o: %.cpp
	@mkdir -p $(@D)
	$(CXX) $(CPPFLAGS) $(CXXFLAGS) $(COMMON) -DTCPP_WITH_PASSES -MMD -MP -c $< -o $@

build/repeat: tests/repeat.cpp build/passes/libtcpp.a tcpp.h tcpppass.h
	$(CXX) $(CPPFLAGS) $(CXXFLAGS) $(COMMON) -DTCPP_WITH_PASSES $(LDFLAGS) $< build/passes/libtcpp.a $(LDLIBS) -o $@

build/embed: tests/embed.c libtcpp.h build/plain/libtcpp.a
	$(CC) $(CPPFLAGS) $(CFLAGS) -std=c11 -Wall -Wextra -I. $< build/plain/libtcpp.a $(LDFLAGS) $(LDLIBS) -o $@

check: tcpp build/plain/tcpp build/passes/tcpp build/repeat build/embed
	CC="$(CC)" sh tests/smoke/check.sh
	sh tests/abi/check.sh
	sh tests/passes/check.sh
	sh tests/cpp/check.sh
	sh tests/cxx17/check.sh
	sh tests/libcxx/check.sh
	sh tests/pp/check.sh
	sh tests/link/check.sh
	./build/repeat

# Replace complete production modules, with no host fallbacks for their symbols.
PROBE_SOURCES := $(CORE) tcpplink.cpp
PROBE_OBJECTS := $(PROBE_SOURCES:%.cpp=build/probe/%.o)
HOST_REMAINDER := $(filter-out $(PROBE_SOURCES:%.cpp=build/plain/%.o),$(PLAIN))

build/probe/%.o: %.cpp build/plain/tcpp
	@mkdir -p $(@D)
	build/plain/tcpp -std=c++17 -I include -c $< -o $@

bootstrap-probe: build/plain/tcpp build/passes/tcpp build/embed $(PROBE_OBJECTS)
	$(CXX) $(LDFLAGS) -g -I. tests/bootstrap/memory.cpp build/probe/tcppmem.o -o build/probe/memory
	readelf -sW build/probe/tcppmem.o | grep -E "NOTYPE +GLOBAL +DEFAULT +UND +memset$$"
	build/probe/memory
	$(CC) -std=c11 -I. -c tests/embed.c -o build/probe/embed.o
	$(CXX) $(LDFLAGS) build/probe/embed.o $(PROBE_OBJECTS) $(HOST_REMAINDER) -o build/probe/embed
	build/probe/embed > build/probe/embed-output.o
	$(CXX) $(CXXFLAGS) $(LDFLAGS) build/plain/tcpp.o $(PROBE_OBJECTS) $(HOST_REMAINDER) $(LDLIBS) -o build/probe/tcpp
	set -e; for file in $(PROBE_SOURCES); do \
	    echo "Verifying $$file with hybrid compiler"; \
	    build/probe/tcpp -std=c++17 -I include -c $$file -o build/probe/second.o; \
	    cmp build/probe/$${file%.cpp}.o build/probe/second.o; \
	done
	set -e; for suite in smoke abi cpp cxx17 libcxx pp link; do \
	    CC="$(CC)" TCPP_PLAIN="$(CURDIR)/build/probe/tcpp" sh tests/$$suite/check.sh; \
	done

clean:
	rm -rf build tcpp

.SECONDARY: $(LINUX)
-include $(PLAIN:.o=.d) $(PASSES:.o=.d) $(LINUX:.o=.d)

.PHONY: bootstrap bootstrap-check
bootstrap: build/plain/tcpp
	CC="$(CC)" sh tests/bootstrap/stages.sh $(CORE) tcpplink.cpp tcpp.cpp

bootstrap-check: bootstrap build/passes/tcpp build/embed
	CC="$(CC)" sh tests/bootstrap/compare.sh build/stage2 build/stage3

.PHONY: standalone-check
standalone-check:
	CC="$(CC)" sh tests/bootstrap/standalone.sh $(CORE) tcpplink.cpp tcpp.cpp
