#!/bin/sh
set -eu
export LC_ALL=C
root=$PWD
tcpp=${TCPP_PLAIN:-$root/build/plain/tcpp}
tmp=$(mktemp -d)
trap 'rm -rf "$tmp"' EXIT
cd "$tmp"
reject() {
    if "$tcpp" "$@" >out 2>err; then
        echo "unexpected success: $*" >&2
        exit 1
    fi
    grep -F '[ERROR]' err
}
check_image() {
    readelf -h "$1" | grep -qE 'Type: +EXEC'
    readelf -lW "$1" >phdr
    readelf -dW "$1" >>phdr
    grep -q 'GNU_STACK.*RW ' phdr
    if grep -Eq 'INTERP|NEEDED|RWE' phdr; then exit 1; fi
}
PATH=/nonexistent "$tcpp" "$root/tests/smoke/main.cpp"
check_image a.out
result=0
./a.out || result=$?
test "$result" -eq 42
src=$root/examples/totals
PATH=/nonexistent "$tcpp" -static "$src/main.cpp" "$src/totals.cpp" -o totals
check_image totals
printf 'Total: 42\nDone\n' >expected
timeout 5 ./totals >actual
cmp expected actual
"$tcpp" -c "$src/main.cpp" -o main.o
"$tcpp" -c "$src/totals.cpp" -o totals.o
"$tcpp" main.o totals.o -o objects
cmp totals objects
"$tcpp" main.o "$src/totals.cpp" -o mixed
cmp totals mixed
"$tcpp" "$root/tests/abi/record.cpp" "$root/tests/abi/record-main.cpp" -o records
timeout 5 ./records
"$tcpp" "$root/tests/abi/caller.cpp" "$root/tests/abi/library.cpp" -o calls
timeout 5 ./calls

cat >args.c <<'EOF_C'
int zero[16];
int main(int argc, char **argv) {
    if (zero[7] || argc != 3 || argv[1][0] != 'Z' || argv[2][0] != 'X') return 3;
    zero[7] = 9;
    return zero[7] != 9;
}
EOF_C
cc -fno-stack-protector -fno-asynchronous-unwind-tables -c args.c -o args.o
readelf -SWsr args.o
"$tcpp" args.o -o args
./args Zebra X
cat >start.S <<'EOF_S'
.globl _start
_start:
    mov $60,%eax
    xor %edi,%edi
    syscall
EOF_S
cc -c start.S -o start.o
"$tcpp" -nostdlib start.o -o bare
check_image bare
./bare
reject -nostdlib main.o totals.o -o bare
./bare
reject main.o -o totals
grep -qF 'undefined symbol' err
cmp totals objects
reject main.o main.o -o totals
grep -qF 'duplicate global' err
reject totals.o -o totals
grep -qF 'entry point' err
reject main.o totals.o -o totals.o
"$tcpp" main.o totals.o -o once-more
cmp totals once-more
printf 'invalid' >bad.o
reject bad.o
head -c 128 main.o >truncated.o
reject truncated.o
reject -c main.o totals.o
reject -static -E "$src/main.cpp"
echo 'Standalone static ELF, argv, BSS, runtime, linkage errors and output preservation OK'

cat >argv.cpp <<'EOF_CPP'
extern "C" int puts(const char *);
int main(int argc, char *argv[]) {
    if (argc != 4 || argv[argc] != nullptr) return 1;
    puts(argv[0]);
    puts(argv[1]);
    puts(argv[2]);
    puts(argv[3]);
    return 27;
}
EOF_CPP
mkdir run
cd run
printf '../argv.cpp\nhello world\n-d\n--version\n' >expected
result=0
PATH=/nonexistent "$tcpp" -run ../argv.cpp 'hello world' -d --version >actual || result=$?
test "$result" -eq 27
cmp expected actual
test ! -e a.out
"$tcpp" "$src/totals.cpp" -run "$src/main.cpp" >actual
cmp ../expected actual
reject -o bad -run ../argv.cpp
reject -run
reject -E -run ../argv.cpp
printf 'int main(int x){return x;}\n' >invalid.cpp
reject -run invalid.cpp
echo 'Trusted child execution, argument forwarding and exit status OK'
