#!/bin/sh
set -eu
root=$PWD
tcpp=$root/build/plain/tcpp
tmp=$(mktemp -d)
trap 'rm -rf "$tmp"' EXIT
cd "$tmp"
for name in caller library flow; do
    src="$root/tests/abi/$name.cpp"
    "$tcpp" -c "$src" -o "$name.o"
    "$root/build/passes/tcpp" -fpass=stats -c "$src" -o stats.o 2>stats.log
    cmp "$name.o" stats.o
    c++ -std=c++17 -c "$src" -o "host-$name.o"
done
grep -q 'functions=2 ' stats.log
readelf -rW caller.o | grep -q 'R_X86_64_PLT32.*weighted'
readelf -rW caller.o | grep -q 'R_X86_64_PC32.*counter'
readelf -SW library.o | grep -q '.rela.text'
for caller in caller.o host-caller.o; do
    for library in library.o host-library.o; do
        c++ "$caller" "$library" -o exercise
        timeout 5 ./exercise
    done
done
for file in flow.o host-flow.o; do
    c++ "$file" -o exercise
    timeout 5 ./exercise
done

# Exercise growth of both code and symbol sections beyond M0 limits.
{
    i=0
    while [ "$i" -lt 100 ]; do
        echo "int helper$i(int x){return x+$i;}"
        i=$((i+1))
    done
    echo 'int main(){return helper99(1) != 100;}'
} >large.cpp
"$tcpp" -c large.cpp
c++ a.o -o large
./large

for input in 'int main(){break;}' 'int main(){continue;}' \
    'int main(){1=2;}' 'int main(){int x;int x;}' 'int main(){return missing;}' \
    'int main(){if(1){int x=3;}return x;}' 'int f(int); int main(){return f();}' \
    'int main(){for(int i=0;i<3;++i){} return i;}' 'int x;int x;' \
    'int main(){return (2 + );}' 'int f(int x){return x;} int f(){return 1;}'; do
    echo "$input" >invalid.cpp
    if "$tcpp" -c invalid.cpp -o invalid.o 2>log; then exit 1; fi
    grep -qF '[ERROR]' log
    test ! -e invalid.o
done
echo 'System V ABI, mixed C++ objects, scopes and control flow OK'
