#!/bin/sh
set -eu
tcpp=${TCPP_PLAIN:-$PWD/build/plain/tcpp}
root=$PWD/tests/pp
tmp=$(mktemp -d)
trap 'rm -rf "$tmp"' EXIT
cd "$tmp"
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
