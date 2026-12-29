CXX ?= c++
CXXFLAGS ?= -O2 -g
WITH_PASSES ?= 0
COMMON := -std=c++17 -Wall -Wextra -Wpedantic -fno-exceptions -fno-rtti -I.
CORE := libtcpp.cpp tcppmem.cpp tcpptype.cpp tcppmangle.cpp tcpplex.cpp tcpppp.cpp tcppparse.cpp x86_64-gen.cpp tcppelf.cpp
PLAIN := $(CORE:%.cpp=build/plain/%.o)
PASSES := $(CORE:%.cpp=build/passes/%.o) build/passes/passes/stats.o
LINUX := build/plain/tcpp.o build/passes/tcpp.o

ifeq ($(WITH_PASSES),1)
SELECTED := build/passes
else ifeq ($(WITH_PASSES),0)
SELECTED := build/plain
else
$(error WITH_PASSES must be 0 or 1)
endif

.PHONY: all core tcpp check clean
all: tcpp
core: $(SELECTED)/libtcpp.a

# Always select the requested variant, even when switching back without clean.
tcpp: $(SELECTED)/tcpp
	cp $< $@

build/plain/libtcpp.a: $(PLAIN)
	$(AR) rcs $@ $^

build/passes/libtcpp.a: $(PASSES)
	$(AR) rcs $@ $^

build/%/tcpp: build/%/tcpp.o build/%/libtcpp.a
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
	sh tests/pp/check.sh
	./build/repeat

clean:
	rm -rf build tcpp

.SECONDARY: $(LINUX)
-include $(PLAIN:.o=.d) $(PASSES:.o=.d) $(LINUX:.o=.d)
