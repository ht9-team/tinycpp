#!/bin/sh
set -eu
root=$PWD
tcpp=${TCPP_PLAIN:-$root/build/plain/tcpp}
tmp=$(mktemp -d)
trap 'rm -rf "$tmp"' EXIT
cd "$tmp"
cp "$root"/examples/cxx17/* .
"$tcpp" -h >help
grep -Fq -- '-std=c++17' help
grep -Fq -- '-fsyntax-only' help
"$tcpp" -std=c++17 -fsyntax-only main.cpp wide.cpp
test ! -e a.o
test ! -e a.out
# The parent builds the host compiler with its own sanitizer and linker flags.
env -u MAKEFLAGS -u MAKEOVERRIDES -u MFLAGS make -f Makefile CXX="$tcpp"
./demo >actual
grep -Fx 'C++17 integers OK' actual
for mod in main wide; do
    g++ -std=c++17 -pedantic-errors -c "$mod.cpp" -o "host-$mod.o"
done
for app in main.o host-main.o; do
    for lib in wide.o host-wide.o; do
        g++ "$app" "$lib" -o mixed
        ./mixed >reference
        cmp actual reference
    done
done
echo 'static_assert(__cplusplus == 201703L);' >macro.cpp
"$tcpp" -fsyntax-only macro.cpp
for code in 'static_assert(false);' 'static_assert(1 == 2, "bad");' \
    'static_assert(2147483647 + 1);' 'static_assert(1ULL << 64);' \
    'int n; static_assert(n);' 'static_assert(1, 42);' \
    'int x = 08;' 'int x = 0b2;' 'int x = 0x;' "int x = 1''2;" \
    "int x = 0x'4;" 'int x = 12ulL;' 'int x = 3UU;' \
    'int x = 18446744073709551616ULL;' 'int x = 9223372036854775808;'; do
    echo "$code" >bad.cpp
    if "$tcpp" -std=c++17 -fsyntax-only main.cpp bad.cpp 2>log; then exit 1; fi
    grep -Fq '[ERROR]' log
done
if "$tcpp" -std=c++23 -fsyntax-only main.cpp 2>log; then exit 1; fi
if "$tcpp" -fsyntax-only main.cpp -o demo 2>log; then exit 1; fi
./demo >reference
cmp actual reference
unset MAKEFLAGS MAKEOVERRIDES MFLAGS CXXFLAGS LDFLAGS
cmake -G Ninja -S . -B ninja -DCMAKE_CXX_COMPILER="$tcpp"
if ! grep -Fq 'set(CMAKE_CXX_SIZEOF_DATA_PTR "8")' ninja/CMakeFiles/*/CMakeCXXCompiler.cmake; then
    grep -C 8 -E '\[ERROR\]|CMakeCXXCompilerABI.cpp' ninja/CMakeFiles/CMakeConfigureLog.yaml | tail -80 || true
    exit 1
fi
cmake --build ninja --verbose
ctest --test-dir ninja --output-on-failure
./ninja/demo >reference
cmp actual reference
cp "$root/tests/cxx17/deduction.cpp" .
for compiler in "$tcpp" g++ clang++; do
    "$compiler" -std=c++17 deduction.cpp -o deduction
    ./deduction
done
for code in 'auto x;' 'auto x = x;' 'auto x = 1, y = 2LL;' \
    'int &x = 2;' 'int x=0; long &a=x;' 'const int a=1; auto &b=a; b++;' \
    'int x=2; constexpr int k=x;' 'constexpr auto a=1; a=2;' \
    'int n=1; if constexpr(n) return 2;' 'if(auto i=1;i){} return i;' \
    'if(auto i=1;i){int i=2;}' 'int x=1; static_cast<int *>(x);' \
    'switch(1U){case -1: break;}' 'switch(1){case 4294967296LL: break;}' \
    'switch(1LL){case 0xffffffffffffffffULL: break;}'; do
    echo "int main(){ $code }" >bad.cpp
    for compiler in "$tcpp" g++ clang++; do
        if "$compiler" -std=c++17 -fsyntax-only bad.cpp >out 2>log; then
            echo "unexpected acceptance by $compiler of $code" >&2
            exit 1
        fi
    done
done
echo 'C++17 deduction, references, constants, selection and wide dispatch OK'
cp "$root/tests/cxx17/range.cpp" .
for compiler in "$tcpp" g++ clang++; do
    "$compiler" -std=c++17 range.cpp -o range
    timeout 5 ./range
done
for code in 'auto [a] = v;' 'auto [a,b,c] = v;' 'auto [a,a] = v;' \
    'const auto &[a,b] = v; a=1;' 'auto [a,b] = v[0];' \
    'for (auto x : v[0]){}' 'for (auto &x : v){int x;}' \
    'for (auto x : v){} return x;' 'for (const auto &x : v) ++x;'; do
    echo "int main(){ int v[2]={}; $code }" >bad.cpp
    for compiler in "$tcpp" g++ clang++; do
        if "$compiler" -std=c++17 -fsyntax-only bad.cpp >out 2>log; then
            echo "unexpected acceptance by $compiler of $code" >&2
            exit 1
        fi
    done
done
echo 'Array range loops and structured bindings OK'
