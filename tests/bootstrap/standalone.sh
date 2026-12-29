#!/bin/sh
set -eu
export LC_ALL=C
base=$PWD/build/standalone
mkdir -p "$base"
# Compile and link the first independent driver using the checked stage3.
build/stage3/tcpp -I include -D__cplusplus=201703 -DTCPP_FREESTANDING "$@" libc/linux.cpp -o "$base/seed"
"$base/seed" --version
# There is no /bin, toolchain, system header, dynamic loader or libc here.
for file in "$@" *.h; do cp "$file" "$base/"; done
mkdir -p "$base/shared"
cp -R shared/config "$base/shared/"
cp -R include lib libc "$base/"
for gen in 1 2; do
    previous=seed
    if [ "$gen" = 2 ]; then previous=tcpp1; fi
    sudo chroot --userspec="$(id -u):$(id -g)" "$base" "/$previous" -I include -D__cplusplus=201703 -DTCPP_FREESTANDING "$@" libc/linux.cpp -o "tcpp$gen"
    "$base/tcpp$gen" --version
    readelf -lWd "$base/tcpp$gen" > "$base/headers"
    if grep -Eq 'INTERP|NEEDED|RWE' "$base/headers"; then exit 1; fi
    cmp "$base/seed" "$base/tcpp$gen"
done
sha256sum "$base/seed" "$base/tcpp1" "$base/tcpp2"
for suite in smoke abi cpp libcxx pp link; do
    TCPP_PLAIN="$base/tcpp2" sh "tests/$suite/check.sh"
done
"$base/tcpp2" -I include -DTCPP_FREESTANDING libc/linux.cpp -run tests/abi/storage.cpp
"$base/tcpp2" -I include -DTCPP_FREESTANDING libc/linux.cpp -run tests/abi/varargs.cpp >"$base/formatted"
grep -Fx 'numbers 1 2 3 4 5 6 7' "$base/formatted"
