#!/bin/sh
# Run all independent probes before reporting the first failing batch.
set -eu
bin=$1
root=$2
failed=0
printf 'abcdef\n\n\377\000tail' >line-input.in
printf 'while\n' >selection.in
for sample in map-order map predicates selection line-input; do
    input=/dev/null
    if test -f "$sample.in"; then input=$sample.in; fi
    src="$root/tests/libcxx/$sample.cpp"
    if test "$sample" = line-input; then src="$root/tests/abi/line-input.cpp"; fi
    for compiler in g++ clang++ "$bin"; do
        status=0
        set -- -std=c++17
        if test "$compiler" = "$bin"; then
            set -- "$@" -I "$root/include" -I "$root/libcxx/include" -DTCPP_FREESTANDING "$root/libc/linux.cpp"
        else
            set -- "$@" -pedantic-errors
        fi
        timeout 20 "$compiler" "$@" "$src" -o ordered 2>ordered.log || status=$?
        if test "$status" = 0; then
            timeout 12 ./ordered <"$input" || status=$?
        fi
        echo "Ordered container and input [$sample] $compiler exit $status"
        if test "$status" != 0; then
            cat ordered.log >&2
            failed=1
            if test "$compiler" = "$bin"; then
                line=$(sed -n 's/.*\.cpp:\([0-9][0-9]*\):[0-9][0-9]*:.*/\1/p' ordered.log | head -1)
                if test -n "$line"; then
                    "$bin" -I "$root/include" -I "$root/libcxx/include" -DTCPP_FREESTANDING -E "$src" |
                        nl -ba | awk -v n="$line" '$1 >= n-3 && $1 <= n+3'
                fi
            fi
        fi
    done
done
for body in 'void f(std::map<int,int> &m){m.begin()->first=3;}' \
    'void f(const std::map<int,int> &m){m.begin()->second=3;}' \
    'void f(const std::map<int,int> &m){m[1]=3;}' \
    'void f(std::map<int,int> &m){m.find("wrong");}'; do
    printf '#include <map>\n%s\n' "$body" >invalid-map.cpp
    for compiler in g++ clang++ "$bin"; do
        set -- -std=c++17
        if test "$compiler" = "$bin"; then set -- "$@" -I "$root/include" -I "$root/libcxx/include"; fi
        status=0
        timeout 10 "$compiler" "$@" -fsyntax-only invalid-map.cpp 2>ordered.log || status=$?
        if test "$status" != 1 || { test "$compiler" = "$bin" && ! grep -Fq '[ERROR]' ordered.log; }; then
            cat ordered.log >&2
            echo "Expected rejection for $body, $compiler exit $status" >&2
            failed=1
        fi
    done
done
exit "$failed"
