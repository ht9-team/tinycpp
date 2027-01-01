#!/bin/sh
set -eu
root=$(realpath "$1")
tcpp=$2
if ! test -f "$tcpp"; then tcpp=$(command -v "$tcpp"); fi
tcpp=$(realpath "$tcpp")
src=$root/tests/cxx17
tmp=$(mktemp -d)
trap 'rm -rf "$tmp"' EXIT
cd "$tmp"

tiny_object() {
    source_file=$1
    output=$2
    shift 2
    timeout 15 "$tcpp" -std=c++17 -I "$root/include" -I "$root/libcxx/include" \
        -I "$src" "$@" -c "$src/$source_file.cpp" -o "$output.o"
}

run_program() {
    timeout 10 "./$1" || {
        status=$?
        echo "Storage test $1 returned $status" >&2
        exit "$status"
    }
}

link_pair() {
    # The client references provider functions in addition to the weak
    # operators, so the archive member must actually be extracted.
    timeout 15 "$tcpp" "$2.o" "$3.o" -o "$1-client-first"
    run_program "$1-client-first"
    timeout 15 "$tcpp" "$3.o" "$2.o" -o "$1-provider-first"
    run_program "$1-provider-first"
    ar rcs "lib$1.a" "$3.o"
    timeout 15 "$tcpp" "$2.o" "lib$1.a" -o "$1-archive"
    run_program "$1-archive"
}

expect_symbol() {
    nm -g --defined-only "$1.o" | grep -Eq " $2 $3$" || {
        echo "Expected $2 $3 in $1.o" >&2
        exit 1
    }
}

tiny_object sized-release-main sized-main
tiny_object sized-release-lib sized-lib
for op in _Znwm _Znam _ZnwmSt11align_val_t _ZnamSt11align_val_t \
          _ZdlPvm _ZdaPvm _ZdlPvmSt11align_val_t _ZdaPvmSt11align_val_t; do
    expect_symbol sized-main W "$op"
    expect_symbol sized-lib T "$op"
done
link_pair sized-release sized-main sized-lib
echo 'Cross-unit sized scalar and array deallocation OK'

# Keep the exact same ::delete caller for both providers. With no sized
# replacement, the weak definitions must forward to the unsized functions.
tiny_object delete-aligned-main delete-main
tiny_object delete-aligned-lib delete-unsized
tiny_object delete-aligned-lib delete-sized -DTCPP_EXPECT_SIZED
for op in _ZdlPvm _ZdlPvmSt11align_val_t; do
    expect_symbol delete-main W "$op"
    expect_symbol delete-sized T "$op"
done
for op in _ZdlPv _ZdlPvSt11align_val_t; do
    expect_symbol delete-main W "$op"
    expect_symbol delete-unsized T "$op"
done
link_pair qualified-unsized delete-main delete-unsized
link_pair qualified-sized delete-main delete-sized
echo 'Qualified delete with dynamic size, alignment and throwing virtual destructor OK'

tiny_object exception-aligned-lib fault-lib -DTCPP_CHECK_EXCEPTION_ALIGNMENT
tiny_object exception-aligned-main fault-main -DTCPP_CHECK_EXCEPTION_ALIGNMENT
link_pair fault fault-main fault-lib
# The host supplies ASan and the allocator. Both sides of the exception
# boundary are still TinyCPP objects. Keep the custom heap out of this link.
timeout 15 g++ -no-pie -fsanitize=address fault-main.o libfault.a -o fault-asan
ASAN_OPTIONS=detect_leaks=1:halt_on_error=1 timeout 10 ./fault-asan
tiny_object exception-aligned-main fault-tracked -DTCPP_CHECK_EXCEPTION_ALIGNMENT \
    -DTCPP_TRACK_EXCEPTION_STORAGE
timeout 15 "$tcpp" fault-tracked.o libfault.a -o fault-boundaries
run_program fault-boundaries
echo 'Over-aligned exception lifetime, rethrow, allocation boundaries and release OK'

for host in g++ clang++; do
    timeout 15 "$host" -std=c++17 -pedantic-errors -fsized-deallocation \
        "$src/sized-release-main.cpp" "$src/sized-release-lib.cpp" -o "sized-$host"
    run_program "sized-$host"
    # Host runtimes need not use TinyCPP's extended exception alignment.
    timeout 15 "$host" -std=c++17 -pedantic-errors \
        "$src/exception-aligned-main.cpp" "$src/exception-aligned-lib.cpp" -o "fault-$host"
    run_program "fault-$host"
    echo "Sized release and exception lifetime controls with $host OK"
done
