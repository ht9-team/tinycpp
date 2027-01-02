#!/bin/sh
set -eu
root=$PWD
tcpp=${TCPP_PLAIN:-$root/build/plain/tcpp}
tmp=$(mktemp -d)
trap 'rm -rf "$tmp"' EXIT
cd "$tmp"
for name in caller library flow; do
    src="$root/tests/abi/$name.cpp"
    "$tcpp" -c "$src" -o "$name.o"
    "$root/build/passes/tcpp" -fpass=stats -c "$src" -o stats.o 2>stats.log
    cmp "$name.o" stats.o
    c++ -std=c++17 -c "$src" -o "host-$name.o"
done
grep -q 'functions=2 ' stats.log
readelf -rW caller.o | grep -q 'R_X86_64_PLT32.*weighted'
readelf -rW caller.o | grep -q 'R_X86_64_PC32.*counter'
readelf -SW library.o | grep -q '.rela.text'
for caller in caller.o host-caller.o; do
    for library in library.o host-library.o; do
        c++ "$caller" "$library" -o exercise
        timeout 5 ./exercise
    done
done
for file in flow.o host-flow.o; do
    c++ "$file" -o exercise
    timeout 5 ./exercise
done

# Exercise growth of both code and symbol sections beyond M0 limits.
{
    i=0
    while [ "$i" -lt 100 ]; do
        echo "int helper$i(int x){return x+$i;}"
        i=$((i+1))
    done
    echo 'int main(){return helper99(1) != 100;}'
} >large.cpp
"$tcpp" -c large.cpp
c++ a.o -o large
./large

for input in 'int main(){break;}' 'int main(){continue;}' \
    'int main(){1=2;}' 'int main(){int x;int x;}' 'int main(){return missing;}' \
    'int main(){if(1){int x=3;}return x;}' 'int f(int); int main(){return f();}' \
    'int main(){for(int i=0;i<3;++i){} return i;}' 'int x;int x;' \
    'int main(){return (2 + );}' 'int f(int x){return x;} long f(int x){return 1;}'; do
    echo "$input" >invalid.cpp
    if "$tcpp" -c invalid.cpp -o invalid.o 2>log; then exit 1; fi
    grep -qF '[ERROR]' log
    test ! -e invalid.o
done
echo 'System V ABI, mixed C++ objects, scopes and control flow OK'

for name in record record-main; do
    src="$root/tests/abi/$name.cpp"
    "$tcpp" -c "$src" -o "$name.o"
    c++ -std=c++17 -c "$src" -o "host-$name.o"
done
for main in record-main.o host-record-main.o; do
    for lib in record.o host-record.o; do
        c++ "$main" "$lib" -o exercise
        timeout 5 ./exercise
    done
done
for input in 'int main(){int a[0];}' 'int main(){int *p=42;}' \
    'int main(){int x;return *x;}' 'struct S { int x; int x; };' \
    'struct S { S s; };' 'struct S{int x;}; int main(){ S s; return s.y; }' \
    'int main(){int x[2];x=0;}' 'int main(){int *p; char *q; p=q;}' \
    'int main(){int x; return x[1];}'; do
    echo "$input" >invalid.cpp
    if "$tcpp" -c invalid.cpp -o invalid.o 2>log; then exit 1; fi
    grep -qF '[ERROR]' log
    test ! -e invalid.o
done
echo 'Record layout, pointer arithmetic, byte and stack parameters OK'

for name in totals main; do
    src="$root/examples/totals/$name.cpp"
    "$tcpp" -c "$src" -o "$name.o"
    c++ -std=c++17 -c "$src" -o "host-$name.o"
done
readelf -SW main.o | grep -F '.rodata'
readelf -sW main.o | grep -E 'OBJECT +LOCAL.*[.]Lstring'
printf 'Total: 42\nDone\n' >expected
for main in main.o host-main.o; do
    for lib in totals.o host-totals.o; do
        c++ "$main" "$lib" -o totals
        timeout 5 ./totals >actual
        cmp expected actual
    done
done
for input in 'int values[2]={1,2,3};' 'int main(){const int a=3; a=1;}' \
    'char s[2]="xx";' 'int main(){const char *p="abc"; p[0]=0;}' \
    'int main(){int a={1,2};}' 'int x=1/0;' 'int main(){char c=5;return c+"ab";}'; do
    echo "$input" >invalid.cpp
    if "$tcpp" -c invalid.cpp -o invalid.o 2>log; then exit 1; fi
    grep -qF '[ERROR]' log
    test ! -e invalid.o
done
echo 'Global/local aggregate initialization, immutable strings and real stdout OK'

cat >types.cpp <<'EOF_CPP'
enum Number { First = -3, Second, Limit = 1 + Second * 4, End };
typedef int Index;
using IndexPtr = Index *;
bool check(bool a, bool b) { return a && !b; }
int main() {
    Index x = End;
    IndexPtr p = &x;
    bool b = -256;
    if (*p != -6 || !check(b, 0) || !check(256, false)) return 1;
    if (sizeof(bool) != 1 || sizeof(IndexPtr) != 8) return 2;
    return 0;
}
EOF_CPP
"$tcpp" -c types.cpp -o types.o
c++ types.o -o test-types
./test-types
c++ types.cpp -o host-types
./host-types
for input in 'enum A { X, X };' 'enum A { X = 18446744073709551615ULL, Y };' \
    'using Bad = missing;' 'int main(){bool b = true; b++;}'; do
    echo "$input" >invalid.cpp
    if "$tcpp" -c invalid.cpp -o invalid.o 2>log; then exit 1; fi
    grep -qF '[ERROR]' log
done
echo 'Type aliases, enumerators and bool conversion OK'

"$tcpp" -c "$root/tests/abi/wide.cpp" -o wide.o
readelf -sW wide.o | grep -E 'FUNC +LOCAL.*update'
c++ wide.o -o wide
./wide
c++ "$root/tests/abi/wide.cpp" -o wide-host
./wide-host
for input in 'void f(){return 1;}' 'int f(int x=1,int y){return y;}' \
    'struct S{int x;}; int f(const S *p){p->x=1;return 0;}' \
    'struct S{int x;}; struct T{int x;}; int main(){S s; T t; s=t;}'; do
    echo "$input" >invalid.cpp
    if "$tcpp" -c invalid.cpp -o invalid.o 2>log; then exit 1; fi
    grep -qF '[ERROR]' log
done
echo 'Wide arithmetic, default arguments, internal linkage and record copies OK'

"$tcpp" -I "$root/include" -c "$root/tests/abi/storage.cpp" -o storage.o
c++ storage.o -o storage
./storage
c++ "$root/tests/abi/storage.cpp" -o host-storage
./host-storage
for input in 'void bad(void x);' 'int main(){void x;}' \
    'int main(){const char *p="x";void *q=p;}' \
    'struct A{int x;}; int main(){A a; return (int)a;}'; do
    echo "$input" >invalid.cpp
    if "$tcpp" -c invalid.cpp -o invalid.o 2>log; then exit 1; fi
    grep -qF '[ERROR]' log
done
echo 'Unsigned integers, pointer casts and host libc calls OK'

src="$root/tests/abi/aligned-alloc.cpp"
timeout 15 "$tcpp" -std=c++17 -I "$root/include" -I "$root/libcxx/include" \
    -DTCPP_CHECK_ALLOCATOR -run "$src"
timeout 15 "$tcpp" -std=c++17 -I "$root/include" -I "$root/libcxx/include" \
    -DTCPP_CHECK_ALLOCATOR -DTCPP_FREESTANDING "$root/libc/linux.cpp" -run "$src"
for host in g++ clang++; do
    "$host" -std=c++17 -pedantic-errors "$src" -o host-aligned-alloc
    timeout 5 ./host-aligned-alloc
done
# Link a single allocator reference without malloc or free triggering
# extraction. A user-supplied free must suppress the entire built-in family.
cat >allocator-only.cpp <<'CPP'
#include <stdlib.h>
int main() { return aligned_alloc(3, 12) != nullptr; }
CPP
"$tcpp" -std=c++17 -I "$root/include" -c allocator-only.cpp -o allocator-only.o
"$tcpp" allocator-only.o -o allocator-only
timeout 5 ./allocator-only
printf 'extern "C" void free(void *) {}\n' >custom-free.cpp
"$tcpp" -std=c++17 -c custom-free.cpp -o custom-free.o
if "$tcpp" allocator-only.o custom-free.o -o mixed-allocator 2>log; then exit 1; fi
grep -qF 'undefined symbol' log
test ! -e mixed-allocator
echo 'Aligned allocation with both TinyCPP runtimes, G++ and Clang++ OK'

for module in values values-main; do
    src="$root/tests/abi/$module.cpp"
    "$tcpp" -c "$src" -o "$module.o"
    c++ -std=c++17 -c "$src" -o "host-$module.o"
done
for app in values-main.o host-values-main.o; do
    for lib in values.o host-values.o; do
        c++ "$app" "$lib" -o values
        ./values
    done
done
echo 'Integer aggregate ABI, register rollback, stack and nested calls OK'
"$tcpp" -I "$root/include" -run "$root/tests/abi/elf-layout.cpp"
c++ "$root/tests/abi/elf-layout.cpp" -o host-layout
./host-layout
"$tcpp" -I "$root/include" -c "$root/tests/abi/varargs.cpp" -o varargs.o
c++ varargs.o -o varargs
./varargs >formatted
test "$(cat formatted)" = "numbers 1 2 3 4 5 6 7"
for src in narrow narrow-main; do
    "$tcpp" -I "$root/include" -c "$root/tests/abi/$src.cpp" -o "$src.o"
    c++ -std=c++17 -c "$root/tests/abi/$src.cpp" -o "host-$src.o"
done
for main in narrow-main.o host-narrow-main.o; do
    for lib in narrow.o host-narrow.o; do
        echo "Narrow arithmetic ABI $main $lib"
        c++ "$main" "$lib" -o narrow-test
        ./narrow-test
    done
done
# Keep bit-field expression types separate from inter-object ABI results.
# C++17 [conv.prom] promotes a five-bit unsigned field to int.
for compiler in g++ clang++ "$tcpp"; do
    set -- -std=c++17
    if test "$compiler" = "$tcpp"; then set -- "$@" -I "$root/libcxx/include" -I "$root/include"; fi
    "$compiler" "$@" "$root/tests/abi/conditional-field.cpp" -o conditional-field
    status=0
    timeout 5 ./conditional-field || status=$?
    echo "Conditional bit-field promotion $compiler exit $status"
    if test "$status" = 6 && test "$compiler" != "$tcpp"; then
        echo "Reference $compiler selected unsigned int for the five-bit conditional"
    elif test "$status" != 0; then
        exit "$status"
    fi
done
export LC_ALL=C
src="$root/tests/abi/scan-input.cpp"
printf 'job=+42%%;alpha rest\n17X\000\377!\n? -0x2a' >scan.in
for compiler in g++ clang++ hosted freestanding; do
    case "$compiler" in
        hosted)
            "$tcpp" -std=c++17 -I "$root/include" -I "$root/libcxx/include" -c "$src" -o scan.o
            c++ scan.o -o scan ;;
        freestanding)
            "$tcpp" -std=c++17 -I "$root/include" -I "$root/libcxx/include" \
                -DTCPP_FREESTANDING "$root/libc/linux.cpp" "$src" -o scan
            readelf -lWd scan >scan.elf
            if grep -Eq 'INTERP|NEEDED|RWE' scan.elf; then exit 1; fi ;;
        *) "$compiler" -std=c++17 -pedantic-errors "$src" -o scan ;;
    esac
    for mode in file pipe; do
        status=0
        if test "$mode" = file; then
            timeout 10 ./scan <scan.in >scan.out || status=$?
        else
            cat scan.in | timeout 10 ./scan >scan.out || status=$?
        fi
        echo "Formatted input [$compiler] $mode exit $status"
        test "$status" = 0 && test ! -s scan.out || exit 1
    done
done
for name in buffer-format integer-format float-format float-varargs; do
    src="$root/tests/abi/$name.cpp"
    "$tcpp" -I "$root/include" -I "$root/libcxx/include" -c "$src" -o float-va.o
    c++ float-va.o -o float-va
    timeout 5 ./float-va >float-output
    timeout 15 "$tcpp" -I "$root/include" -I "$root/libcxx/include" -DTCPP_FREESTANDING "$root/libc/linux.cpp" -run "$src" >freestanding-output
    for compiler in g++ clang++; do
        "$compiler" -std=c++17 -pedantic-errors "$src" -o ref-va
        timeout 5 ./ref-va >ref-output
        cmp ref-output float-output
        cmp ref-output freestanding-output
    done
    echo "Host and freestanding $name output and return values OK"
done
grep -Fx '42 0.50 1.50 2.50 3.50 4.50 5.50 6.50 7.50 8.50 17' float-output
grep -Fx '1.5 42 2.5' float-output
echo 'SysV float promotion, vector count, va_start and overflow area OK'
for src in va-arg va-arg-main; do
    file="$root/tests/abi/$src.cpp"
    "$tcpp" -std=c++17 -I "$root/include" -I "$root/libcxx/include" -c "$file" -o "$src.o"
    for host in g++ clang++; do
        "$host" -std=c++17 -pedantic-errors -c "$file" -o "$host-$src.o"
    done
done
for caller in va-arg-main.o g++-va-arg-main.o clang++-va-arg-main.o; do
    for callee in va-arg.o g++-va-arg.o clang++-va-arg.o; do
        echo "Checking va_list ABI $caller with $callee"
        g++ "$caller" "$callee" -o mixed-va
        timeout 5 ./mixed-va || {
            status=$?
            echo "va_list ABI failed for $caller with $callee (exit $status)" >&2
            exit "$status"
        }
    done
done
for input in 'void f(int i){va_list ap; va_start(ap,i);}' \
    'void f(int i,int j,...){va_list ap; va_start(ap,i);}' \
    'struct S{int n;}; void f(S a,S b,...){va_list ap; va_start(ap,a);}' \
    'struct S{int n;}; void f(S a,...){va_list ap; va_start(ap,a.n);}' \
    'struct S{int n;}; void f(S a,...){va_list ap; {S a{}; va_start(ap,a);}}' \
    'struct S{int n;}; void f(const S &a,...){va_list ap; va_start(ap,a);}' \
    'struct S{~S();}; void f(S a,S b,...){va_list ap; va_start(ap,a);}' \
    'void f(int i,...){long fake[3]; va_start(fake,i);}' \
    'void f(va_list ap){va_copy(ap,1);}' 'void f(){va_end(42);}' \
    'void f(va_list ap){va_arg(ap,float);}' 'void f(va_list ap){va_arg(ap,short);}' \
    'void f(va_list ap){va_arg(ap,int&);}' 'void f(va_list ap){va_arg(ap,void);}' \
    'struct S; void f(va_list ap){va_arg(ap,S);}' \
    'struct alignas(32) S{int x; S(const S &);}; void f(va_list ap){va_arg(ap,S);}' \
    'struct alignas(4096) S{~S();}; void f(int,...); void g(S &s){f(0,s);}' \
    'struct S{~S();}; void f(int,...); void g(S &s){f(0,s);}' \
    'struct S{int x; ~S();}; void f(va_list ap){va_arg(ap,S);}'; do
    printf '#include <stdarg.h>\n%s\n' "$input" >invalid.cpp
    if "$tcpp" -I "$root/include" -c invalid.cpp -o invalid.o 2>log; then exit 1; fi
    grep -qF '[ERROR]' log
    case "$input" in
        'struct S'*'va_start('*) grep -qF 'va_start requires the last named parameter' log ;;
    esac
    test ! -e invalid.o
done
echo 'SysV va_arg, va_copy, typed enums, nullptr conversion, named and unnamed records, register rollback, mixed va_list forwarding and 32-4096 byte alignment OK'
