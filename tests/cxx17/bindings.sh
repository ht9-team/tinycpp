#!/bin/sh
set -eu
root=$1
tcpp=$2
failed=0
for sample in callback-prefix callback-selection align-query trailing-results trailing-overloads global-prvalues global-effects decltype-base decltype-values decltype-lookup inherited-diamond inherited-shared inherited-copy inherited-ctors inherited-templates inherited-lifetime using-templates mixed-templates using-template-ops visitor-generic lambda-patterns lambda-targets using-mixed using-address value-prefix value-patterns value-functions callback-fields callback-overloads visitor-packs outside-lifetime outside-operators outside-return function-types template-models template-deduction template-members nested-methods nested-packs template-friends constant-dispatch constant-layout lambda-scope constant-table constant-receivers member-instantiation list-elements direct-variables constant-links method-values method-specializations mixed-packs paired-types ellipsis lambda-folds fold-parameters parameter-substitution value-expressions forwarding nested-types zip-types tuple-pack binding-cv decltype-forward null-extensions; do
    for compiler in "$tcpp" g++ clang++; do
        set -- -std=c++17
        if test "$compiler" = "$tcpp"; then set -- "$@" -I "$root/libcxx/include"
        else set -- "$@" -pedantic-errors; fi
        status=0
        label=$sample
        source="$root/tests/cxx17/$sample.cpp"
        timeout 15 "$compiler" "$@" "$source" -o binding 2>binding.log || status=$?
        cat binding.log >&2
        # Only run a control when every error matches a known G++ difference.
        if test "$compiler" = g++ && test "$status" = 1; then
            case "$sample" in
                decltype-base)
                    # G++ can stop at the comma after the braced base initializer.
                    site='decltype-base\.cpp:14:49: error: expected '
                    comma="${site}unqualified-id before (‘,’|',') token$"
                    brace="${site}(‘[{]’|'[{]') at end of input$"
                    if grep -Eq "$comma" binding.log && grep -Eq "$brace" binding.log &&
                       ! grep 'error:' binding.log | grep -Ev "$comma|$brace"; then
                        echo "G++ rejected the braced base initializer in $sample, running parenthesized control"
                        sed 's/decltype(origin(input())){n},/decltype(origin(input()))(n),/' "$source" >query-control.cpp
                        label=decltype-base-control
                        status=0
                        timeout 15 "$compiler" "$@" query-control.cpp -o binding || status=$?
                    fi ;;
                inherited-shared)
                    # Some G++ versions report ambiguous intermediate constructors
                    # for the two overlapping templates. Keep the pointer template.
                    diagnostic='error: call of overloaded .(Left|Right)\(int\*\). is ambiguous$'
                    if grep -Eq "$diagnostic" binding.log &&
                       ! grep 'error:' binding.log | grep -Ev "$diagnostic"; then
                        echo "G++ rejected overlapping constructors in $sample, running Root(long) control"
                        sed 's/template<class T> Root(T n)/Root(long n)/' "$source" >shared-control.cpp
                        label=inherited-shared-control
                        status=0
                        timeout 15 "$compiler" "$@" shared-control.cpp -o binding || status=$?
                    fi ;;
                mixed-templates|using-template-ops)
                    if grep -q 'error: .*is protected within this context' binding.log &&
                       ! grep 'error:' binding.log | grep -v 'is protected within this context'; then
                        echo "G++ rejected public using of protected templates in $sample, running public-base control"
                        sed 's/^protected:$/public:/' "$source" >public-base.cpp
                        status=0
                        timeout 15 "$compiler" "$@" public-base.cpp -o binding || status=$?
                    fi ;;
            esac
        fi
        if test "$status" = 0; then
            timeout 5 ./binding || status=$?
            if test "$compiler" = clang++ && test "$sample" = value-patterns && test "$status" = 77; then
                echo "Clang++ matched an int partial specialization for a long value"
                continue
            fi
        fi
        echo "Binding $label $compiler exit $status"
        if test "$status" != 0; then failed=1; fi
    done
done
exit "$failed"
