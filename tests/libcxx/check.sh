#!/bin/sh
set -eu
root=$PWD
bin=${TCPP_PLAIN:-$root/build/plain/tcpp}
tmp=$(mktemp -d)
trap 'rm -rf "$tmp"' EXIT
cd "$tmp"
for example in lifetime array main; do
    src="$root/tests/libcxx/$example.cpp"
    if ! "$bin" -I "$root/include" -I "$root/libcxx/include" -c "$src" -o demo.o; then
        "$bin" -I "$root/include" -I "$root/libcxx/include" -E "$src" | nl -ba
        exit 1
    fi
    cc demo.o -o demo
    timeout 10 ./demo >host
    "$bin" -I "$root/include" -I "$root/libcxx/include" -DTCPP_FREESTANDING "$root/libc/linux.cpp" -run "$src" >native
    cmp host native
done
grep -Fx TinyCPP native
echo 'Dynamic array lifetime, vector<string>, copy, move and allocation failure OK'
for type in 'std::pair<int, std::string>' 'std::array<std::string, 2>'; do
    printf '#include <string>\n#include <utility>\n#include <array>\nint main(){ %s x; }\n' "$type" >bad.cpp
    if "$bin" -I "$root/include" -I "$root/libcxx/include" -c bad.cpp -o bad.o 2>err; then exit 1; fi
    grep -Fq 'unsupported nested constructor' err
    test ! -e bad.o
done
src="$root/tests/libcxx/algorithm.cpp"
for compiler in g++ clang++; do
    "$compiler" -std=c++17 -pedantic-errors "$src" -o reference
    timeout 5 ./reference
done
"$bin" -I "$root/libcxx/include" "$src" -o algorithms
timeout 5 ./algorithms
echo 'Minimal algorithm, numeric and utility headers match standard library cases OK'
src="$root/tests/libcxx/ranges.cpp"
for compiler in g++ clang++; do
    "$compiler" -std=c++17 -pedantic-errors "$src" -o reference
    timeout 5 ./reference
done
"$bin" -I "$root/include" -I "$root/libcxx/include" -DTCPP_FREESTANDING "$root/libc/linux.cpp" "$src" -o ranges
timeout 5 ./ranges
echo 'Array, vector<int>, string ranges, aliasing across growth and algorithm interop OK'
src="$root/tests/libcxx/traits.cpp"
for compiler in g++ clang++; do
    "$compiler" -std=c++17 -pedantic-errors "$src" -o reference
    timeout 5 ./reference
done
"$bin" -I "$root/libcxx/include" "$src" -o traits
timeout 5 ./traits
echo 'Type identity, class and triviality traits and make_pair OK'
