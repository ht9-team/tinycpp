#!/bin/sh
set -eu
export LC_ALL=C
compiler=build/plain/tcpp
for generation in 1 2 3; do
    dir=build/stage$generation
    mkdir -p "$dir"
    objects=
    for source in "$@"; do
        object="$dir/${source%.cpp}.o"
        echo "stage$generation compiling $source with $compiler"
        "$compiler" -D__cplusplus=201703 -I include -c "$source" -o "$object"
        objects="$objects $object"
    done
    # No host compiler objects. Only the host linker, startup and libc are used.
    "$CC" -static -Wl,--build-id=none $objects -o "$dir/tcpp"
    "$dir/tcpp" --version
    compiler=$dir/tcpp
done
