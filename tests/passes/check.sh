#!/bin/sh
set -eu
root=$PWD
plain=$root/build/plain/tcpp
bin=$root/build/passes/tcpp
tmp=$(mktemp -d)
trap 'rm -rf "$tmp"' EXIT
cd "$tmp"
src=$root/tests/abi/library.cpp
reject() {
    if "$@" -c "$src" -o invalid.o 2>error; then exit 1; fi
    grep -Fq '[ERROR]' error
    test ! -e invalid.o
}
reject "$plain" -fpass=layout -fseed=1
reject "$bin" -fpass=layout
reject "$bin" -fseed=1
reject "$bin" -fpass=stats -fpass=layout -fseed=1
for seed in '' -1 2147483648 1a; do reject "$bin" -fpass=layout -fseed="$seed"; done
/usr/bin/time -f 'plain elapsed=%e peak-KiB=%M' "$plain" -c "$src" -o plain.o
"$bin" -c "$src" -o off.o
cmp plain.o off.o
"$plain" -c "$root/tests/abi/caller.cpp" -o caller.o
for seed in 0 1 2 2147483647; do
    /usr/bin/time -f 'layout elapsed=%e peak-KiB=%M' "$bin" -fpass=layout -fseed="$seed" -c "$src" -o "$seed.o" 2>report
    cat report
    grep -Fq "[LAYOUT] seed=$seed " report
    "$bin" -fseed="$seed" -fpass=layout -c "$src" -o repeat.o
    cmp "$seed.o" repeat.o
    "$plain" caller.o "$seed.o" -o linked
    ./linked
    c++ caller.o "$seed.o" -o host
    ./host
    "$bin" -fpass=layout -fseed="$seed" -run "$root/tests/cpp/callback.cpp"
    "$bin" -fpass=layout -fseed="$seed" -run "$root/tests/cpp/lifetime.cpp"
    "$bin" -fpass=layout -fseed="$seed" "$src" -run "$root/tests/abi/caller.cpp"
    readelf -sW "$seed.o" | awk '$4=="FUNC" {print $8,$3}' | sort >symbols
    readelf -sW plain.o | awk '$4=="FUNC" {print $8,$3}' | sort >original
    cmp original symbols
    stat -c '%n %s bytes' "$seed.o"
done
cmp plain.o 0.o
if cmp -s plain.o 1.o; then exit 1; fi
"$bin" -fpass=layout -fseed=1 -c "$root/tests/abi/caller.cpp" -o single.o
cmp caller.o single.o
echo 'Reproducible layout, symbol sizes, host linking, callbacks and lifetime OK'
