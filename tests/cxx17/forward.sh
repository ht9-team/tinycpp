#!/bin/sh
# Execute each independent program before reporting a batch failure.
set -eu
root=$1
tcpp=$2
failed=0
for sample in pointer-query qualified-types; do
    for compiler in "$tcpp" g++ clang++; do
        set -- -std=c++17
        if test "$compiler" = "$tcpp"; then set -- "$@" -I "$root/libcxx/include"
        else set -- "$@" -pedantic-errors; fi
        status=0
        timeout 15 "$compiler" "$@" "$root/tests/cxx17/$sample.cpp" -o forward || status=$?
        if test "$status" = 0; then timeout 5 ./forward || status=$?; fi
        echo "Type lookup $sample $compiler exit $status"
        if test "$status" != 0; then failed=1; fi
    done
done
for unit in main pricing; do
    src="$root/examples/forward/$unit.cpp"
    "$tcpp" -std=c++17 -c "$src" -o "tiny-$unit.o"
    g++ -std=c++17 -pedantic-errors -fno-exceptions -c "$src" -o "gcc-$unit.o"
    clang++ -std=c++17 -pedantic-errors -fno-exceptions -c "$src" -o "clang-$unit.o"
done
for client in tiny gcc clang; do
    for lib in tiny gcc clang; do
        status=0
        g++ "$client-main.o" "$lib-pricing.o" -o invoice || status=$?
        if test "$status" = 0; then timeout 5 ./invoice || status=$?; fi
        echo "Forward ABI $client $lib exit $status"
        if test "$status" != 0; then failed=1; fi
    done
done
exit "$failed"
