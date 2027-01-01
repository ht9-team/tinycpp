#!/bin/sh
# Collect independent failures across all headers and both TinyCPP runtimes.
set -eu
bin=$1
root=$2
failed=0
for sample in ownership ownership-array vector-objects vector-values vector-allocation; do
    src="$root/tests/libcxx/$sample.cpp"
    for mode in g++ clang++ minimal full; do
        if test "$sample" = vector-allocation && test "$mode" != minimal && test "$mode" != full; then continue; fi
        set -- -std=c++17
        if test "$mode" = minimal || test "$mode" = full; then
            compiler=$bin
            set -- "$@" -I "$root/include" -I "$root/libcxx/include"
            if test "$mode" = full; then set -- "$@" -DTCPP_FREESTANDING "$root/libc/linux.cpp"; fi
        else
            compiler=$mode
            set -- "$@" -pedantic-errors
        fi
        status=0
        stage=compile
        timeout 20 "$compiler" "$@" "$src" -o owner-test >owner.log 2>&1 || status=$?
        if test "$status" = 0 && test "$compiler" = "$bin"; then
            stage=linkage
            if ! readelf -lWd owner-test >owner.log 2>&1 || grep -Eq 'INTERP|NEEDED|RWE' owner.log; then
                status=1
            fi
        fi
        if test "$status" = 0; then
            stage=run
            timeout 10 ./owner-test </dev/null >owner.log 2>&1 || status=$?
            if test "$status" = 0 && test -s owner.log; then stage=output; status=1; fi
        fi
        echo "Ownership [$sample] $mode $stage exit $status"
        if test "$status" != 0; then
            cat owner.log >&2
            failed=1
        fi
    done
done

for body in \
    'std::unique_ptr<int> a; std::unique_ptr<int> b(a);' \
    'std::unique_ptr<int> a; std::unique_ptr<int> b; b = a;' \
    'auto a = std::make_unique<int[3]>();' \
    'auto a = std::make_unique<int>(1, 2);'
do
    printf '#include <memory>\nint main() { %s }\n' "$body" >owner-invalid.cpp
    for compiler in g++ clang++ "$bin"; do
        set -- -std=c++17 -fsyntax-only
        if test "$compiler" = "$bin"; then
            set -- "$@" -I "$root/include" -I "$root/libcxx/include"
        else
            set -- "$@" -pedantic-errors
        fi
        status=0
        timeout 10 "$compiler" "$@" owner-invalid.cpp >owner.log 2>&1 || status=$?
        if test "$status" != 1 || { test "$compiler" = "$bin" && ! grep -Fq '[ERROR]' owner.log; }; then
            echo "Expected rejection of $body by $compiler, exit $status" >&2
            cat owner.log >&2
            failed=1
        fi
    done
done
exit "$failed"
