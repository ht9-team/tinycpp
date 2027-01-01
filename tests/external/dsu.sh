#!/bin/sh
# CI only. Run from the repository root with the plain and standalone compilers.
set -eu
test "$#" -ge 1
export LC_ALL=C
tmp=$(mktemp -d)
trap 'rm -rf "$tmp"' EXIT
acl="$tmp/ac-library"
revision=864245a00b00dd008d1abfdc239618fdb7d139da
mkdir -p "$acl/atcoder" "$acl/test/example"
for file in atcoder/dsu atcoder/dsu.hpp test/example/dsu_practice.cpp; do
    curl -fsSL --retry 3 --retry-all-errors --connect-timeout 10 --max-time 30 \
        "https://raw.githubusercontent.com/atcoder/ac-library/$revision/$file" -o "$acl/$file"
    test -s "$acl/$file"
done

# Include multi-digit indices, repeated merges, and queries across components.
cat >"$tmp/practice.in" <<'INPUT'
12 16
1 0 0
1 0 11
0 10 11
0 9 10
1 9 11
0 0 1
0 1 2
1 2 11
0 2 9
1 0 11
0 11 0
1 10 2
1 3 8
0 3 8
1 8 3
1 3 11
INPUT
printf '1\n0\n1\n0\n1\n1\n0\n1\n0\n' >"$tmp/practice.out"
: >"$tmp/groups.in"
printf '4 groups, sizes 4 3 4 3 4 4 3 2 2 1\n1 group, size 10\n' >"$tmp/groups.out"

failed=0
for compiler in g++ clang++ "$@"; do
    set -- -std=c++17 -I "$acl"
    case "$compiler" in
        g++|clang++) set -- "$@" -pedantic-errors ;;
        *) set -- "$@" -I include -I libcxx/include -DTCPP_FREESTANDING libc/linux.cpp ;;
    esac
    for sample in practice groups; do
        src="$acl/test/example/dsu_practice.cpp"
        if test "$sample" = groups; then src=tests/external/dsu-groups.cpp; fi
        echo "AtCoder Library v1.6 DSU [$sample] $compiler"
        program="$tmp/$sample"
        rm -f "$program"
        if ! timeout 30 "$compiler" "$@" "$src" -o "$program"; then
            failed=1
            continue
        fi
        case "$compiler" in
            g++|clang++) ;;
            *)
                readelf -lWd "$program" >"$tmp/headers"
                if grep -Eq 'INTERP|NEEDED|RWE' "$tmp/headers"; then
                    cat "$tmp/headers" >&2
                    failed=1
                    continue
                fi ;;
        esac
        status=0
        timeout 10 "$program" <"$tmp/$sample.in" >"$tmp/actual" 2>"$tmp/errors" || status=$?
        if test "$status" != 0 || test -s "$tmp/errors" || ! cmp "$tmp/$sample.out" "$tmp/actual"; then
            echo "DSU [$sample] $compiler failed with exit $status" >&2
            cat "$tmp/errors" "$tmp/actual" >&2
            failed=1
        else
            echo "AtCoder Library v1.6 DSU [$sample] $compiler output OK"
        fi
    done
done
exit "$failed"
