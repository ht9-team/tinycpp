#!/bin/sh
set -eu
root=$1
tcpp=$2
failed=0
for sample in using-templates mixed-templates using-template-ops visitor-generic lambda-patterns lambda-targets using-mixed using-address value-prefix value-patterns value-functions callback-fields callback-overloads visitor-packs outside-lifetime outside-operators outside-return function-types template-models template-deduction template-members nested-methods nested-packs template-friends constant-dispatch constant-layout lambda-scope constant-table constant-receivers member-instantiation list-elements direct-variables constant-links method-values method-specializations mixed-packs paired-types ellipsis lambda-folds fold-parameters parameter-substitution value-expressions forwarding nested-types zip-types tuple-pack binding-cv decltype-forward null-extensions; do
    for compiler in "$tcpp" g++ clang++; do
        set -- -std=c++17
        if test "$compiler" = "$tcpp"; then set -- "$@" -I "$root/libcxx/include"
        else set -- "$@" -pedantic-errors; fi
        status=0
        timeout 15 "$compiler" "$@" "$root/tests/cxx17/$sample.cpp" -o binding || status=$?
        if test "$status" = 0; then
            timeout 5 ./binding || status=$?
            if test "$compiler" = clang++ && test "$sample" = value-patterns && test "$status" = 77; then
                echo "Clang++ matched an int partial specialization for a long value"
                continue
            fi
        fi
        echo "Binding $sample $compiler exit $status"
        if test "$status" != 0; then failed=1; fi
    done
done
exit "$failed"
