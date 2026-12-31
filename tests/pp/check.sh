#!/bin/sh
set -eu
tcpp=${TCPP_PLAIN:-$PWD/build/plain/tcpp}
root=$PWD/tests/pp
sh "$root/locations.sh" "$tcpp" "$root"
tmp=$(mktemp -d)
trap 'rm -rf "$tmp"' EXIT
cd "$tmp"
cp "$root/../cxx17/utf8.cpp" .
"$tcpp" -std=c++17 -E utf8.cpp -o utf8.ii
"$tcpp" -std=c++17 -c utf8.cpp -o utf8-direct.o
"$tcpp" -std=c++17 -c utf8.ii -o utf8-expanded.o
cmp utf8-direct.o utf8-expanded.o
for compiler in "$tcpp" g++ clang++; do
    if ! "$compiler" -std=c++17 utf8.cpp -o utf8; then nl -ba utf8.cpp; exit 1; fi
    timeout 5 ./utf8
done
for example in 'R"missing(abc)other"' 'R"abcdefghijklmnopq(x)abcdefghijklmnopq"' \
               'R"no space(x)no space"' 'R"bad\(x)bad\"' 'u8"\ud800"' 'u8"\U00110000"' \
               'u8"\u123"' 'u8"\x"' "u8'ab'" "u8''" "u8'中'"; do
    printf 'auto text = %s;\n' "$example" >invalid.cpp
    for compiler in "$tcpp" g++ clang++; do
        status=0
        set -- -std=c++17 -fsyntax-only invalid.cpp
        if test "$compiler" != "$tcpp"; then set -- -pedantic-errors "$@"; fi
        timeout 5 "$compiler" "$@" >out 2>err || status=$?
        # GCC 13 accepts this out-of-range code point even with -pedantic-errors.
        if test "$compiler" = g++ && test "$example" = 'u8"\U00110000"'; then
            echo "G++ out-of-range Unicode status $status"
            test "$status" = 0 && continue
        fi
        test "$status" = 1 || { echo "$compiler invalid literal status $status for $example"; cat err; exit 1; }
    done
done
echo 'C++17 UTF-8 literals, raw spellings, line splicing and diagnostics OK'
for macro in __UINTPTR_TYPE__ __INTPTR_TYPE__ __SIZE_TYPE__ __PTRDIFF_TYPE__; do
    echo "static_assert(sizeof($macro) == sizeof(void *)); int main(){return 0;}" > address.cpp
    "$tcpp" -c address.cpp -o direct.o
    "$tcpp" -E address.cpp -o address.ii
    "$tcpp" -c address.ii -o expanded.o
    cmp direct.o expanded.o
    if "$tcpp" -U"$macro" -fsyntax-only address.cpp 2>err; then exit 1; fi
    grep -qF '[ERROR]' err
    "$tcpp" -U"$macro" -D"$macro=long" -fsyntax-only address.cpp
done
for pair in '3 42' '8 88'; do
    set -- $pair
    "$tcpp" -E "$root/input.cpp" -I "$root/include" -DENABLED -D COUNT="$1" > main.ii
    "$tcpp" -E "$root/input.cpp" -I"$root/include" -D ENABLED -DCOUNT="$1" -o file.ii
    cmp main.ii file.ii
    "$tcpp" -c main.ii -o preprocessed.o
    "$tcpp" -c "$root/input.cpp" -I"$root/include" -DENABLED -DCOUNT="$1" -o direct.o
    cmp direct.o preprocessed.o
    c++ direct.o -o program
    c++ -I"$root/include" -DENABLED -DCOUNT="$1" "$root/input.cpp" -o reference
    for cmd in ./program ./reference; do
        result=0
        "$cmd" || result=$?
        test "$result" -eq "$2"
    done
done
for example in '#include "missing.h"' '#ifdef NO' '#else' '#if 1/0' '#error stop' \
               '#include "bad.h"' '#define F(x,x) x' '#if defined('; do
    printf '%s\n' "$example" >bad.h
    if "$tcpp" -E bad.h -o bad.ii 2>err; then exit 1; fi
    grep -qF '[ERROR]' err
    test ! -e bad.ii
done
echo '#error unexpected' >inner.h
echo '#include "inner.h"' >outer.cpp
if "$tcpp" -c outer.cpp 2>err; then exit 1; fi
grep -qF 'inner.h:1:1:' err
echo 'Preprocessing, includes, defines and conditional branches OK'
cat >stack.cpp <<'EOF_STACK'
#define F(n) ((n)+2)
#pragma push_macro("F")
#pragma push_macro("M")
#undef F
#define F 1
#define M 5
#pragma push_macro("F")
#undef F
#pragma pop_macro("M")
#ifdef M
#error M should be undefined
#endif
#pragma pop_macro("F")
#if F != 1
#error inner F
#endif
#pragma pop_macro("F")
int main() { return F(40) != 42; }
EOF_STACK
"$tcpp" -run stack.cpp
echo '#pragma push_macro("not a name")' > fail.cpp
if "$tcpp" -E fail.cpp 2>err; then exit 1; fi
grep -qF 'invalid macro name' err
cat > joined.cpp <<'EOF_JOIN'
#define NUMBER(x) \
    ((x) + 2)
#if defined(NUMBER) && \
    NUMBER(40) == 42
int ma\
in() {
    // another comment \
    return 1;
    return NUMBER(40) != 42;
}
#else
#error Bad continuation
#endif
EOF_JOIN
"$tcpp" -run joined.cpp
printf 'int ma\\\r\nin() {return 0;}\r\n' >crlf.cpp
"$tcpp" -run crlf.cpp

"$tcpp" -E -I"$root/include" "$root/macros.cpp" -o macros.ii
"$tcpp" -c macros.ii -o expanded.o
"$tcpp" -c -I"$root/include" "$root/macros.cpp" -o macros.o
cmp expanded.o macros.o
"$tcpp" macros.o -o macros
timeout 5 ./macros >actual
for compiler in g++ clang++; do
    "$compiler" -pedantic-errors -std=c++17 -I"$root/include" "$root/macros.cpp" -o reference
    timeout 5 ./reference >expected
    diff -u expected actual
done
for example in '#define F(x) ## x' '#define F(x) x ##' '#define F(x) # z' \
               '#define F(..., x) x' '#define F(. . .) x' \
               '#define F(x,y) x ## y\nF(foo,+)' '#define F(x,...) x\nF(1)' \
               '#define F(x) x\nF(1,2)' '#define F(x) x\nF(1'; do
    printf '%b\n' "$example" >bad.cpp
    for compiler in "$tcpp" g++ clang++; do
        status=0
        set -- -std=c++17 -E bad.cpp
        if test "$compiler" != "$tcpp"; then set -- -pedantic-errors "$@"; fi
        timeout 5 "$compiler" "$@" >out 2>err || status=$?
        if test "$status" -ne 1; then
            echo "unexpected exit $status by $compiler for $example" >&2
            exit 1
        fi
        if test "$compiler" = "$tcpp"; then grep -Fq '[ERROR]' err; fi
    done
done
echo '#define F(x) __VA_ARGS__' >bad.cpp
if "$tcpp" -E bad.cpp 2>err; then exit 1; fi
grep -Fq 'variadic placeholder' err
echo 'Macro prescan, stringification, paste, variadic arguments and includes OK'

for name in availability alternatives; do
    for compiler in "$tcpp" g++ clang++; do
        set -- -std=c++17 -I "$root/include" "$root/$name.cpp" -o exercise
        if test "$compiler" != "$tcpp"; then set -- -pedantic-errors "$@"; fi
        "$compiler" "$@"
        timeout 5 ./exercise
    done
    "$tcpp" -E -I "$root/include" "$root/$name.cpp" -o expanded.ii
    "$tcpp" -run expanded.ii
done
echo '#error probe must not load me' >only-probed.h
cat >probe.cpp <<'EOF_PROBE'
#if !__has_include("only-probed.h") || __has_include(<only-probed.h>)
#error relative lookup
#endif
int main() {return 0;}
EOF_PROBE
"$tcpp" -c -MMD -MF probe.d probe.cpp -o probe.o
grep -Fq 'probe.cpp' probe.d
if grep -Fq 'only-probed.h' probe.d; then exit 1; fi
for condition in '__has_include()' '__has_include("x" "y")' '__has_include(<bad)' \
    '__has_include("x"' '__has_include' '1.0' '0 || 1e-4' '1 && 0x1p1'; do
    printf '#if %s\n#endif\n' "$condition" >bad.cpp
    for compiler in "$tcpp" g++ clang++; do
        if "$compiler" -std=c++17 -E bad.cpp >out 2>err; then
            echo "unexpected acceptance by $compiler for $condition" >&2
            exit 1
        fi
        if test "$compiler" = "$tcpp"; then grep -Fq '[ERROR]' err; fi
    done
done
echo 'C++17 header probes, dependency isolation, alternative tokens and conditional arithmetic OK'

# Command-line headers apply per translation unit, before directive-free files.
mkdir src config
printf '#error lookup must start in the working directory\n' >src/first.h
printf '#define BIAS 2\nint discarded_from_nested_header;\n' >config/detail.h
printf '#include "detail.h"\n#define OFFSET (BASE + BIAS)\nint discarded_declaration;\n' >config/macros.h
printf '#pragma once\n#if OFFSET != 42\n#error missing command line definition\n#endif\nstruct Value {int n;};\n' >first.h
printf 'constexpr int value() {return OFFSET;}\n' >'config/second file.h'
printf 'int other(); int main(){Value v{value()}; return v.n != 42 || other() != 42;}\n' >src/app.cpp
printf 'int other(){return value();}\n' >src/lib.cpp
for compiler in "$tcpp" g++ clang++; do
    "$compiler" -std=c++17 -include first.h -imacros macros.h -I config -DBASE=40 \
        -include first.h -include 'second file.h' src/app.cpp src/lib.cpp -o forced
    timeout 5 ./forced
done
printf '%s\n' '-include first.h -imacros macros.h -I config -DBASE=40 -include first.h -include "second file.h"' >flags.rsp
"$tcpp" @flags.rsp -E src/app.cpp -o forced.ii
if grep -q 'discarded_' forced.ii; then exit 1; fi
"$tcpp" @flags.rsp -c -MMD -o forced.o src/app.cpp
"$tcpp" -c forced.ii -o expanded.o
cmp expanded.o forced.o
grep -Fx 'forced.o: src/app.cpp config/macros.h config/detail.h first.h config/second\ file.h' forced.d
"$tcpp" @flags.rsp -MM -MT forced.o src/app.cpp >scanned.d
cmp scanned.d forced.d
printf '#define READY 42\n' >'@literal.h'
printf 'int main(){return READY != 42;}\n' >src/plain.cpp
"$tcpp" -imacros '@literal.h' -run src/plain.cpp
"$tcpp" -include '@literal.h' -fsyntax-only src/plain.cpp
cp first.h original.h
if "$tcpp" @flags.rsp -c -o first.h src/app.cpp 2>err; then exit 1; fi
cmp first.h original.h
for option in -include -imacros; do
    "$tcpp" -h | grep -F -- "$option FILE"
    if "$tcpp" -E src/app.cpp "$option" 2>err; then exit 1; fi
    grep -Fq '[ERROR]' err
    if "$tcpp" "$option" not-found.h -E src/app.cpp -o first.h 2>err; then exit 1; fi
    grep -Fq 'not-found.h:1:1: cannot open forced header' err
    cmp first.h original.h
done
echo 'Forced headers, macro-only includes, response paths and dependency order OK'
