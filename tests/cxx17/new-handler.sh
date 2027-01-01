#!/bin/sh
set -eu
root=$(cd "$1" && pwd)
tcpp=$2
if ! test -x "$tcpp"; then tcpp=$(command -v "$tcpp"); fi
case "$tcpp" in /*) ;; *) tcpp=$PWD/$tcpp ;; esac
work=$(mktemp -d)
trap 'rm -rf "$work"' EXIT
cd "$work"

run_handler_test() {
    compiler=$1
    mode=$2
    shift 2
    for unit in main lib; do
        src="$root/tests/cxx17/new-handler-$unit.cpp"
        echo "Compiling new_handler $mode $compiler $unit"
        timeout 15 "$compiler" -std=c++17 "$@" -c "$src" -o "$unit.o"
        if test "$compiler" = "$tcpp"; then
            readelf -sW "$unit.o" >symbols
            grep -E 'OBJECT +WEAK +DEFAULT +[0-9]+ +_ZSt22__tcpp_current_handler$' symbols
            grep -E 'FUNC +WEAK +DEFAULT +[0-9]+ +_ZSt15get_new_handlerv$' symbols
            grep -E 'FUNC +WEAK +DEFAULT +[0-9]+ +_ZSt15set_new_handlerPFvvE$' symbols
            if test "$mode" = api && grep -E 'UND +(calloc|aligned_alloc|free)$' symbols; then
                echo "Handler access alone pulled in allocation routines" >&2
                exit 1
            fi
        fi
    done
    for order in 'main.o lib.o' 'lib.o main.o'; do
        timeout 15 "$compiler" $order -o handler
        status=0
        timeout 5 ./handler || status=$?
        echo "new_handler $mode $compiler $order exit $status"
        if test "$status" != 0; then exit "$status"; fi
    done
}

run_handler_test g++ api -pedantic-errors
run_handler_test clang++ api -pedantic-errors
run_handler_test "$tcpp" api -I "$root/include" -I "$root/libcxx/include"
# Use the actual TinyCPP accessors with simultaneous callers. Do not put
# the failure-injecting allocator in the process that creates threads.
g++ -std=c++17 -pthread -no-pie "$root/tests/cxx17/new-handler-thread.cpp" lib.o -o threads
objdump -d --disassemble=_ZSt15set_new_handlerPFvvE threads | grep -E 'xchgq?[[:space:]]+%rcx,\(%rax\)'
timeout 15 ./threads
echo 'Concurrent new_handler exchange and retrieval OK'
run_handler_test "$tcpp" retries -I "$root/include" -I "$root/libcxx/include" -DTCPP_TRACK_NEW_HANDLER
