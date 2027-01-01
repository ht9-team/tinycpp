#!/bin/sh
set -eu
bin=$1
root=$2
src="$root/tests/libcxx/streams.cpp"

printf '7' >streams-final.in
{
    printf '\t+0042 -9223372036854775808 4294967295 \r\n # 你好\n'
    printf 'A B|a%08193dz\n' 0
    printf '2147483648 -2147483649 9223372036854775808 -9223372036854775809 '
    printf '4294967296000000000000000x-7\n末行'
} >streams.in
{
    printf '42 -9223372036854775808 4294967295 # 你好 10\n'
    printf 'A\000B\na%08193dz\n末行' 0
} >streams.out
printf 'retry x -7\n' >streams.err

for compiler in g++ clang++ minimal full; do
    set -- -std=c++17
    if test "$compiler" = minimal || test "$compiler" = full; then
        set -- "$@" -I "$root/include" -I "$root/libcxx/include"
        if test "$compiler" = full; then set -- "$@" -DTCPP_FREESTANDING "$root/libc/linux.cpp"; fi
        timeout 20 "$bin" "$@" "$src" -o streams
        readelf -lWd streams >stream-elf
        if grep -Eq 'INTERP|NEEDED|RWE' stream-elf; then exit 1; fi
    else
        timeout 20 "$compiler" "$@" -pedantic-errors "$src" -o streams
    fi
    for sample in streams streams-final; do
        status=0
        timeout 10 ./streams <"$sample.in" >streams.stdout 2>streams.stderr || status=$?
        echo "Streams [$sample] $compiler exit $status"
        test "$status" = 0
        if test "$sample" = streams; then
            cmp streams.out streams.stdout
            cmp streams.err streams.stderr
        else
            test ! -s streams.stdout
            test ! -s streams.stderr
        fi
    done
done

# Read a token on each side of a translation-unit boundary. The first read
# can fill the entire input buffer, so the second must see that same buffer.
cat >stream-reader.cpp <<'CPP'
#include <iostream>
std::istream &first(int &value) { return std::cin >> value; }
CPP
cat >stream-main.cpp <<'CPP'
#include <iostream>
using namespace std;
istream &first(int &);
int main() {
    int a, b;
    if (&first(a) != &cin || !(cin >> b)) return 1;
    cout << "sum " << a+b << endl;
    return cout.bad() ? 2 : 0;
}
CPP
"$bin" -std=c++17 -I "$root/include" -I "$root/libcxx/include" stream-reader.cpp stream-main.cpp -o stream-cross
printf '20 22' | timeout 5 ./stream-cross >stream-sum
printf 'sum 42\n' >stream-expected
cmp stream-sum stream-expected
status=0
printf '20 22' | timeout 5 ./stream-cross >/dev/full || status=$?
test "$status" = 2
echo 'Shared input buffer, chained stream output and write failure OK'
