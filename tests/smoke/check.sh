#!/bin/sh
set -eu
export LC_ALL=C
root=$PWD
plain=${TCPP_PLAIN:-$root/build/plain/tcpp}
passes=$root/build/passes/tcpp
tmp=$(mktemp -d)
trap 'rm -rf "$tmp"' EXIT
cd "$tmp"

reject() {
    if "$@" >out 2>err; then
        echo "unexpected success: $*" >&2
        exit 1
    fi
    grep -qF '[ERROR]' err
}

run_object() {
    "$CC" "$1" -o prog
    result=0
    ./prog || result=$?
    test "$result" -eq "$2"
}

cp "$root/tests/smoke/main.cpp" main.cpp
"$plain" --version | grep -Ex 'TinyCPP [0-9]+\.[0-9]+\.[0-9]+'
test "$("$plain" --version)" = "$("$plain" --verison)"
"$plain" -h | grep -qF -- '-fpass=stats'
"$plain" -c main.cpp -d -color 2>log
grep -qF '[DEBUG] target=x86_64' log
grep -qF '[INFO]' log
if grep -Ev '^[0-9]{4}-[0-9]{2}-[0-9]{2} [0-9]{2}:[0-9]{2}:[0-9]{2} ' log ||
   grep -q "$(printf '\033')" log; then exit 1; fi
readelf -h a.o | grep -Eq 'Type: +REL'
readelf -h a.o | grep -q 'Advanced Micro Devices X86-64'
readelf -SW a.o | grep -qF '.note.GNU-stack'
readelf -sW a.o | grep -Eq '6 FUNC +GLOBAL +DEFAULT +1 main$'
run_object a.o 42
"$root/build/embed" >embed.o
cmp a.o embed.o
"$passes" -c main.cpp -o off.o 2>off.log
if grep -qF '[STATS]' off.log; then exit 1; fi
"$passes" -c main.cpp -fpass=stats -o stats.o 2>stats.log
grep -qF 'functions=1 text_bytes=6' stats.log
cmp a.o off.o
cmp a.o stats.o
reject "$plain" -c main.cpp -fpass=stats
reject "$passes" -c main.cpp -fpass=unknown
reject "$plain" -c main.cpp -o main.cpp
cmp main.cpp "$root/tests/smoke/main.cpp"
reject "$plain" -c missing.cpp
reject "$plain" -c main.cpp -o missing/out.o

for pair in '0 0' '123 123' '-1 255' '2147483647 255' '256 0'; do
    set -- $pair
    printf '/* comment */ int main() { // test\r\nreturn %s; }' "$1" >other.cpp
    "$plain" -c other.cpp -o other.o
    run_object other.o "$2"
done
printf 'int main() {\n  return 42\n}\n' >bad.cpp
reject "$plain" -c bad.cpp -o a.o
grep -qF "bad.cpp:3:1: expected ';'" err
cmp a.o stats.o
printf '' >empty.cpp
"$plain" -c empty.cpp -o empty.o
readelf -h empty.o | grep -q 'REL'
reject "$plain" empty.o -o empty
for body in 'int main(){return 018;}'  'int main(){return 18446744073709551616ULL;}' \
            'int main(){return 0;} extra' '/* bad' 'int main(){return 1+;}'; do
    printf '%s' "$body" >bad.cpp
    reject "$plain" -c bad.cpp -o bad.o
    test ! -e bad.o
done
printf 'int main(){return 0;}\000ignored' >bad.cpp
reject "$plain" -c bad.cpp
echo "ELF, diagnostics, execution and pass isolation OK"
echo '{"diagnostics":{"debug":true,"color":false},"theme":"midnight","schemaVersion":1}' >settings.json
"$plain" --config settings.json -c main.cpp -o configured.o 2>cfg.log
grep -qF '[DEBUG]' cfg.log
cmp configured.o stats.o
echo '{"schemaVersion":2}' >future.json
reject "$plain" --config future.json -c main.cpp
