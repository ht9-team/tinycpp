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
