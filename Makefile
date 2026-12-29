CXX ?= c++
CXXFLAGS ?= -O2 -g
WITH_PASSES ?= 0
COMMON := -std=c++17 -Wall -Wextra -Wpedantic -fno-exceptions -fno-rtti -I.
CORE := libtcpp.cpp tcppmem.cpp tcpptype.cpp tcppmangle.cpp tcpplex.cpp tcpppp.cpp tcppparse.cpp x86_64-gen.cpp tcppelf.cpp
PLAIN := $(CORE:%.cpp=build/plain/%.o)
PASSES := $(CORE:%.cpp=build/passes/%.o) build/passes/passes/stats.o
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
	sh tests/pp/check.sh
	sh tests/link/check.sh
	./build/repeat

# Link a real TinyCPP-built module into the compiler. This is a partial
# bootstrap check, not a replacement for the future whole-compiler stages.
bootstrap-probe: build/plain/tcpp build/passes/tcpp build/embed
	mkdir -p build/probe
	build/plain/tcpp -c tcpptype.cpp -o build/probe/tcpptype.o
	build/plain/tcpp -I include -c tcpplex.cpp -o build/probe/tcpplex.o
	$(CXX) $(CXXFLAGS) $(LDFLAGS) build/plain/tcpp.o build/plain/tcpplink.o build/probe/tcpptype.o build/probe/tcpplex.o $(filter-out build/plain/tcpptype.o build/plain/tcpplex.o,$(PLAIN)) $(LDLIBS) -o build/probe/tcpp
	build/probe/tcpp -c tcpptype.cpp -o build/probe/second.o
	cmp build/probe/tcpptype.o build/probe/second.o
	build/probe/tcpp -I include -c tcpplex.cpp -o build/probe/second-lex.o
	cmp build/probe/tcpplex.o build/probe/second-lex.o
	CC="$(CC)" TCPP_PLAIN="$(CURDIR)/build/probe/tcpp" sh tests/smoke/check.sh
	TCPP_PLAIN="$(CURDIR)/build/probe/tcpp" sh tests/abi/check.sh
	TCPP_PLAIN="$(CURDIR)/build/probe/tcpp" sh tests/pp/check.sh
	TCPP_PLAIN="$(CURDIR)/build/probe/tcpp" sh tests/link/check.sh

clean:
	rm -rf build tcpp

.SECONDARY: $(LINUX)
-include $(PLAIN:.o=.d) $(PASSES:.o=.d) $(LINUX:.o=.d)
