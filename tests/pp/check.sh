#!/bin/sh
set -eu
tcpp=${TCPP_PLAIN:-$PWD/build/plain/tcpp}
root=$PWD/tests/pp
tmp=$(mktemp -d)
trap 'rm -rf "$tmp"' EXIT
cd "$tmp"
for pair in '3 42' '8 88'; do
    set -- $pair
    "$tcpp" -E "$root/input.cpp" -I "$root/include" -DENABLED -D COUNT="$1" > main.ii
    "$tcpp" -E "$root/input.cpp" -I"$root/include" -D ENABLED -DCOUNT="$1" -o file.ii
    cmp main.ii file.ii
    "$tcpp" -c main.ii -o preprocessed.o
    "$tcpp" -c "$root/input.cpp" -I"$root/include" -DENABLED -DCOUNT="$1" -o direct.o
    cmp direct.o preprocessed.o
    c++ direct.o -o program
    c++ -I"$root/include" -DENABLED -DCOUNT="$1" "$root/input.cpp" -o reference
    for cmd in ./program ./reference; do
        result=0
        "$cmd" || result=$?
        test "$result" -eq "$2"
    done
done
for example in '#include "missing.h"' '#ifdef NO' '#else' '#if 1/0' '#error stop' \
               '#include "bad.h"' '#define F(x,x) x' '#if defined('; do
    printf '%s\n' "$example" >bad.h
    if "$tcpp" -E bad.h -o bad.ii 2>err; then exit 1; fi
    grep -qF '[ERROR]' err
    test ! -e bad.ii
done
echo '#error unexpected' >inner.h
echo '#include "inner.h"' >outer.cpp
if "$tcpp" -c outer.cpp 2>err; then exit 1; fi
grep -qF 'inner.h:1:1:' err
echo 'Preprocessing, includes, defines and conditional branches OK'
cat >stack.cpp <<'EOF_STACK'
#define F(n) ((n)+2)
#pragma push_macro("F")
#pragma push_macro("M")
#undef F
#define F 1
#define M 5
#pragma push_macro("F")
#undef F
#pragma pop_macro("M")
#ifdef M
#error M should be undefined
#endif
#pragma pop_macro("F")
#if F != 1
#error inner F
#endif
#pragma pop_macro("F")
int main() { return F(40) != 42; }
EOF_STACK
"$tcpp" -run stack.cpp
echo '#pragma push_macro("not a name")' > fail.cpp
if "$tcpp" -E fail.cpp 2>err; then exit 1; fi
grep -qF 'invalid macro name' err
cat > joined.cpp <<'EOF_JOIN'
#define NUMBER(x) \
    ((x) + 2)
#if defined(NUMBER) && \
    NUMBER(40) == 42
int ma\
in() {
    // another comment \
    return 1;
    return NUMBER(40) != 42;
}
#else
#error Bad continuation
#endif
EOF_JOIN
"$tcpp" -run joined.cpp
printf 'int ma\\\r\nin() {return 0;}\r\n' >crlf.cpp
"$tcpp" -run crlf.cpp
