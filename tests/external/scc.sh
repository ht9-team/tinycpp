#!/bin/sh
# CI only. Pass one TinyCPP for diagnosis, or both plain and standalone.
set -eu
test "$#" -ge 1
export LC_ALL=C
tmp=$(mktemp -d)
trap 'rm -rf "$tmp"' EXIT
acl="$tmp/ac-library"
revision=864245a00b00dd008d1abfdc239618fdb7d139da
mkdir -p "$acl/atcoder" "$acl/test/example"
for file in atcoder/scc atcoder/scc.hpp atcoder/internal_scc atcoder/internal_scc.hpp \
            atcoder/internal_csr atcoder/internal_csr.hpp test/example/scc_practice.cpp \
            atcoder/twosat atcoder/twosat.hpp test/example/twosat_practice.cpp \
            atcoder/maxflow atcoder/maxflow.hpp test/example/maxflow_practice.cpp \
            atcoder/internal_queue atcoder/internal_queue.hpp atcoder/string atcoder/string.hpp \
            test/example/sa_practice.cpp test/example/sa_usage.cpp; do
    curl -fsSL --retry 3 --retry-all-errors --connect-timeout 10 --max-time 30 \
        "https://raw.githubusercontent.com/atcoder/ac-library/$revision/$file" -o "$acl/$file"
    test -s "$acl/$file"
done

# A chain of four components forces a unique topological order. The pinned
# implementation visits vertices in ascending order when populating each group.
cat >"$tmp/scc.in" <<'INPUT'
8 13
4 2
2 4
2 0
0 6
6 5
5 0
5 1
1 1
1 7
7 3
3 7
4 7
1 7
INPUT
printf '4\n2 2 4\n3 0 5 6\n1 1\n2 3 7\n' >"$tmp/scc.out"
: >"$tmp/scc-groups.in"
printf '9 -> 6 -> 3 components\n' >"$tmp/scc-groups.out"
printf '2 10\n0 5\n10 4\n' >"$tmp/twosat.in"
printf 'Yes\n0\n10\n' >"$tmp/twosat.out"
printf '2 10\n0 1\n2 3\n' >"$tmp/twosat-no.in"
printf 'No\n' >"$tmp/twosat-no.out"
: >"$tmp/twosat-groups.in"
printf '95 satisfiable, 161 unsatisfiable\n' >"$tmp/twosat-groups.out"
# Each open cell has exactly one neighbour. Both orientations of each
# horizontal and vertical match occur, independent of the augmenting path.
printf '4 7\n..#.##.\n###.##.\n#######\n..#####\n' >"$tmp/maxflow.in"
printf '4\n><#v##v\n###^##^\n#######\n><#####\n' >"$tmp/maxflow.out"
: >"$tmp/maxflow-groups.in"
printf 'maximum flow 6000000008\n' >"$tmp/maxflow-groups.out"
printf 'banana\n' >"$tmp/sa.in"
printf '15\n' >"$tmp/sa.out"
: >"$tmp/sa_usage.in"
: >"$tmp/sa_usage.out"
: >"$tmp/sa-groups.in"
printf '36 suffix and prefix checks\n' >"$tmp/sa-groups.out"

failed=0
for compiler in g++ clang++ "$@"; do
    set -- -std=c++17 -I "$acl"
    case "$compiler" in
        g++|clang++) static=0; set -- "$@" -pedantic-errors ;;
        *) static=1; set -- "$@" -I include -I libcxx/include -DTCPP_FREESTANDING libc/linux.cpp ;;
    esac
    for sample in scc scc-groups twosat twosat-groups maxflow maxflow-groups sa sa_usage sa-groups; do
        case "$sample" in
            *-groups) src="tests/external/$sample.cpp" ;;
            sa_usage) src="$acl/test/example/sa_usage.cpp" ;;
            *) src="$acl/test/example/${sample}_practice.cpp" ;;
        esac
        echo "AtCoder Library v1.6 [$sample] $compiler"
        program="$tmp/$sample"
        rm -f "$program"
        if ! timeout 30 "$compiler" "$@" "$src" -o "$program"; then
            failed=1
            continue
        fi
        if test "$static" = 1; then
            readelf -lWd "$program" >"$tmp/headers"
            if grep -Eq 'INTERP|NEEDED|RWE' "$tmp/headers"; then
                cat "$tmp/headers" >&2
                failed=1
                continue
            fi
        fi
        inputs=$sample
        if test "$sample" = twosat; then inputs='twosat twosat-no'; fi
        for input in $inputs; do
            status=0
            timeout 10 "$program" <"$tmp/$input.in" >"$tmp/actual" 2>"$tmp/errors" || status=$?
            if test "$status" != 0 || test -s "$tmp/errors" || ! cmp "$tmp/$input.out" "$tmp/actual"; then
                echo "[$input] $compiler failed with exit $status" >&2
                cat "$tmp/errors" "$tmp/actual" >&2
                failed=1
            else
                echo "AtCoder Library v1.6 [$input] $compiler output OK"
            fi
        done
    done
done
exit "$failed"
