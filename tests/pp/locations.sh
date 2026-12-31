#!/bin/sh
set -eu
tcpp=$1
root=$2
work=$(mktemp -d)
trap 'rm -rf "$work"' EXIT
cd "$work"
cp -R "$root/locations" project
failed=0
# N4659 specifies a size_t literal and the first line following the
# complete directive. Measure both independently of the shared example.
cat >boundaries.cpp <<'CPP'
constexpr bool correct_type(__SIZE_TYPE__) { return true; }
constexpr bool correct_type(int) { return false; }
constexpr int alignment = correct_type(__STDCPP_DEFAULT_NEW_ALIGNMENT__) ? 0 : 1;
#line 800 \
    "expanded.hpp"
constexpr int offset = __LINE__ - 800;
static_assert((offset == 0 || offset == 1) && __LINE__ == 801 + offset);
static_assert( \
    __LINE__ == 803 + offset);
int main(){return alignment + 2 * offset;}
CPP
for compiler in "$tcpp" g++ clang++; do
    set -- -std=c++17
    if test "$compiler" != "$tcpp"; then set -- "$@" -pedantic-errors; fi
    status=0
    timeout 10 "$compiler" "$@" project/main.cpp -o sample && timeout 5 ./sample || status=$?
    echo "Source locations $compiler exit $status"
    if test "$status" != 0; then
        "$compiler" "$@" -E project/main.cpp | head -100
        failed=1
    fi
    timeout 10 "$compiler" "$@" boundaries.cpp -o boundaries
    status=0
    timeout 5 ./boundaries || status=$?
    echo "Source location differences $compiler exit $status (1=int alignment, 2=continued directive +1)"
    case "$compiler:$status" in
        *:0|g++:1|clang++:2) ;;
        *) failed=1 ;;
    esac
done
"$tcpp" -std=c++17 -E project/main.cpp -o generated.ii
timeout 10 "$tcpp" -std=c++17 -run generated.ii || failed=1
"$tcpp" -MM -MT sample.o project/main.cpp >deps
grep -Fx 'sample.o: project/main.cpp project/detail.h project/relative.h' deps
# Use real files with both LF and CRLF, nested includes and no directives.
printf 'static_assert(__LINE__ == 1);\r\nstatic_assert(__STDC_HOSTED__ == 0);\r\n' >plain.cpp
printf 'const char *file = __FILE__;\r\nint main(){return file[0] != 112;}\r\n' >>plain.cpp
timeout 10 "$tcpp" -run plain.cpp
printf '#line 009 "split.h"\r\nstatic_assert(\\\r\n  __LINE__ == 10);\r\n#line 2147483647\r\nstatic_assert(__LINE__ == 2147483647);\r\n' >crlf.cpp
"$tcpp" -fsyntax-only crlf.cpp
printf '#define HERE __LINE__\n#line 123\nint here = HERE;\n' >forced.h
printf 'static_assert(__LINE__ == 1);\nint main(){return here != 123 || HERE != 2;}\n' >forced.cpp
timeout 10 "$tcpp" -include forced.h -run forced.cpp
printf '#define LOCATION __LINE__\n#line 95 "discarded.hpp"\n' >macros.h
printf 'static_assert(LOCATION == 1);\nint main(){return LOCATION != 2;}\n' >forced.cpp
timeout 10 "$tcpp" -imacros macros.h -run forced.cpp
# Check fixed spelling, including the escape sequences on -E output.
printf '__FILE__\n' >'a"b\c.cpp'
"$tcpp" -E 'a"b\c.cpp' >out
grep -F '"a\"b\\c.cpp"' out
printf '__DATE__ __TIME__\n' >stamp.cpp
"$tcpp" -E stamp.cpp >out
grep -E '^"(Jan|Feb|Mar|Apr|May|Jun|Jul|Aug|Sep|Oct|Nov|Dec) [ 0-3][0-9] [0-9]{4}" "[0-2][0-9]:[0-5][0-9]:[0-6][0-9]" *$' out
if grep -Fq '1970"' out; then exit 1; fi

expect_position() {
    status=0
    timeout 10 "$tcpp" -std=c++17 -c "$1" -o bad.o >out 2>err || status=$?
    if test "$status" != 1 || test -e bad.o || ! grep -F "[ERROR] $2:" err; then
        echo "Expected diagnostic at $2, exit $status" >&2
        cat err >&2
        failed=1
    fi
}
printf '#define V 42\n\n// comment\n#if 0\nbad\n#endif\nint f(){return V   }\n' >bad.cpp
expect_position bad.cpp 'bad.cpp:7:20'
printf '#line 71 "virtual.cpp"\n\nint f(){return 1\n    }\n' >bad.cpp
expect_position bad.cpp 'virtual.cpp:73:5'
printf '#define CLOSE }\nint f(){return 1\n    CLOSE\n' >bad.cpp
expect_position bad.cpp 'bad.cpp:3:5'
printf '#define ID(x) x\nint f(){return 1\n ID(\n      })\n' >bad.cpp
expect_position bad.cpp 'bad.cpp:4:7'
printf '#line 120 "split.cpp"\r\nint f(){return \\\r\n 42 \\\r\n   }\r\n' >bad.cpp
expect_position bad.cpp 'split.cpp:122:4'
printf '#line 51 "test.lex"\n"missing\n' >bad.cpp
expect_position bad.cpp 'test.lex:51:1'
printf '#line 66 "test.comment"\n\\\n   /*' >bad.cpp
expect_position bad.cpp 'test.comment:67:4'
printf '#line 74 "test.pp"\n#error rejected\n' >bad.cpp
expect_position bad.cpp 'test.pp:74:1'
printf '#define TYPE int\nTYPE n' >bad.cpp
expect_position bad.cpp 'bad.cpp:2:7'
printf '#line 42 "end.hpp"\nint f(){\n' >bad.cpp
expect_position bad.cpp 'end.hpp:43:1'
printf '#line 99 "parent.hpp"\n#include "detail.h"\n' >project/main.cpp
printf '#pragma once\n#include "relative.h"\n' >project/detail.h
printf '\nint f(){return 1\n  }\n' >project/relative.h
expect_position project/main.cpp 'project/relative.h:3:3'
printf '#line 80 "original.schema"\nint f(){return 1\n   }\n' >project/relative.h
expect_position project/main.cpp 'original.schema:81:4'
printf '#line 222 "inner.hpp"\nint h();\n' >project/relative.h
printf 'int f(){return 1\n   }\n' >>project/main.cpp
expect_position project/main.cpp 'parent.hpp:101:4'
printf '#line 33 "foo\\nbar.cpp"\n#error control\n' >bad.cpp
expect_position bad.cpp 'foo?bar.cpp:33:1'
test "$(wc -l <err)" = 1
for directive in '0' '2147483648' '99999999999999999999999999' '0x2' '4u' '-1' '2 + 3' \
                 '1.5' '3 "a" "b"' '3 "name"_x' '4 L"wide"' '42 "bad\0name"' '' ; do
    printf '#line %s\nint n;\n' "$directive" >bad.cpp
    if "$tcpp" -E bad.cpp -o bad.ii 2>err || test -e bad.ii || ! grep -qF '[ERROR]' err; then
        echo "Unexpected #line handling for $directive" >&2
        failed=1
    fi
done
test "$failed" = 0
echo 'C++17 predefined macros, line controls, header identity and source coordinates OK'
