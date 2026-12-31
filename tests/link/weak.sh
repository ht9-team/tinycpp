#!/bin/sh
set -eu
root=$1
tcpp=$2
src=$root/examples/hooks
"$tcpp" -std=c++17 -E "$src/defaults.cpp" >weak-source.cpp
grep -Fx '#pragma weak adjust' weak-source.cpp
grep -Fx '#pragma weak bonus' weak-source.cpp
"$tcpp" -c weak-source.cpp -o fallback.o
readelf -sW fallback.o >weak-symbols
grep -E 'WEAK +DEFAULT +[0-9]+ adjust$' weak-symbols
grep -E 'WEAK +DEFAULT +UND bonus$' weak-symbols
"$tcpp" -c "$src/override.cpp" -o override.o
"$tcpp" -DCUSTOM_HOOKS -c "$src/main.cpp" -o custom.o
"$tcpp" -c "$src/main.cpp" -o basic.o
for linker in "$tcpp" g++; do
    set --
    if test "$linker" = g++; then set -- -no-pie; fi
    "$linker" "$@" basic.o fallback.o -o basic
    timeout 5 ./basic
    "$linker" "$@" custom.o fallback.o override.o -o custom
    timeout 5 ./custom
    "$linker" "$@" custom.o override.o fallback.o -o custom
    timeout 5 ./custom
done
ar rcs liboverride.a override.o
# An optional reference alone must not extract a member from the archive.
"$tcpp" basic.o fallback.o liboverride.a -o optional
timeout 5 ./optional
cat >weak-data.cpp <<'EOF_WEAK'
#if 0
#pragma weak keep
#endif
int keep = 1;
#pragma weak cost
int cost = 7;
int total() { return keep + cost; }
EOF_WEAK
echo 'int total(); int cost=41; int main(){return total()!=42;}' >strong-data.cpp
"$tcpp" -c weak-data.cpp -o weak-data.o
readelf -sW weak-data.o >weak-symbols
grep -E 'GLOBAL +DEFAULT +[0-9]+ keep$' weak-symbols
grep -E 'WEAK +DEFAULT +[0-9]+ cost$' weak-symbols
"$tcpp" weak-data.o strong-data.cpp -o strong-data
timeout 5 ./strong-data
echo 'Weak hooks, optional archive references, strong data and -E round trip OK'
