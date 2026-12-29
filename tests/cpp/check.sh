#!/bin/sh
set -eu
root=$PWD
tcpp=${TCPP_PLAIN:-$root/build/plain/tcpp}
tmp=$(mktemp -d)
trap 'rm -rf "$tmp"' EXIT
cd "$tmp"
for module in counter use-counter; do
    source="$root/tests/cpp/$module.cpp"
    "$tcpp" -c "$source" -o "$module.o"
    c++ -std=c++17 -c "$source" -o "host-$module.o"
done
readelf -sW counter.o | grep -q '_ZN7Counter3addEi'
for app in use-counter.o host-use-counter.o; do
    for lib in counter.o host-counter.o; do
        c++ "$app" "$lib" -o counter
        ./counter
    done
done
"$tcpp" counter.o use-counter.o -o direct
./direct
"$tcpp" -run "$root/tests/cpp/literals.cpp"

for body in 'Counter x; x.value = 3;' 'Counter x; x.adjust(1);' \
    'Counter x; const Counter *p=&x; p->add(3);' 'Counter x; x.unknown();' 'int x=0x;' 'int x=0x1g;' 'int x=0x80000000;'; do
    printf '#include "counter.h"\nint main() { %s return 0; }\n' "$body" >error.cpp
    if "$tcpp" -I "$root/tests/cpp" -c error.cpp -o bad.o 2>log; then exit 1; fi
    grep -qF '[ERROR]' log
    test ! -e bad.o
done
echo 'C++ members, access checks, const and mixed host ABI OK'
