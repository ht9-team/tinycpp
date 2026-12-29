#!/bin/sh
set -eu
root=$PWD
tcpp=${TCPP_PLAIN:-$root/build/plain/tcpp}
tmp=$(mktemp -d)
trap 'rm -rf "$tmp"' EXIT
cd "$tmp"
for module in counter use-counter; do
    source="$root/tests/cpp/$module.cpp"
    "$tcpp" -c "$source" -o "$module.o"
    c++ -std=c++17 -c "$source" -o "host-$module.o"
done
readelf -sW counter.o | grep -q '_ZN7Counter3addEi'
for app in use-counter.o host-use-counter.o; do
    for lib in counter.o host-counter.o; do
        c++ "$app" "$lib" -o counter
        ./counter
    done
done
"$tcpp" counter.o use-counter.o -o direct
./direct
"$tcpp" -run "$root/tests/cpp/literals.cpp"

for body in 'Counter x; x.value = 3;' 'Counter x; x.adjust(1);' \
    'Counter x; const Counter *p=&x; p->add(3);' 'Counter x; x.unknown();' 'int x=0x;' 'int x=0x1g;' 'int x=0x10000000000000000;'; do
    printf '#include "counter.h"\nint main() { %s return 0; }\n' "$body" >error.cpp
    if "$tcpp" -I "$root/tests/cpp" -c error.cpp -o bad.o 2>log; then exit 1; fi
    grep -qF '[ERROR]' log
    test ! -e bad.o
done
echo 'C++ members, access checks, const and mixed host ABI OK'
"$tcpp" -run "$root/tests/cpp/lifetime.cpp"
c++ -std=c++17 "$root/tests/cpp/lifetime.cpp" -o reference
./reference
for source in 'class X { X() {} }; int main() { X x; }' \
    'class X { ~X() {} }; int main() { X x; }' \
    'struct X { X(int n) {} }; int main() { X x; }' \
    'struct X { int i; X() : i(1), i(2) {} };' \
    'struct X { int i; void f() const { this->i = 2; } };' \
    'class X { ~X() {} }; X x;' \
    'class X { X() {} }; X x;' \
    'struct X { X(int n) {} }; X x;'; do
    echo "$source" >bad.cpp
    if "$tcpp" -c bad.cpp -o bad.o 2>log; then exit 1; fi
    grep -qF '[ERROR]' log
    test ! -e bad.o
done
for compiler in "$tcpp" g++ clang++; do
    "$compiler" -std=c++17 "$root/tests/cpp/subobjects.cpp" -o subobjects
    timeout 5 ./subobjects
    for source in 'struct A { A(int) {} }; A x[2] = {{1}};' \
        'class A { A() {} }; struct B { A a; }; B b;' \
        'class A { ~A() {} }; A x[2];' \
        'struct A { A(int) {} }; struct B { A a; B() {} }; B b;' \
        'struct A { A(int) {} }; struct B { A a; B() : a(1), a(2) {} };' \
        'struct A { A() {} }; int main(){ A x[1] = {{}, {}}; }'; do
        echo "$source" >invalid-subobject.cpp
        status=0
        timeout 10 "$compiler" -std=c++17 -fsyntax-only invalid-subobject.cpp >out 2>err || status=$?
        if test "$status" -ne 1; then echo "$compiler exit $status for $source"; exit 1; fi
        if test "$compiler" = "$tcpp"; then grep -Fq '[ERROR]' err; fi
    done
done
echo 'C++ subobject initialization, multidimensional arrays, nested destruction and loop exits OK'
"$tcpp" -run "$root/tests/cpp/selection.cpp"
for body in 'case 1: case 1: break;' 'default: default: break;' 'case 1: continue;' 'case x: break;'; do
    echo "int foo(int x){switch(x){ $body } return 0;}" >bad.cpp
    if "$tcpp" -c bad.cpp -o bad.o 2>log; then exit 1; fi
    grep -qF '[ERROR]' log
done
echo 'Switch dispatch, fallthrough, nested break and continue OK'
"$tcpp" -run "$root/tests/cpp/callback.cpp"
echo 'struct A { int (*f)(int); }; int g(long x) {return 0;} int main(){A a; a.f=g;}' > bad.cpp
if "$tcpp" -c bad.cpp -o bad.o 2>log; then exit 1; fi
grep -qF '[ERROR]' log
"$tcpp" -run "$root/tests/cpp/post-loop.cpp"
for body in 'do {}' 'int a[];' 'int a[] = {};' 'int a[] = {1,2;'; do
    echo "int main(){ $body return 0; }" >bad.cpp
    if "$tcpp" -c bad.cpp -o bad.o 2>log; then exit 1; fi
    grep -qF '[ERROR]' log
done
"$tcpp" -run "$root/tests/cpp/generic.cpp"
for code in 'template<class T> struct Bad { T value; }; Bad<void> x;' \
            'template<class T> struct Missing { T x; ' \
            'namespace n {struct R {int x;};} R x;'; do
    echo "$code" >bad.cpp
    if "$tcpp" -c bad.cpp -o bad.o 2>log; then exit 1; fi
    grep -qF '[ERROR]' log
done
cat >const-self.cpp <<'EOF_SELF'
struct Data {
    int x;
    int total(const Data &other) { return other.x + other.y + sizeof(other); }
    int y;
};
int main(){Data v = {10, 24}; return v.total(v) != 42;}
EOF_SELF
"$tcpp" -run const-self.cpp
"$tcpp" -run "$root/tests/cpp/jump.cpp"
c++ -std=c++17 "$root/tests/cpp/jump.cpp" -o jumps
./jumps
for code in 'int main(){goto absent;}' 'int main(){x: ; x: ;}' \
    'int main(){goto k; int a=1; k: return 0;}' \
    'struct T { ~T(){} }; int main(){goto k; { T t; k: return 0; }}' \
    'int main(){switch(1){int a=1; case 1: return a;}}' \
    'int f(int a, int a);' 'int main(){{int f();}return f();}' \
    'int main(){int x; int x();}' 'int main(){int f(){return 0;}}'; do
    echo "$code" >bad.cpp
    if "$tcpp" -c bad.cpp -o bad.o 2>log; then exit 1; fi
    grep -qF '[ERROR]' log
    test ! -e bad.o
done
echo 'int main(){for(int i=0;i<2;i++){int i=1;}return 0;}' >bad.cpp
if "$tcpp" -c bad.cpp -o bad.o 2>log; then exit 1; fi
grep -Fq 'duplicate local declaration' log
echo 'int main(){int n=0;for(int i=0;i<2;i++){{int i=3;n+=i;}}return n!=6;}' >scopes.cpp
"$tcpp" -run scopes.cpp
