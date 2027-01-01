#!/bin/sh
set -eu
root=$PWD
tcpp=${TCPP_PLAIN:-$root/build/plain/tcpp}
tmp=$(mktemp -d)
trap 'rm -rf "$tmp"' EXIT
cd "$tmp"
reject_source() {
    description=$1
    extension=${2:-}
    for compiler in "$tcpp" g++ clang++; do
        status=0
        set -- -std=c++17 -fsyntax-only bad.cpp
        if test "$compiler" != "$tcpp"; then
            set -- -pedantic-errors "$@"
            if test "$extension" = sized; then set -- -fsized-deallocation "$@"; fi
            if test "$compiler" = clang++ && test "$extension" = nested; then
                set -- -Wno-nested-anon-types "$@"
            fi
        else
            set -- -I "$root/libcxx/include" "$@"
        fi
        timeout 10 "$compiler" "$@" >out 2>log || status=$?
        if test "$compiler" = "$tcpp" && ! grep -Fq '[ERROR]' log; then
            cat log >&2
            echo "missing diagnostic for $description" >&2
            exit 1
        fi
        if test "$compiler" = clang++ && test "$description" = 'int operator"" _x(char, ...);' && test "$status" = 0; then
            echo 'Clang++ accepts a variadic literal operator declaration'
            continue
        fi
        if test "$compiler" = g++ && test "$description" = 'int operator"" _x(unsigned long long = 0);' && test "$status" = 0; then
            echo 'G++ accepts a literal operator declaration with a default argument'
            continue
        fi
        # See the paired Format<1L,2> probe in value-patterns.cpp.
        if test "$compiler" = clang++ && test "$description" = 'template<auto...>struct X;template<int A,auto B,auto... R>struct X<A,B,R...>{};X<1L,2> a;' && test "$status" = 0; then
            echo "Clang++ accepts the long argument for an int non-type pattern"
            continue
        fi
        # Clang accepts this mismatched declaration in syntax-only mode.
        # Keep both TinyCPP's type check and GCC's rejection mandatory.
        if test "$compiler" = clang++ && test "$description" = 'template<class T>struct A{static T n;};extern template long A<int>::n;' && test "$status" = 0; then
            echo 'Clang++ accepts a mismatched static data instantiation declaration'
            continue
        fi
        # C++17 [dcl.fct.def.delete] requires deletion on the first declaration.
        if test "$compiler" = g++ && test "$description" = 'template<class T> void f(T); template<class U> void f(U)=delete;' && test "$status" = 0; then
            echo 'G++ accepts a deleted function template after a prior declaration'
            continue
        fi
        # GCC may accept this unreachable handler in syntax-only mode.
        # TinyCPP and Clang must still diagnose its deleted copy constructor.
        if test "$compiler" = g++ && test "$description" = 'struct X{X(const X&)=delete;}; void f(){try{}catch(X x){}}' && test "$status" = 0; then
            echo 'G++ accepts a deleted catch copy after an empty try block'
            continue
        fi
        if test "$extension" = private-template-address && test "$compiler" = g++ && test "$status" = 0; then
            echo "G++ accepts an address through a private using-declaration: $description"
            continue
        fi
        if test "$extension" = constexpr-override; then
            echo "C++17 constexpr override $compiler status=$status"
            if test "$compiler" = g++ && test "$status" = 0; then continue; fi
            if test "$compiler" = "$tcpp" && ! grep -Fq 'invalid virtual member function' log; then
                cat log >&2
                exit 1
            fi
        fi
        if test "$status" -ne 1; then
            cat log >&2
            echo "unexpected exit $status from $compiler for $description" >&2
            exit 1
        fi
    done
}
binding_errors=0
sh "$root/tests/cxx17/bindings.sh" "$root" "$tcpp" || binding_errors=1
for code in \
    'int f(long); template<class R,class... A>void take(R(*)(int,A...));void g(){take(f);}' \
    'int f(); template<class R,class... A>void take(R(*)(int,A...));void g(){take(f);}' \
    'int f(long); template<class R,class... A>void take(R(*)(R,A...));void g(){take(f);}' \
    'int f(int,long); template<class R,class... A>void take(R(*)(int,A...),A...);void g(){take(f,1);}' \
    'int f(int); template<class R,class... A>void take(R(*)(int,A...),A...);void g(){take(f,1);}' \
    'int f(long); template<class R,class H,class... A>void take(R(*)(H,A...),H);void g(){take(f,1);}' \
    'int f(int&,long*); template<class R,class T,class... A>void take(R(*)(const T&,T*,A...));void g(){take(f);}' \
    'int f(int,int); long h(long,int); template<class R,class... A>void take(R(*)(int,A...),R(*)(long,A...));void g(){take(f,h);}' \
    'struct C{int f(int) &;};template<class R,class X,class... A>void take(R(X::*)(int,A...) const &);void g(){take(&C::f);}' \
    'template<class>struct F;template<class R,class... A>struct F<R(int,A...)>{};template<class T,class... B>struct F<T(int,B...)>{};' \
    'template<class>struct F;template<class R,class... A>struct F<R(int,A...)>{};F<int(long)> bad;' \
    'template<class>struct F;template<class R,class... A>struct F<R(int,A...)>{};template<class T,class... B>struct F<T(T,B...)>{}; F<int(int)> ambiguous;' \
    'struct X;constexpr auto a=std::alignment_of<X>::value;' \
    'template<class T>int f(decltype(alignof(T)));int x=f(4);'
do
    printf '#include <type_traits>\n%s\n' "$code" >bad.cpp
    (reject_source "$code") || binding_errors=1
done
# G++ accepts the C++20 form without an explicit virtual keyword,
# even with -pedantic-errors. TinyCPP and Clang must reject the override.
code='struct A{virtual int f()const{return 1;}};struct B:A{constexpr int f()const override{return 2;}};'
echo "$code" >bad.cpp
(reject_source "$code" constexpr-override) || binding_errors=1
# Paired with the protected-to-public probes in bindings.sh.
for code in \
    'struct A{template<class T>static int f(T);};class B:public A{using A::f;};int(*p)(int)=&B::f;' \
    'struct A{template<class T>int f(T);};class B:public A{using A::f;};int(A::*p)(int)=&B::f<int>;'
do
    echo "$code" >bad.cpp
    (reject_source "$code" private-template-address) || binding_errors=1
done
for code in \
    'int f();struct D:decltype(f()){};' \
    'struct B{};B b;struct D:decltype((b)){};' \
    'struct B{};B *p;struct D:decltype(p){};' \
    'struct B{};B f();struct D:B,decltype(f()){};' \
    'struct B final{};B f();struct D:decltype(f()){};' \
    'struct B;B f();struct D:decltype(f()){};' \
    'struct B{};struct D:const B{};' \
    'struct B{};B f();struct D:B{D():B(),decltype(f())(){}};' \
    'struct B{};B f();struct D{D():decltype(f())(){}};' \
    'struct B{};B f();struct M:B{};struct D:M{D():decltype(f())(){}};' \
    'struct B{int x;};B b;int decltype((b))::*p;' \
    'struct B{private:int x;};B b;auto p=&decltype(b)::x;' \
    'struct B{int x;};B b;int decltype(b)::*p=&decltype(b)::y;' \
    'struct B{void f();};B b;void (decltype(b)::*p)()const=&decltype(b)::f;' \
    'int x;int y=decltype(x){1.25};' \
    'int f();auto y=decltype(f)();' \
    'int x;auto y=decltype((x))();' \
    'struct B{};B b;int y=decltype(b)::missing;' \
    'struct A{A(int);};struct L:A{using A::A;};struct R:A{using A::A;};struct D:L,R{using L::L,R::R;};D d(1);' \
    'struct A{A(int);};struct L:virtual A{using A::A;};struct R:A{using A::A;};struct D:L,R{using L::L,R::R;};D d(1);' \
    'struct A{A(int);};struct L:A{using A::A;};struct R:A{using A::A;};struct D:virtual L,virtual R{using L::L,R::R;};D d(1);' \
    'struct A{A(int);};struct L:virtual A{using A::A;};struct R:virtual A{R()=delete;};struct D:L,R{using L::L;};D d(1);' \
    'struct A{explicit A(int);};struct L:virtual A{using A::A;};struct R:virtual A{using A::A;};struct D:L,R{using L::L,R::R;};D d=1;' \
    'struct A{A(int)=delete;};struct L:virtual A{using A::A;};struct R:virtual A{using A::A;};struct D:L,R{using L::L,R::R;};D d(1);' \
    'class A{A(int);};struct L:virtual A{using A::A;};struct R:virtual A{using A::A;};struct D:L,R{using L::L,R::R;};D d(1);' \
    'struct A{template<class T>A(T){}};struct L:A{using A::A;};struct R:A{using A::A;};struct D:L,R{using L::L,R::R;};D d(1);' \
    'struct A{template<class T>A(T*){}};struct L:virtual A{using A::A;};struct R:virtual A{using A::A;};struct D:L,R{using L::L,R::R;};D d(1);' \
    'struct A{A(const A&,int=0);};struct B:A{using A::A;};void f(A& a){B b(a);}' \
    'struct A{template<class T>A(T&&){}};struct B:A{using A::A;};void f(A& a){B b(a);}' \
    'struct B;struct A{A(const B&,int=0);};struct B:A{using A::A;B(B&);};void f(const B& b){B c(b);}' \
    'struct A{A()=delete;};struct B:A{using A::A;B(int);};B b;' \
    'class A{A();};struct B:A{using A::A;B(int);};B b;' \
    'struct A{A(int=42);};struct B:A{using A::A;B()=delete;};B b;' \
    'struct A{A(int);};struct B{using A::A;};' \
    'struct A{A(int);};struct B:A{};struct C:B{using A::A;};' \
    'struct A{A(int);};struct B:A{using A::A;using A::A;};' \
    'struct A{A(int);};struct B:A{using A::A;};B b;' \
    'struct A{explicit A(int);};struct B:A{using A::A;};B b=1;' \
    'struct A{explicit A(int);};struct B:A{using A::A;};B b={1};' \
    'struct A{A(int);};struct B:A{using A::A;};B b{1.5};' \
    'class A{A(int);public:A(long);};struct B:A{using A::A;};B b(1);' \
    'struct A{protected:A(int);};struct B:A{using A::A;};struct C:B{using B::B;};C c(1);' \
    'struct A{A(int)=delete;A(long);};struct B:A{using A::A;};B b(1);' \
    'struct A{A(int);};struct B{B(int);};struct C:A,B{using A::A,B::B;};C c(1);' \
    'struct A{A(int);};struct B{B()=delete;};struct C:B,A{using A::A;};C c(1);' \
    'struct A{A(int);};struct B:A{using A::A;int &ref;};B b(1);' \
    'struct A{A(const A&);};struct B:A{using A::A;};void f(A& a){B b(a);}' \
    'struct A{template<class T>explicit A(T);};struct B:A{using A::A;};B b=42;' \
    'class A{template<class T>A(T){}};struct B:A{using A::A;};B b(42);' \
    'struct A{template<class T>A(T*){}};struct B:A{using A::A;};B b(42);' \
    'struct A{template<class T>A(T){}};struct B:A{using A::A;B(int)=delete;};B b(42);' \
    'struct A{template<class T>int f(T);template<class U>static int f(U);};' \
    'struct A{template<class T>static int f(T);template<class U>int f(U)const;};' \
    'struct A{template<class T>static int f(T);template<class T>int f(T*);};int g(int *p){return A::f(p);}' \
    'struct A{template<class T>int f(T);};struct B:A{using A::f;};int g(){return B::f(1);}' \
    'struct A{template<class T>int f(T);};struct B:A{using A::f;};int g(const B& b){return b.f(1);}' \
    'struct A{template<class T>int f(T)&&;};struct B:A{using A::f;};int g(B& b){return b.f(1);}' \
    'class A{template<class T>int f(T);};struct B:A{using A::f;};' \
    'struct A{template<class T>int f(T);};class B:public A{using A::f;};int g(B& b){return b.f(1);}' \
    'struct A{template<class T>int f(T);};struct B:A{using A::f;};int(A::*p)(int)=B::f<int>;' \
    'struct A{template<class T>int f(T);};struct B:A{using A::f;};int(*p)(int)=&B::f;' \
    'struct A{template<class T>static int f(T);};struct B:A{using A::f;};int(A::*p)(int)=&B::f;' \
    'struct A{template<class T>int f(T);};struct B:A{using A::f;using A::f;};' \
    'struct A{template<class T>int f(T);};struct B:A{using A::f;int f;};' \
    'struct A{int f;};struct B:A{using A::f;template<class T>int f(T);};' \
    'struct A{int f;};struct B:A{template<class T>int f(T);using A::f;};' \
    'struct A{template<class T>int f(T);};struct B{template<class T>int f(T);};struct D:A,B{using A::f,B::f;};int g(D& d){return d.f(1);}' \
    'struct A{template<class T>int f(T);};struct B:A{using A::f;template<class T>int f(T)=delete;};int g(B& b){return b.f(1);}' \
    'struct A{template<class T>int f(T*);};struct B:A{using A::f;int f(int);};int g(B& b){return b.f<int>(1);}' \
    'struct A{template<int N>int f();};struct B:A{using A::f;};int g(B& b){return b.f<long>();}' \
    'struct A{template<class T>int operator+(T)const;};class B:public A{using A::operator+;};int g(B b){return b+1;}' \
    'void g(){auto f=[](auto *x){return x;};f(1);}' \
    'void g(){auto f=[](auto *x){return x;};f(nullptr);}' \
    'void g(){auto f=[](auto *&x){};int n;f(&n);}' \
    'void g(){auto f=[](auto *&&x){};int *p=nullptr;f(p);}' \
    'void g(){auto f=[](const auto *x){++*x;};int n=0;f(&n);}' \
    'void g(){auto f=[](auto *... x){return sizeof...(x);};int n=0;f(&n,n);}' \
    'void g(){auto f=[](auto *x) mutable {};const auto &c=f;int i;c.operator()(&i);}' \
    'template<class... F>struct V:F...{using F::operator()...;};void g(){auto a=[](auto){};auto b=[](auto){};V<decltype(a),decltype(b)> v{a,b};v(1);}' \
    'template<class F>struct V:F{using F::operator();};void g(){auto a=[](auto *p){return *p;};V<decltype(a)> v{a};v(1);}' \
    'template<class F>struct V:F{using F::operator();};void g(){auto a=[](auto x)->decltype(x.value){return x.value;};V<decltype(a)> v{a};v(1);}' \
    'template<class F>struct V:F{using F::operator();};void g(){auto a=[](auto x){return x.missing;};V<decltype(a)> v{a};v(1);}' \
    'template<class F>struct V:F{using F::operator();};void g(){auto a=[i=0](auto n) mutable {return i+=n;};const V<decltype(a)> v{a};v(1);}' \
    'template<class F>class V:public F{using F::operator();public:V(F f):F(f){}};void g(){auto a=[](auto n){return n;};V<decltype(a)> v(a);v(1);}' \
    'void apply(int(*)(int));void apply(long(*)(long));void g(){apply([](auto x){return x;});}' \
    'void apply(int(*)(int));void apply(long(*)(long));void g(){apply([](auto x)->short{return x;});}' \
    'void apply(int(*)(int));void apply(long(*)(long));void g(){apply([i=1](auto x){return i+x;});}' \
    'void apply(int(*)(int)noexcept);void apply(long(*)(long));void g(){apply([](auto x)->int{return x;});}' \
    'void apply(int(*)(int));void apply(int(*)(long));void g(){apply([](auto *p){return *p;});}' \
    'struct A{int f(int);static int f(long);};struct B:A{using A::f;};int g(){return B::f(1);}' \
    'struct A{static int f(long);int f(int);};struct B:A{using A::f;static int g(){return f(1);}};' \
    'struct A{int f(int);};struct B{static int f(int);};struct D:A,B{using A::f,B::f;};int g(D& d){return d.f(1);}' \
    'struct A{static int f(int)=delete;int f(long);};struct B:A{using A::f;};int g(B& b){return b.f(1);}' \
    'struct A{static int f(long);int f(int)=delete;};struct B:A{using A::f;};int g(B& b){return b.f(1);}' \
    'struct A{static int f(int);int f(long);};class B:public A{using A::f;};int g(){return B::f(1);}' \
    'struct A{static int f(int);int f(long);};class B:public A{using A::f;};int(*p)(int)=&B::f;' \
    'struct A{static int f(int);int f(long);};struct B:A{using A::f;};int(*p)(long)=B::f;' \
    'struct A{static int f(int);int f(long);};struct B:A{using A::f;};int(A::*p)(int)=&B::f;' \
    'struct A{static int f(int);int f(long);};struct B:A{using A::f;};auto p=&B::f;' \
    'struct A{static int f(int);int f(long);};struct B:A{using A::f;};int(A::*p)(long)=B::f;' \
    'struct A{static int f(int);};struct B:A{using A::f;int f(long);};struct C:B{using B::f;};int g(){return C::f(1L);}' \
    'struct A{static int f(int);int f(long);};struct B:A{using A::f;static int f;};' \
    'struct A{int f(int);};struct B:A{using A::f;int f(int)=delete;};struct C:B{using B::f;};int g(C& c){return c.f(1);}' \
    'template<class F>struct V:F{using F::operator();};int g(){auto f=[](int n)mutable{return n;};const V<decltype(f)> v{f};return v.operator()(1);}' \
    'template<auto N>struct X{template<int A,int B,int N>void f();};X<1> a;' \
    'template<int H,int... T>struct X{};template<int... V>using Y=X<V...>;Y<> a;' \
    'template<int A,auto B,long C>struct X{};X<1,2> a;' \
    'template<int A,auto B,long C>struct X{};X<1,2,3,4> a;' \
    'template<int A,auto B,int... C>struct X{};X<1> a;' \
    'template<int A,auto B,unsigned char C>struct X{};X<1,2,256> a;' \
    'template<int A,auto B,unsigned... C>struct X{};X<1,2,-1> a;' \
    'template<int A,auto B,auto A>struct X{};' \
    'template<int A,auto B,auto... B>struct X{};' \
    'template<int A,auto B,auto C>struct X;template<int A,auto B,long C>struct X{};' \
    'template<auto A,auto B,auto... R>struct X;template<auto A,auto B,auto R>struct X{};' \
    'template<auto A,auto B,auto... R>struct X{};int x;X<1,2,x> a;' \
    'template<auto...>struct X;template<int A,auto B,auto... R>struct X<A,B,R...>{};X<1L,2> a;' \
    'template<int...>struct X;template<int A,int B,int... T>struct X<A,B,T...>{};X<1> a;' \
    'template<auto...>struct X;template<auto A,auto B,auto... R>struct X<A,B,R...>{};template<auto N,auto M,auto... T>struct X<N,M,T...>{};' \
    'template<auto...>struct X;template<auto A,auto B,auto... R>struct X<A,B,R>{};' \
    'template<auto...>struct X;template<auto A,auto B,auto... R>struct X<A,B,R...,1>{};' \
    'template<int A,auto B,auto... R>int f(){return A;}int g(){return f<1>();}' \
    'template<auto A,auto B,int C>int f(){return C;}int g(){return f<1,2,3,4>();}' \
    'template<int A,auto B,long C>constexpr long n=A+B+C;int g(){return n<1,2>;}' \
    'template<auto A,auto B,auto C>struct X{template<class C>void f();};X<1,2,3> a;' \
    'struct A{void(*f)();A(int x):f([x](){}){}};' \
    'struct A{int(*f)(int);A():f([](long x){return x;}){}};' \
    'struct A{int(*f)(int) noexcept;A():f{[](int x){return x;}}{}};' \
    'struct A{int(*f)(int);A():f([](auto x){return x+1L;}){}};' \
    'int f(int);long f(long);struct A{void(*p)();A():p(f){}};' \
    'struct A{void(*p)();A():p(nullptr,nullptr){}};' \
    'void f(int(*)(int));void f(long(*)(long));void g(int x){f([x](int i){return i+x;});}' \
    'struct A{int i;};template<class... T>A f(T... x){return A{x...};}A g(){return f(1,2);}' \
    'struct A{short i;};template<class... T>A f(T... x){return A{x...};}A g(){return f(42);}' \
    'void f(short);void g(int x){f({x});}' \
    'void f(int);void g(){f({1,2});}' \
    'void f(int);void f(long);void g(){f({});}' \
    'void f(const int&);void f(int&&);void g(double x){f({x});}' \
    'void f(const int&);void f(int&&);void g(){f({1,2});}' \
    'struct A{int n;};void f(const A&);void f(A&&)=delete;void g(){f({1});}' \
    'struct A{int n;};void f(const A&);void f(A&&);void g(){f({1,2});}' \
    'void f(short);void f(int);void g(){f({});}' \
    'struct A{explicit A(int);};void f(const A&);void f(A&&);void g(){f({1});}' \
    'int f(double x){return {x};}' \
    'int f(){return {1,2};}' \
    'auto f(){return {42};}' \
    'void f(){return {};}' \
    'template<class... T>struct A{};template<class T>struct A<T>{};template<class U>struct A<U>{};' \
    'template<class... T,class R=int>struct A{};' \
    'template<class... T,class T=int>int f(T...);' \
    'template<class... T>struct A{};template<class... T,class R=typename A<T...>::type>R f(T...);int g(){return f(1);}' \
    'struct A{int operator()(int);};class Key{using type=A;};struct V:A{using Key::type::operator();};' \
    'struct A{int operator()(int);};struct Key{using type=A;};struct V{using Key::type::operator();};' \
    'template<class... F>struct V:F...{using F::operator()...;};int g(){auto a=[](int){return 1;};auto b=[](int){return 2;};V<decltype(a),decltype(b)> v{a,b};return v(0);}' \
    'template<class T>struct A{auto get()const;auto get(int)const;};template<class T>auto A<T>::get()const{return 42;}template<class T>auto A<T>::get(int)const{return T::missing;}int test(){int (A<int>::*p)() const=&A<int>::get;return 0;}' \
    'template<class T>struct A{A(T);};template<class U>A<U>::A(U*){} A<int> a(0);' \
    'template<class T>struct A{A();};template<class U>A<U>::A():missing(1){} A<int> a;' \
    'template<class T>struct A{A() noexcept;};template<class T>A<T>::A(){} A<int> a;' \
    'template<class T>struct A{~A();};template<class U>A<U>::~A(int){} A<int> a;' \
    'template<class T>struct A{~A();};template<class T>A<T>::~A(){T::missing();} void f(){A<int> a;}' \
    'template<class T>struct A{A();};template<class T>A<T>::A(){} template<class U>A<U>::A(){} A<int> a;' \
    'template<class T>struct A{~A();};template<class T>A<T>::~Other(){}' \
    'template<class T>struct A{A();};template<class T>void A<T>::A(){}' \
    'template<class T>struct A{A(T);};template<class T>A<T>::A(T)=default; A<int> a(1);' \
    'template<class T>struct A{T operator[](int)const;};template<class U>U A<U>::operator[](int){return 0;} A<int> a;' \
    'template<class T>struct A{T operator+(T)const;};template<class U>U A<U>::operator-(U)const{return 0;}' \
    'template<class T>struct A{T operator()(T) &;};template<class T>T A<T>::operator()(T) && {return 0;} A<int> a;' \
    'template<class T>struct A{auto f() -> T;};template<class U>auto A<U>::f() -> U* {return nullptr;} A<int> a;' \
    'template<class T>struct A{auto f();};template<class U>auto A<U>::f(){return U::missing;} int get(){A<int> a;return a.f();}' \
    'template<class T>struct A{static auto f();};template<class T>auto A<T>::f(){return T::missing;} using Bad=decltype(A<int>::f());' \
    'template<class T>struct A{auto f()const{return T::missing;}};auto p=&A<int>::f;' \
    'template<class T>struct A{decltype(auto) f();};template<class T>auto A<T>::f(){return 0;} A<int> a;' \
    'template<class A,class B,class C>int f(A,B,C,C);int g(){return f(0,1,2,3L);}' \
    'template<class A,class B,class C>int f(A,B);int g(){return f(1,2);}' \
    'template<class A,class B,class C>int f(A,B,C*);int g(){return f(1,2,3);}' \
    'template<class A,class B,class C>int f(A,B,C);int g(){return f<int,int,int,long>(1,2,3);}' \
    'template<class A,class B,class C>int f(A,B,C){return 1;}template<class X,class Y,class Z>int f(X,Y,Z){return 2;}' \
    'template<class T>struct V{T n;};template<class A,class B,class C>int f(A,B,V<C>,C);int g(){return f(1,2,V<int>{3},4L);}' \
    'template<class T>struct V{T n;};template<class T,template<class>class F>int f(F<T> v){if constexpr(sizeof(T)==4)return v.bad;else return 1;}int g(){return f(V<int>{1});}' \
    'template<template<class> class F>struct A{};A<int> a;' \
    'template<int>struct B{};template<template<class>class F>struct A{};A<B> a;' \
    'template<class,class>struct B{};template<class T, template<class>class F>struct A{};A<int,B> a;' \
    'template<class>struct B{};template<template<class>class F>struct A{};A<B<int>> a;' \
    'template<class T,template<class>class T>struct Bad{};' \
    'template<class T,template<class>class F>struct A{}; A<int> a;' \
    'template<class T=int,template<class>class F>struct A{};' \
    'template<class>struct B{};template<template<class>class F=B>struct A;template<template<class>class F=B>struct A{};' \
    'template<class>struct A;template<template<class>class F>struct A{};' \
    'template<class>struct A{};template<class>struct B{};template<class T,template<class>class F>int f(F<T>,F<T>);int g(A<int>a,B<int>b){return f(a,b);}' \
    'template<class>struct A{};template<template<class>class F,class T>int f(F<T>,F<T>);int g(A<int>a,A<long>b){return f(a,b);}' \
    'class P{template<class T>using Hidden=T;};template<template<class>class F>struct A{};A<P::Hidden> a;' \
    'template<template<class>class F>struct A{template<class F>void f();};template<class>struct B{};A<B>a;' \
    'template<class T>struct A{template<class U>int f(U)const;};template<class T>template<class U>int A<T>::f(U){return 1;} A<int> a;' \
    'template<class T>struct A{template<class U>int f(U)&;};template<class T>template<class U>int A<T>::f(U)&&{return 1;} A<int> a;' \
    'template<class T>struct A{template<class U>int f(U*);};template<class T>template<class U>int A<T>::f(U){return 1;} A<int> a;' \
    'template<class T>struct A{template<class U>int f(U){return 2;}};template<class T>template<class U>int A<T>::f(U){return 1;} A<int> a;' \
    'template<class T,class U>struct A{template<class V>int f(V);};template<class T,class U>template<class V>int A<U,T>::f(V){return 1;}' \
    'template<class T>struct A{template<class U>int f(U);};template<class T>template<class T>int A<T>::f(T){return 1;} A<int> a;' \
    'template<class T>struct A{int f(int);};template<class T>template<class U>int A<T>::f(U){return 1;}' \
    'template<class>struct F;class A{template<int>friend struct F;};' \
    'class A{template<class>friend struct F;};template<int>struct F{};' \
    'class A{template<class>friend struct F;};F<int>*p;' \
    'template<class>struct F{};class A{template<class>friend struct F;int x;};template<class T>struct G{int get(A&a){return a.x;}};int read(A&a){return G<int>{}.get(a);}' \
    'template<class>struct F{};class A{template<class>friend struct F;int x;};struct G:F<int>{int get(A&a){return a.x;}};' \
    'struct A{virtual int f()const{return 1;}};constexpr A a{};static_assert(a.f()==1);' \
    'struct A{virtual ~A()=default;};constexpr A a{};' \
    'struct A{virtual ~A()=default;};struct B:A{int n=2;};constexpr B b{};' \
    'struct A{virtual int f()const{return 1;}int n;};constexpr A a;' \
    'struct A{virtual int f()const{return 1;}A(){} };constexpr A a;' \
    'struct A{virtual int f()const=0;};constexpr A a{};' \
    'struct A{};struct B:virtual A{virtual int f()const{return 2;}};constexpr B b{};' \
    'struct S{int n;static constexpr int k=[]{return n;}();};' \
    'class S{static constexpr int k=7;}; constexpr int n=[]{return S::k;}();' \
    'struct S{int n;constexpr int add(){return ++n;}};constexpr S a{1};constexpr int k=a.add();' \
    'struct A{int n;};struct B:A{};constexpr A a{42};constexpr int k=static_cast<const B&>(a).n;' \
    'struct A{int n;};struct B:A{};constexpr A a{42};constexpr int k=static_cast<const B*>(&a)->n;' \
    'struct A{int a[2];constexpr int& get(int i){return a[i];}};constexpr int f(){A t{};t.get(2)=1;return t.a[0];}constexpr int v=f();' \
    'template<class T>int test(T t,int n=T::missing){return n;}int run(){return test(0);}' \
    'template<class T>int test(T t,T n=nullptr){return 1;}int run(){return test(0);}' \
    'template<class T>struct A{int f(){return T::missing;}};int h(){A<int> a;return a.f();}' \
    'template<class T>struct A{int f(){return T::missing;}};auto p=&A<int>::f;' \
    'template<class T>struct A{int f(){return T::missing;}};template struct A<int>;' \
    'template<class T>struct A{A():n(T::missing){} int n;};A<int> a;' \
    'template<class T>struct A{};template<>struct A<int>{int f(){return unknown;}};' \
    'auto v(1,2);' 'auto v{1,2};' 'template<int N> auto v(N,2);int x=v<3>;' \
    'struct A{decltype(nullptr) n;constexpr A(){}}; constexpr A a;' \
    'template<class C,void(C::*M)()=nullptr>struct S{}; S<int> s;' \
    'struct A{int f();}; template<class C,int(C::*M)() const>struct S{}; S<A,&A::f> s;' \
    'struct A{int f();}; template<class C,int(C::*M)() noexcept>struct S{}; S<A,&A::f> s;' \
    'struct A{int f();}; struct B{}; template<class C,class R,R(C::*M)()>struct S{}; S<B,int,&A::f> s;' \
    'template<class C,class R,R(C::*R)()>struct S{};' \
    'template<class C,class R=int,R(C::*M)()>struct S{};' \
    'template<class C,class T,T N>struct S{}; S<int,char,999> s;' \
    'template<class C,class R>void f(R(C::*)());struct A{int g(int);};void h(){f(&A::g);}' \
    'template<int... I,class... T>struct Wrong{};' \
    'template<class... A,class... B>using Wrong=int;' \
    'template<int... I,class... T>int wrong=42;' \
    'template<int... I,class... I>void f(I...);' \
    'template<class... A,class... B>void f(B... A);' \
    'template<int... I,class... T>int f(T... x){return ((x+I)+...);} int g(){return f<1,2>(1);}' \
    'template<int...>struct S{};template<int... I,class... T>void f(S<I...>,T...){} void g(){f<1>(S<2>{});}' \
    'template<int...>struct S{};template<int... I,class... T>void f(S<I...>,S<I...>,T...){} void g(){f(S<>{},S<1>{});}' \
    'template<class...>struct L{};template<class,class>struct P{};template<class... A,class... B>void f(L<A...>,L<B...>){L<P<A,B>...> a;} void g(){f(L<int>{},L<>{});}' \
    'template<class T> int first(T...); int g(){return first();}' \
    'template<class T> void bad(T... v);' \
    'template<class... T>void f(T... x){[&](auto... y){((x+=y),...);}(1);} void g(){f(1,2);}' \
    'void sink(int,int); template<class... T>void f(T... x){[&](auto... y){sink((x+y)...);}(1,2);} void g(){f(1);}' \
    'template<class... T>void f(T... x){[&](auto... y){return (x+...+y);}(1);} void g(){f(1);}' \
    'template<int>struct V{}; template<int... I>void f(V<(I+...)>){} void g(){f<>({});}' \
    'template<int>struct V{}; template<int... I>void f(V<(I+...)>){} void g(){f<1,2>(V<4>{});}' \
    'template<int>struct V{}; template<int I>void f(V<2*I>){} void g(){f(V<4>{});}' \
    'struct A{using type=int;}; template<class T>void f(typename T::type){} void g(){f(42);}' \
    'struct A{}; template<class T>void f(T,typename T::bad * =nullptr){} void g(){f(A{});}' \
    'struct A{using type=int&;}; template<class T>void f(T,typename T::type *){} void g(){f(A{},nullptr);}' \
    'struct A{}; template<class T>void f(T,decltype(T::bad)){} void g(){f(A{},1);}' \
    'struct A{using type=void;}; template<class T>void f(T,typename T::type){} void g(){f(A{},1);}' \
    'template<class T>void f(T,std::enable_if_t<std::is_integral_v<T>,int> =0){} void g(){f(1.5);}' \
    'struct S{static constexpr int flag=7;}; template<class T>int typed(T*,decltype(T::flag)); template<class T>int typed(T,int); void g(){S s;typed(&s,38);}' \
    'void g(){int n=2; std::forward(n);}' \
    'void g(){std::forward<int&>(42);}' \
    'template<int>struct V{}; int n; V<n == 1> a;' \
    'template<int>struct V{}; V<1 << > a;' \
    'template<void *>struct V{}; V<(void*)1> a;'
do
    printf '#include <utility>\n#include <type_traits>\n%s\n' "$code" >bad.cpp
    (reject_source "$code") || binding_errors=1
done
for compiler in "$tcpp" g++ clang++; do
    set -- -std=c++17
    if test "$compiler" = "$tcpp"; then set -- "$@" -I "$root/libcxx/include"
    else set -- "$@" -pedantic-errors; fi
    status=0
    timeout 15 "$compiler" "$@" "$root/examples/weights/weights.cpp" "$root/examples/weights/main.cpp" -o weighted || status=$?
    if test "$status" = 0; then timeout 5 ./weighted || status=$?; fi
    echo "Mixed pack archive client $compiler exit $status"
    if test "$status" != 0; then binding_errors=1; fi
    status=0
    timeout 15 "$compiler" "$@" "$root/examples/adapters/adapter.cpp" "$root/examples/adapters/main.cpp" -o adapted || status=$?
    if test "$status" = 0; then timeout 5 ./adapted || status=$?; fi
    echo "Dependent explicit instantiation $compiler exit $status"
    if test "$status" != 0; then binding_errors=1; fi
done
for code in \
    'template<class>struct B{}; template<class>struct F{}; template<class T>struct F<B<T>>{}; template<class U>struct F<B<U>>{};' \
    'template<class>struct B{}; template<class>struct F{}; template<class T,class U>struct F<B<T>>{};' \
    'template<class,class>struct P{}; template<class>struct F{}; template<class T>struct F<P<T,int>>{}; template<class T>struct F<P<long,T>>{}; F<P<long,int>> f;' \
    'template<class...>struct L{}; template<class,class>struct P{}; template<class... A>struct X{template<class... B>struct Y{using type=L<P<A,B>...>;};}; X<int>::Y<>::type t;' \
    'template<class...>struct L{}; template<class,class>struct P{}; template<class... A>struct X{template<class... B>struct Y{using type=L<P<A,B>...>;};}; X<>::Y<int>::type t;' \
    'template<class...>struct L{}; template<int,class>struct F; template<class T,class... U>struct F<0,L<T,U...>>{}; F<1,L<int>> x;' \
    'template<class...>struct L{}; template<class T>void f(L<T>){} void g(){L<> x; f(x);}' \
    'template<class...>struct L{}; template<class T>void f(L<T>){} void g(){L<int,long> x; f(x);}' \
    'template<class...>struct L{}; template<class T,class U>void f(L<T,U>){} void g(){L<int> x; f(x);}' \
    'template<class...>struct L{}; template<class T>void f(L<T>,L<T>){} void g(){L<int> x; L<int&> y; f(x,y);}' \
    'template<int I,class... T>struct X{}; X<int,long> x;' \
    'template<int I,class... T>struct X{}; X<1,2> x;' \
    'template<int I,class... T>int f(T...){return I;} int g(){return f(1);}' \
    'struct R{int n;}; void f(R &r){volatile auto &[a]=r; int *p=&a;}' \
    'struct R{int n;}; void f(R &r){const volatile auto &[a]=r; a=2;}' \
    'struct R{int n;}; void f(R &r){volatile auto &&[a]=r;}' \
    'struct R{int n;}; void f(){const volatile auto &[a]=R{1};}' \
    'struct R{int n;}; void f(volatile R &r){auto [a]=r;}' \
    'void f(){const int r[2]={1,2}; auto [a,b]=r; a=0;}' \
    'void f(){volatile int r[2]={1,2}; auto [a,b]=r; int *p=&b;}' \
    'void f(volatile int (&r)[2]){auto &[a,b]=r; int &ref=b;}' \
    'template<class T> int f(T x) -> decltype(x);' \
    'template<class T> auto &f(T x) -> T&;' \
    'template<class T> decltype(auto) f(T x) -> T;' \
    'template<class T> auto f(T x) -> ;' \
    'template<class T> auto f(T x) -> 42;' \
    'template<class T> auto f(T x) -> decltype(T{}.wrong); int main(){return f(1);}' \
    'template<class T> auto f(T *x) -> decltype(x->n); struct S{}; void h(S*s){f(s);}' \
    'template<class T> auto f(T x) -> decltype(x.n) = delete; struct S{int n;}; void h(){f(S{});}' \
    'template<class T> auto f(T x) -> decltype(x); long (*p)(int)=&f<int>;' \
    'template<class T> auto f(T &x) -> decltype((x)); int (*p)(int&)=&f<int>;' \
    'struct A{int n;}; A a=A{42}; static_assert(a.n==42);' \
    'struct A{int n;}; const A a=A{42}; static_assert(a.n==42);' \
    'struct A{int n;}; A a=A{1.5};' \
    'struct A{int n;}; A a=A{1,2};' \
    'struct A{int n;}; const A a=A{42}; void f(){a.n=1;}' \
    'int f(int); int f(char); decltype(f) g;' \
    'struct X; X f(); using T=decltype((f(), 1));' \
    'struct X; X f(); int g(const X &); using T=decltype(g(f()));' \
    'struct X; X f(int); using T=decltype(f());' \
    'struct X; X f(); static_assert(sizeof(f())>0);' \
    'void f(){long n=__null; int *p=n;}'
do
    echo "$code" >bad.cpp
    (reject_source "$code") || binding_errors=1
done
# An undefined factory is valid only because the operand is unevaluated.
for sample in decltype-base decltype-values decltype-lookup; do
    "$tcpp" -std=c++17 -I "$root/libcxx/include" -c "$root/tests/cxx17/$sample.cpp" -o "$sample.o"
    readelf -rW "$sample.o" >relocations
    if grep -E '_Z(6origin|8snapshot|4self|4item|6source)' relocations; then exit 1; fi
done
echo 'No factory relocations from decltype operands OK'
for sample in global-prvalues global-effects trailing-overloads; do
    if ! "$tcpp" -std=c++17 -c "$root/tests/cxx17/$sample.cpp" -o "$sample.o"; then
        binding_errors=1
        continue
    fi
    readelf -SW "$sample.o" >sections
    readelf -rW "$sample.o" >relocations
    if grep -E 'factory|unlinked' relocations; then exit 1; fi
    if test "$sample" = global-prvalues; then
        if grep -F '.init_array' sections; then exit 1; fi
        awk '/^Relocation section/ {data=index($0, ".rela.data")}
             data && /R_X86_64_64/ {print; ++n} END {exit n!=2}' relocations
    elif test "$sample" = global-effects; then
        grep -F '.init_array' sections
    fi
done
echo 'Global prvalue relocations, startup effects and trailing result selection checked'
# CWG 2504 requires skipping the expressions as well as the call.
"$tcpp" -std=c++17 -c "$root/tests/cxx17/inherited-omission.cpp" -o omission.o
readelf -rW omission.o >relocations
if grep -E 'unused_argument|RootC[12]El' relocations; then exit 1; fi
"$tcpp" omission.o -o omission
timeout 5 ./omission
echo 'Omitted virtual base arguments leave no relocations or side effects OK'
for source in visitor-generic lambda-targets; do
    "$tcpp" -std=c++17 -I "$root/libcxx/include" -c "$root/tests/cxx17/$source.cpp" -o "$source.o"
    readelf -rW "$source.o" >relocations
    if grep -E 'unlinked_visitor|unlinked_target' relocations; then exit 1; fi
done
echo 'Unselected generic visitors and callback conversions leave no helper relocations OK'
# Deducing the return type of an unselected overload must not leave a
# relocation to a helper used solely in that body.
"$tcpp" -std=c++17 -c "$root/tests/cxx17/outside-return.cpp" -o result.o
readelf -rW result.o >relocations
if grep -E 'unlinked_result|unlinked_pair' relocations; then exit 1; fi
echo 'Deduced member overloads leave no unselected helper relocations OK'
# Only the final address points belong in .data. Base construction must
# not add duplicate relocations or a dynamic initialization function.
for sample in constant-dispatch constant-layout; do
    "$tcpp" -std=c++17 -c "$root/tests/cxx17/$sample.cpp" -o "$sample.o"
    readelf -SW "$sample.o" >sections
    if grep -F '.init_array' sections; then exit 1; fi
    readelf -rW "$sample.o" >relocations
    expected=4
    if test "$sample" = constant-layout; then expected=6; fi
    awk -v expected="$expected" '
        /^Relocation section/ { data = index($0, ".rela.data") }
        data && /R_X86_64_64/ && /\$vtable/ {
            print
            if (seen[$1]++) exit 1
            ++count
        }
        END { if (count != expected) exit 1 }
    ' relocations || { cat relocations; exit 1; }
    echo "$sample $expected constant vptr relocations without startup code OK"
done
test "$binding_errors" = 0
echo 'Binding cv, incomplete prvalue and null conversion diagnostics OK'

sh "$root/tests/cxx17/forward.sh" "$root" "$tcpp"
for code in \
    'struct X; int f(X x){return 1;}' \
    'struct X; X f(); void g(){f();}' \
    'struct X; using F=X(*)(); void g(F f){f();}' \
    'struct X; struct Y{X item;};' \
    'struct ::Missing *p;' \
    'template<class T>struct A{}; union A<int> *p;' \
    'template<class T>struct Bad{T t;}; static_assert(sizeof(Bad<void>)>0);' \
    'int f(){int v=1;return ::v;}'
do
    echo "$code" >bad.cpp
    reject_source "$code"
done

# Report all deduction paths in one batch, including reference compilers.
failed=0
for sample in deduction-values deduction-pairs deduction-models; do
    for compiler in "$tcpp" g++ clang++; do
        status=0
        set -- -std=c++17
        if test "$compiler" != "$tcpp"; then set -- "$@" -pedantic-errors; fi
        timeout 15 "$compiler" "$@" "$root/tests/cxx17/$sample.cpp" -o deduction || status=$?
        if test "$status" = 0; then timeout 5 ./deduction || status=$?; fi
        echo "CTAD $sample $compiler exit $status"
        if test "$status" != 0; then failed=1; fi
    done
done
test "$failed" = 0
for code in \
    'template<int I,int J> struct A{};template<int N> int f(A<N,N>);int g(A<3,4> a){return f(a);}' \
    'template<int I,int J> struct A{};template<int N> int f(A<N,1>);int g(A<3,4> a){return f(a);}' \
    'template<int I,int J> struct A{};template<int I> struct B{template<int J>B(A<I,J>);};A<1,2> a;B<2> b(a);' \
    'template<int> struct A{};template<int> struct B{};template<template<int> class F> int f(F<3>,F<4>);int g(A<3> a,B<4> b){return f(a,b);}' \
    'template<int> struct A{};template<template<int> class F> int f(F<3>);int g(A<4> a){return f(a);}' \
    'template<class T,int N> struct A{};template<class T,int N> int f(A<T,N>,T);int g(A<long,7> a){return f(a,1);}' \
    'template<int N> struct S{S(int (&a)[N],int (&b)[N]);};int a[2],b[3];S s(a,b);'; do
    echo "$code" >bad.cpp
    reject_source "$code"
done
echo 'Integral and template template deduction diagnostics OK'
cp "$root"/examples/cxx17/* .
"$tcpp" -h >help
grep -Fq -- '-std=c++17' help
grep -Fq -- '-fsyntax-only' help
"$tcpp" -std=c++17 -fsyntax-only main.cpp wide.cpp
test ! -e a.o
test ! -e a.out
# The parent builds the host compiler with its own sanitizer and linker flags.
env -u MAKEFLAGS -u MAKEOVERRIDES -u MFLAGS make -f Makefile CXX="$tcpp"
./demo >actual
grep -Fx 'C++17 integers OK' actual
for mod in main wide; do
    g++ -std=c++17 -pedantic-errors -c "$mod.cpp" -o "host-$mod.o"
done
for app in main.o host-main.o; do
    for lib in wide.o host-wide.o; do
        g++ "$app" "$lib" -o mixed
        ./mixed >reference
        cmp actual reference
    done
done
echo 'static_assert(__cplusplus == 201703L);' >macro.cpp
"$tcpp" -fsyntax-only macro.cpp
for code in 'static_assert(false);' 'static_assert(1 == 2, "bad");' \
    'static_assert(2147483647 + 1);' 'static_assert(1ULL << 64);' \
    'int n; static_assert(n);' 'static_assert(1, 42);' \
    'int x = 08;' 'int x = 0b2;' 'int x = 0x;' "int x = 1''2;" \
    "int x = 0x'4;" 'int x = 12ulL;' 'int x = 3UU;' \
    'int x = 18446744073709551616ULL;' 'int x = 9223372036854775808;'; do
    echo "$code" >bad.cpp
    if "$tcpp" -std=c++17 -fsyntax-only main.cpp bad.cpp 2>log; then exit 1; fi
    grep -Fq '[ERROR]' log
done
if "$tcpp" -std=c++23 -fsyntax-only main.cpp 2>log; then exit 1; fi
if "$tcpp" -fsyntax-only main.cpp -o demo 2>log; then exit 1; fi
./demo >reference
cmp actual reference
unset MAKEFLAGS MAKEOVERRIDES MFLAGS CXXFLAGS LDFLAGS
cmake -G Ninja -S . -B ninja -DCMAKE_CXX_COMPILER="$tcpp"
if ! grep -Fq 'set(CMAKE_CXX_SIZEOF_DATA_PTR "8")' ninja/CMakeFiles/*/CMakeCXXCompiler.cmake; then
    grep -C 8 -E '\[ERROR\]|CMakeCXXCompilerABI.cpp' ninja/CMakeFiles/CMakeConfigureLog.yaml | tail -80 || true
    exit 1
fi
cmake --build ninja --verbose
ctest --test-dir ninja --output-on-failure
./ninja/demo >reference
cmp actual reference
cp "$root/tests/cxx17/unnamed-main.cpp" "$root/tests/cxx17/unnamed-lib.cpp" .
cp "$root/tests/cxx17/tuple-global.cpp" "$root/tests/cxx17/indexed-specialization.cpp" "$root/tests/cxx17/tuple-custom.cpp" .
cp "$root/tests/cxx17/global-bindings.cpp" "$root/tests/cxx17/using-list.cpp" .
cp "$root/tests/cxx17/operator-templates.cpp" "$root/tests/cxx17/constructor-templates.cpp" "$root/tests/cxx17/default-expressions.cpp" .
cp "$root/tests/cxx17/local-classes.cpp" "$root/tests/cxx17/class-deduction.cpp" "$root/tests/cxx17/tuple.cpp" .
for compiler in "$tcpp" g++ clang++; do
    set -- -pedantic-errors
    if test "$compiler" = "$tcpp"; then set -- -I "$root/libcxx/include"; fi
    "$compiler" -std=c++17 "$@" class-deduction.cpp -o class-deduction
    timeout 5 ./class-deduction
    if ! "$compiler" -std=c++17 "$@" tuple.cpp -o tuple; then
        if test "$compiler" = "$tcpp"; then "$compiler" "$@" -E tuple.cpp | nl -ba | tail -100; fi
        exit 1
    fi
    timeout 5 ./tuple
    if ! "$compiler" -std=c++17 "$@" indexed-specialization.cpp -o indexed; then
        if test "$compiler" = "$tcpp"; then "$compiler" "$@" -E indexed-specialization.cpp | nl -ba | tail -100; fi
        exit 1
    fi
    timeout 5 ./indexed
    if ! "$compiler" -std=c++17 "$@" tuple-custom.cpp -o custom; then
        if test "$compiler" = "$tcpp"; then "$compiler" "$@" -E tuple-custom.cpp | nl -ba | tail -90; fi
        exit 1
    fi
    timeout 5 ./custom
    if ! "$compiler" -std=c++17 "$@" tuple-global.cpp -o tuple-global; then
        if test "$compiler" = "$tcpp"; then "$compiler" "$@" -E tuple-global.cpp | nl -ba | tail -60; fi
        exit 1
    fi
    timeout 5 ./tuple-global
    "$compiler" -std=c++17 "$@" -c tuple-global.cpp -o tuple-global.o
    nm -g --defined-only tuple-global.o >tuple-symbols
    grep -Eq ' [BD] _ZN6nested4leftE$' tuple-symbols
    grep -Eq ' [BD] _ZN6nested5rightE$' tuple-symbols
    "$compiler" -std=c++17 "$@" -c unnamed-main.cpp -o unnamed-main.o
    "$compiler" -std=c++17 "$@" -c unnamed-lib.cpp -o unnamed-lib.o
    "$compiler" unnamed-main.o unnamed-lib.o -o unnamed
    timeout 5 ./unnamed
    nm -g --defined-only unnamed-main.o unnamed-lib.o >public-symbols
    if grep -Eq 'GLOBAL__N_1|DC5first6secondE' public-symbols; then
        cat public-symbols >&2
        exit 1
    fi
    # GCC 13 still requires value on a complete tuple_size (CWG 2386).
    if test "$compiler" != g++; then
        "$compiler" -std=c++17 "$@" -DTEST_EMPTY_SIZE tuple-custom.cpp -o empty-size
        timeout 5 ./empty-size
    fi
    "$compiler" -std=c++17 "$@" local-classes.cpp -o local-classes
    timeout 5 ./local-classes
    if ! "$compiler" -std=c++17 "$@" constructor-templates.cpp -o constructor-templates; then
        if test "$compiler" = "$tcpp"; then "$compiler" "$@" -E constructor-templates.cpp | nl -ba; fi
        exit 1
    fi
    timeout 5 ./constructor-templates
    "$compiler" -std=c++17 "$@" operator-templates.cpp -o operator-templates
    timeout 5 ./operator-templates
    "$compiler" -std=c++17 "$@" default-expressions.cpp -o default-expressions
    timeout 5 ./default-expressions
    "$compiler" -std=c++17 "$@" global-bindings.cpp -o global-bindings
    timeout 5 ./global-bindings
    "$compiler" -std=c++17 "$@" using-list.cpp -o using-list
    timeout 5 ./using-list
done
for code in \
    'struct A { int x; }; template<int I> struct std::tuple_element<I,A> {using type = int;};' \
    'struct A { template<int I> int &get(); };' \
    'struct A { template<int I> int &get(); }; template<int I> struct std::tuple_element<I,A> { };' \
    'namespace other {struct B {int x;};} using A = other::B; template<int I> int &get(A &a){return a.x;} template<int I> struct std::tuple_element<I,A> {using type = int;};'
do
    cat >bad.cpp <<EOF
namespace std {template<class> struct tuple_size; template<int,class> struct tuple_element;}
$code
template<> struct std::tuple_size<A> { static const int value = 1; };
void test(A &object) { auto &[x] = object; }
EOF
    reject_source "$code"
done
cat >bad.cpp <<'EOF'
#include <tuple>
struct A {int x; template<unsigned long I> int &get() {return x;}};
template<> struct std::tuple_size<A> {static constexpr unsigned long value = 2;};
template<unsigned long I> struct std::tuple_element<I, A> {using type = int;};
void test(A &a) { auto &[x] = a; }
EOF
reject_source 'tuple_size overrides field count'

# GCC accepts this declaration until use. Require the early TinyCPP
# diagnostic independently, then exercise the expression on all three.
echo 'struct A{}; template<class T> int operator++(A&,long);' >bad.cpp
status=0
timeout 10 "$tcpp" -std=c++17 -fsyntax-only bad.cpp >out 2>log || status=$?
if test "$status" -ne 1 || ! grep -Fq 'postfix operator requires an int parameter' log; then
    cat log >&2
    exit 1
fi
for code in \
    'struct A{}; template<class T> int operator+(A,T,int);' \
    'struct A{}; template<class T> int operator+(A,T=0);' \
    'template<class T> int operator+(int,int);' \
    'struct A{template<class T> static int operator+(T);};' \
    'struct A{template<class T> int operator[](T,T);};' \
    'struct A{}; template<class T> int operator++(A&,long); int f(A &a){return a++;}' \
    'struct A{}; template<class T> int operator+(A,T);template<class T> int operator+(T,A);int f(A a){return a+a;}' \
    'struct A{}; template<class T> int operator+(A,T t){return t.missing;} int f(A a){return a+1;}' \
    'template<class T,class U> struct A{};template<class T,class U> bool operator!=(A<T,U>,A<T,U>);bool f(A<int,int>a,A<int,long>b){return a!=b;}'
do
    echo "$code" >bad.cpp
    reject_source "$code"
done
echo 'C++17 operator template deduction, ordering, lookup and diagnostics OK'

echo 'C++17 custom tuple member, ADL, range, alias and size checks OK'

for code in \
    'template<int,class> struct X; template<int I> struct X<I,int>{}; template<int J> struct X<J,int>{};' \
    'template<int,class> struct X; template<int I> struct X<I,int>{}; template<class T> struct X<1,T>{}; X<1,int> x;' \
    'namespace a = missing;' \
    'namespace a = a;' \
    'namespace a {int i;} namespace b = a::i;' \
    'namespace a {} namespace b = a; namespace b {}' \
    'namespace a {} namespace b = a; namespace c {} namespace b = c;' \
    'namespace a {} namespace b {} namespace b = a;' \
    'namespace A{int x;} using A::x, A::missing;' \
    'namespace A{int x;} namespace B{int x;} using A::x, B::x;' \
    'namespace B{using ::missing;}' \
    'int x; namespace B{int x; using ::x;}' \
    'namespace A{int x;} namespace B{int x; using A::x;}' \
    'namespace A{int x;} void f(){int x; using A::x;}' \
    'namespace A{int x,y;} void f(){{using A::x,A::y;} ++y;}' \
    'namespace [[deprecated]] A::B {}'
do
    echo "$code" >bad.cpp
    reject_source "$code"
done
echo 'C++17 using-declarator lists, re-exports, aliases and block isolation OK'

for code in \
    'int a[2]; auto [x,x]=a;' \
    'int a[2]; int x; auto &[x,y]=a;' \
    'int a[2]; auto &[x,y]=a; int y;' \
    'int a[2]; auto [x]=a;' \
    'struct A{int i;}; A a; const auto &&[x]=a;' \
    'struct A{int i;}; auto &[x]=A{};' \
    'struct A{int i;}; A a; const auto &[x]=a; void f(){++x;}' \
    'int x; long &bad=x;' \
    'int &bad=42;' \
    'extern int &r; constexpr int &bad=r;' \
    'void f(){static int &r=42;}'
do
    echo "$code" >bad.cpp
    reject_source "$code"
done
echo 'Namespace structured bindings, subobject relocations and static references OK'

cp "$root"/tests/cxx17/typeid* .
for compiler in "$tcpp" g++ clang++; do
    set -- -std=c++17
    if test "$compiler" = "$tcpp"; then set -- "$@" -I "$root/libcxx/include"; fi
    "$compiler" "$@" -c typeid-main.cpp -o typeid-main.o
    "$compiler" "$@" -c typeid-lib.cpp -o typeid-lib.o
    "$compiler" typeid-main.o typeid-lib.o -o identity
    timeout 5 ./identity
    if test "$compiler" = "$tcpp"; then
        g++ typeid-lib.o typeid-main.o -o identity-reversed
        timeout 5 ./identity-reversed
    fi
done
for code in 'struct X; int f(){return typeid(X)==typeid(int);}' \
            'template<class>struct B{};template<template<class>class C>struct A{void f(){typeid(C).name();}};template void A<B>::f();' \
            'int f(){return typeid(int[2][])==typeid(int);}' \
            'int f(){return typeid(void[])==typeid(int);}' \
            'int f(){return typeid(int[0])==typeid(int);}' \
            'struct X; int f(){return sizeof(X[3]);}' \
            'int f(){return sizeof(int[]);}' \
            'int f(){auto copy = typeid(int); return 0;}' \
            'int f(){typeid(int)=typeid(int); return 0;}'; do
    printf '#include <typeinfo>\n%s\n' "$code" >bad.cpp
    reject_source "$code"
done
echo 'Cross-unit typeid, static identity, operand evaluation and noncopyable type_info OK'

cp "$root"/tests/cxx17/dynamic* .
for compiler in "$tcpp" g++ clang++; do
    "$compiler" -std=c++17 -c dynamic-main.cpp -o cast-main.o
    "$compiler" -std=c++17 -c dynamic-lib.cpp -o cast-lib.o
    "$compiler" cast-main.o cast-lib.o -o cast
    timeout 5 ./cast || { status=$?; echo "$compiler dynamic_cast returned $status"; exit "$status"; }
    if test "$compiler" = "$tcpp"; then
        g++ cast-lib.o cast-main.o -o cast-reversed
        timeout 5 ./cast-reversed
    fi
done
while IFS= read -r code; do
    echo "$code" >bad.cpp
    reject_source "$code"
done <<'INVALID'
struct A {}; struct B : A {}; B *f(A *p) { return dynamic_cast<B *>(p); }
struct A {}; void *f(A *p) { return dynamic_cast<void *>(p); }
struct A { virtual void f(); }; struct B; B *g(A *p) { return dynamic_cast<B *>(p); }
struct A { virtual void f(); }; A *g(const A *p) { return dynamic_cast<A *>(p); }
struct A {}; struct B : private A {}; A *f(B *p) { return dynamic_cast<A *>(p); }
struct A {}; struct B : A {}; struct C : A {}; struct D : B,C {}; A *f(D *p) { return dynamic_cast<A *>(p); }
struct A { virtual void f(); }; int *g(A *p) { return dynamic_cast<int *>(p); }
struct A {}; struct B : A {}; B &f(A &a) { return dynamic_cast<B &>(a); }
struct A { virtual void f(); }; struct B : A {}; B &f(const A &a) { return dynamic_cast<B &>(a); }
struct A { virtual void f(); }; A &f(A *a) { return dynamic_cast<A &>(a); }
struct A { virtual void f(); }; A &f(A &&a) { return dynamic_cast<A &>(static_cast<A &&>(a)); }
INVALID
cat >failed-ref.cpp <<'EOF'
struct Base { virtual int f() { return 1; } };
struct Derived : Base {};
int main() { Base b; Base &source = b; return dynamic_cast<Derived &>(source).f(); }
EOF
"$tcpp" -std=c++17 failed-ref.cpp -o failed-ref
status=0
timeout 5 ./failed-ref || status=$?
test "$status" -eq 134 || { echo "failed reference returned $status"; exit 1; }
echo 'Cross-unit dynamic_cast, references, private, repeated and ambiguous paths OK'

cp "$root"/tests/cxx17/runtime-members.cpp .
for compiler in "$tcpp" g++ clang++; do
    "$compiler" -std=c++17 runtime-members.cpp -o runtime-members
    timeout 5 ./runtime-members || { status=$?; echo "$compiler runtime-members returned $status"; exit "$status"; }
done
while IFS= read -r code; do
    echo "$code" >bad.cpp
    reject_source "$code"
done <<'INVALID'
struct A { int a = missing(); int f(); };
struct A { int x = f(); void f(); };
struct A { int &r = n; const int n = 1; };
struct A { int x = (A(), 42); };
struct A { int x = 2, y = x < 3, 42; };
struct A { int &r = f(); int f(); };
struct A { int &r{}; };
struct V {}; template<class T> struct A { T x = T(42); A(){} A(T value):x(value){} }; A<V> a;
struct V {}; template<class T> struct A { T x = T(42); A(){} }; template struct A<V>;
struct Point { int x,y; }; void f() { Point p({1,2,3}); }
struct A { struct B { int n = 42; }; void f(B const &b = B()); };
int const const x = 1;
const int const x = 2;
void f(int const *p){ *p = 42; }
struct A { int &r = x; static const int x = 1; };
struct A { int a[2]{1,2,3}; };
struct A { int a[2]{1.5,2}; };
struct B { explicit B(int); }; struct A { B b = {1}; };
struct B { explicit B(int); }; struct A { B b = 1; };
struct B { int a; }; struct A { B b{1,2}; };
INVALID
cat >emit-members.cpp <<'CPP'
extern "C" void used_member();
extern "C" void unused_member();
struct Part { int x; };
template<class T> struct Box {
    T item{};
    Box() { unused_member(); }
    Box(T source) : item(source) { used_member(); }
};
template<class T> struct Plain {
    Plain() { unused_member(); }
    Plain(T) {}
    static void skip() { unused_member(); }
    void run() { used_member(); }
};
int probe() { Plain<int> p(1); p.run(); Box<Part> b{Part{42}}; return b.item.x; }
CPP
for compiler in "$tcpp" g++ clang++; do
    "$compiler" -std=c++17 -c emit-members.cpp -o emit-members.o
    readelf -rW emit-members.o >member-relocs
    grep -wq used_member member-relocs
    if grep -wq unused_member member-relocs; then
        echo "unused constructor or method emitted by $compiler" >&2
        exit 1
    fi
done
echo 'Runtime default members, receiver binding, abstract bases and override order OK'

cp "$root"/tests/cxx17/unions* .
for unit in unions-main unions-lib; do
    if ! "$tcpp" -std=c++17 -I "$root/libcxx/include" -c "$unit.cpp" -o "$unit.o"; then
        nl -ba "$unit.cpp"
        nl -ba unions.h
        exit 1
    fi
    g++ -std=c++17 -pedantic-errors -c "$unit.cpp" -o "gcc-$unit.o"
    clang++ -std=c++17 -pedantic-errors -c "$unit.cpp" -o "clang-$unit.o"
done
for main in unions-main.o gcc-unions-main.o clang-unions-main.o; do
    for lib in unions-lib.o gcc-unions-lib.o clang-unions-lib.o; do
        echo "Checking unions $main $lib"
        g++ "$main" "$lib" -o variants
        timeout 5 ./variants || { status=$?; echo "unions returned $status"; exit "$status"; }
    done
done
"$tcpp" unions-main.o unions-lib.o -o variants
timeout 5 ./variants
# Clang classifies nested anonymous types as an extension. Check that
# separately so the shared ABI matrix retains full pedantic diagnostics.
for compiler in "$tcpp" g++ clang++; do
    set -- -std=c++17
    case "$compiler" in
        g++) set -- "$@" -pedantic-errors ;;
        clang++) set -- "$@" -pedantic-errors -Wno-nested-anon-types ;;
    esac
    "$compiler" "$@" unions-nested.cpp -o nested
    timeout 5 ./nested
done
while IFS= read -r code; do
    echo "Checking invalid nested union $code"
    echo "$code" >bad.cpp
    reject_source "$code" nested
done <<'INVALID'
struct X { union { union { int a; }; }; int a; };
struct X { int a; union { union { int a; }; }; };
struct X { union { union { int a; }; int b; }; X():a(1),b(2){} };
struct X { union { union { int a; int b; }; }; constexpr X():a(1){} }; constexpr X x; static_assert(x.b==1);
struct X { union { union { int a; }; int b; }; constexpr X():a(1){} }; constexpr X x; static_assert(x.b==1);
INVALID
while IFS= read -r code; do
    echo "Checking invalid union $code"
    echo "$code" >bad.cpp
    reject_source "$code"
done <<'INVALID'
union { int n; long m; };
static union { int n; private: long m; };
static union { int n; void f(); };
int n; static union { int n; long m; };
void f(){int n; union { int n; long m; };}
void f(){ {union {int n;}; n=1;} n=2; }
struct X{int n; template<class... T>X(T... t):n(t...){} }; void f(){X bad(1,2);}
union X { int a; int b; }; X x{1,2};
struct A { int n; }; union U { A a; A b; }; constexpr U u{{1}}; static_assert(u.b.n==1);
struct A { int n; }; union U { A a; A b; }; constexpr U u{{1}}; struct X { static constexpr const int &r=u.b.n; }; static_assert(X::r==1);
struct A { int n; constexpr A(int i):n(i){} }; union U { A a; A b; constexpr U():a(1){} }; constexpr U u; static_assert(u.b.n==1);
struct A { A() {} }; union U { A a; int b; }; U u;
struct A { ~A() {} }; union U { A a; int b; }; void f(){U u;}
union X { int a; long b; }; constexpr X x{1}; static_assert(x.b == 1);
union X { int a; int b; }; constexpr X x{2}; static_assert(x.b == 2);
union X { int a; long b; X():a(1),b(2){} };
union X { int a = 1; int b = 2; };
union X { virtual void f(); };
union X { int &r; };
extern int &r; int *r;
extern int &r; extern const int &r;
struct X { inline static int &r; };
struct X { static int &r; }; int &X::r;
struct X { static int &r; }; int *X::r;
int n; struct X { static int *r; }; int &X::r=n;
int n; struct X { static int &r; }; int &X::r=n; int &X::r=n;
int n; struct X { static int &r=n; };
int n; struct X { static const int &r; }; int &X::r=n;
struct X { static const int &r; }; void f(){X::r=1;}
int n; struct X { static constexpr int &r=n; }; static_assert(X::r==0);
const int n=1; struct X { inline static int &r=n; };
struct A { int n:4; }; A a; struct X { inline static int &r=a.n; };
int n; class X { inline static int &r=n; }; int &q=X::r;
union U { int a; int b; }; constexpr U u{1}; struct X { static constexpr const int &r=u.b; }; static_assert(X::r==1);
union X {}; struct D : X {};
struct B {}; union X : B {};
union X; struct X { int a; };
union X { int a; }; void f(X &u) { auto &[a] = u; }
union X { int a; int b; constexpr X() {} };
struct X { union { int a; long b; }; X():a(1),b(2){} };
struct X { union { int a; int b; }; int a; };
struct X { int b; union { int a; int b; }; };
struct X { union { int a; private: int b; }; };
struct X { union { int a; void f(); }; };
struct X { union { int a; long b; }; }; void f(X &x){auto &[v]=x;}
struct X { union { int a; int b; }; constexpr X():a(3){} }; constexpr X x; static_assert(x.b==3);
template<class T> union Data; template<class T> struct Data { T value; };
INVALID
cp "$root"/tests/cxx17/bitfields* .
clang++ -std=c++17 -pedantic-errors -fsyntax-only bitfields-conditional.cpp
clang++ -std=c++17 -pedantic-errors -fsyntax-only bitfields-chain.cpp
timeout 5 "$tcpp" -std=c++17 -run bitfields-chain.cpp
for compiler in "$tcpp" g++; do
    "$compiler" -std=c++17 bitfields-conditional.cpp -o conditional
    timeout 5 ./conditional || { status=$?; echo "$compiler bit-field conditional returned $status"; exit "$status"; }
done
for unit in bitfields-main bitfields-lib; do
    if ! "$tcpp" -std=c++17 -c "$unit.cpp" -o "$unit.o"; then
        nl -ba "$unit.cpp"
        nl -ba bitfields.h
        exit 1
    fi
    g++ -std=c++17 -pedantic-errors -c "$unit.cpp" -o "gcc-$unit.o"
    clang++ -std=c++17 -pedantic-errors -c "$unit.cpp" -o "clang-$unit.o"
done
for main in bitfields-main.o gcc-bitfields-main.o clang-bitfields-main.o; do
    for lib in bitfields-lib.o gcc-bitfields-lib.o clang-bitfields-lib.o; do
        echo "Checking bit-fields $main $lib"
        g++ "$main" "$lib" -o fields
        timeout 5 ./fields || { status=$?; echo "bit-fields returned $status"; exit "$status"; }
    done
done
"$tcpp" bitfields-main.o bitfields-lib.o -o fields
timeout 5 ./fields
while IFS= read -r code; do
    echo "Checking invalid bit-field $code"
    echo "$code" >bad.cpp
    reject_source "$code"
done <<'INVALID'
struct X { int x : -1; };
struct X { int x : 0; };
int n; struct X { unsigned x : n; };
struct X { float x : 4; };
struct X { static int x : 3; };
struct X { int x : 4; }; int *p = &X{}.x;
struct X { int x : 4; }; auto p = &X::x;
struct X { int x : 4; }; int f(X &x) { return sizeof(x.x); }
struct X { int x : 4; }; void f(const X &x) { x.x = 1; }
struct X { int x : 4; }; void f(X &x) { int &r = x.x; }
struct X { int x : 4; }; int *f(X &x) { return &x.x; }
struct X { int x : 4; }; int *f(X &x) { return &(++x.x); }
struct X { int x : 4; }; void f(X &x) { auto &[a] = x; int *p = &a; }
struct X { int x : 4; }; void f(X &x) { int &v = reinterpret_cast<int &>(x.x); }
INVALID
cp "$root"/tests/cxx17/virtual* .
for host in "$tcpp" g++ clang++; do
    set -- -pedantic-errors
    if test "$host" = "$tcpp"; then set -- -I "$root/include" -I "$root/libcxx/include"; fi
    echo "Checking explicit destructor calls with $host"
    "$host" -std=c++17 "$@" virtual-destroy.cpp -o destroy ||
        { nl -ba virtual-destroy.cpp; exit 1; }
    timeout 5 ./destroy || { status=$?; echo "destroy returned $status"; exit "$status"; }
done
echo 'Explicit destruction, qualified lookup and placement reuse OK'
while IFS= read -r code; do
    echo "Checking invalid destructor call $code"
    echo "$code" >bad.cpp
    reject_source "$code"
done <<'INVALID'
struct A {}; struct B {}; void f(A *a) { a->~B(); }
struct A {}; void f(A *a) { a->~A(1); }
struct A {}; void f(A *a) { a->~A; }
class A { ~A() {} }; void f(A *a) { a->~A(); }
struct A { ~A() = delete; }; void f(A *a) { a->~A(); }
using Number = long; void f(int *p) { p->~Number(); }
struct A {}; struct B : private A {}; void f(B *p) { p->A::~A(); }
struct A { void f(); }; struct B : private A {}; struct C : B { void g(){ B::A::f(); } };
INVALID
for unit in virtual-base-main virtual-base-lib; do
    "$tcpp" -std=c++17 -I "$root/libcxx/include" -c "$unit.cpp" -o "$unit.o" ||
        { nl -ba "$unit.cpp"; nl -ba virtual-base.h; exit 1; }
done
for host in "$tcpp" g++ clang++; do
    echo "Checking virtual bases with $host"
    if test "$host" = "$tcpp"; then
        "$host" virtual-base-main.o virtual-base-lib.o -o shared
        timeout 5 ./shared || { status=$?; echo "shared returned $status"; exit "$status"; }
        "$host" virtual-base-lib.o virtual-base-main.o -o shared
    else
        "$host" -std=c++17 -pedantic-errors virtual-base-main.cpp virtual-base-lib.cpp -o shared
    fi
    timeout 5 ./shared || { status=$?; echo "shared returned $status"; exit "$status"; }
done
echo 'Virtual diamond, construction dispatch, covariant results and shared RTTI OK'
while IFS= read -r code; do
    echo "Checking invalid virtual base $code"
    echo "$code" >bad.cpp
    reject_source "$code"
done <<'INVALID'
struct A { virtual void f(); }; struct B : virtual A { void f(); }; struct C : virtual A { void f(); }; struct D : B,C {};
struct A {}; struct B : virtual A {}; B *down(A *p) { return static_cast<B *>(p); }
struct A {}; struct B : virtual A {}; B &down(A &p) { return static_cast<B &>(p); }
struct A {}; struct B : virtual A {}; B *down(A *p) { return (B *)p; }
struct A { void f(); }; struct B : virtual A {}; void (B::*p)() = &A::f;
struct A {}; struct B : virtual A {}; struct C : B {}; C *down(B *p) { return dynamic_cast<C *>(p); }
struct A {}; struct B : virtual A { constexpr B() {} };
struct A {}; struct B : private virtual A {}; A *up(B *p) { return p; }
struct A {}; struct B : virtual A, virtual A {};
struct A {}; struct B : virtual A {}; struct C : A {}; struct D : B, C {}; A *up(D *p) { return p; }
INVALID
"$tcpp" -std=c++17 -I "$root/libcxx/include" virtual-delete.cpp -o lifetime
timeout 5 ./lifetime
for host in g++ clang++; do
    "$host" -std=c++17 -pedantic-errors virtual-delete.cpp -o lifetime
    timeout 5 ./lifetime
done
echo 'Virtual destruction, implicit overrides, array and null delete OK'
for unit in virtual-main virtual-lib; do
    if ! "$tcpp" -std=c++17 -I "$root/libcxx/include" -c "$unit.cpp" -o "$unit.o"; then
        nl -ba "$unit.cpp"
        nl -ba virtual.h
        exit 1
    fi
    g++ -std=c++17 -pedantic-errors -fno-rtti -fno-exceptions -c "$unit.cpp" -o "gcc-$unit.o"
    clang++ -std=c++17 -pedantic-errors -fno-rtti -fno-exceptions -c "$unit.cpp" -o "clang-$unit.o"
done
for main in virtual-main.o gcc-virtual-main.o clang-virtual-main.o; do
    for lib in virtual-lib.o gcc-virtual-lib.o clang-virtual-lib.o; do
        echo "Checking virtual dispatch $main $lib"
        g++ "$main" "$lib" -o dispatch
        timeout 5 ./dispatch || { status=$?; echo "dispatch returned $status"; exit "$status"; }
    done
done
"$tcpp" virtual-main.o virtual-lib.o -o dispatch
timeout 5 ./dispatch
while IFS= read -r code; do
    echo "$code" >bad.cpp
    reject_source "$code"
done <<'INVALID'
struct L { virtual int f(); }; struct R { virtual int g() = 0; }; struct D : L, R {}; D d;
struct L { virtual int f(); }; struct R { virtual int f() final; }; struct D : L, R { int f(); };
struct L { virtual int f(); }; struct R { virtual int f() noexcept; }; struct D : L, R { int f(); };
struct L { virtual int f(); }; struct R { virtual long f(); }; struct D : L, R { int f(); };
struct L { virtual int f(); }; struct R { virtual ~R() final {} }; struct D : L, R {};
struct A { virtual int f() = 0; }; A a;
struct A { virtual int f() = 0; }; struct B : A {}; void g(){B b;}
struct A { virtual void f() = 0; }; void g(){new A;}
struct A { virtual void f() = 0; }; struct B { A a; };
struct A { virtual void f() = 0; }; void g(A a){}
struct A { virtual int f() const; }; struct B : A { int f() override; };
struct A { virtual int f(int); }; struct B : A { int f(long) override; };
struct A { virtual int f() final; }; struct B : A { int f(); };
struct A final {}; struct B : A {};
struct A { int f() final; };
struct A { int f() = 0; };
struct A { virtual int f() noexcept; }; struct B : A { int f(); };
struct A { virtual int f(); }; struct B : A { long f(); };
struct A { virtual int f(); }; struct B : A { static int f(); };
struct A { virtual ~A() final {} }; struct B : A {};
struct A { ~A() {} }; struct B : A { ~B() override {} };
struct A { virtual ~A() noexcept {} }; struct B : A { ~B() noexcept(false) {} };
struct A { virtual A* f(); }; struct B : A { const B* f(); };
struct A { virtual A* f(); }; struct B : A { B& f(); };
struct A { virtual A& f(); }; struct B : A { B&& f(); };
struct A { virtual A** f(); }; struct B : A { B** f(); };
struct X {}; struct Y : private X {}; struct A { virtual X* f(); }; struct B : A { Y* f(); };
struct X {}; struct Y; struct A { virtual X* f(); }; struct B : A { Y* f(); };
struct X {}; struct L : X {}; struct R : X {}; struct Y : L,R {}; struct A { virtual X* f(); }; struct B : A { Y* f(); };
struct X {}; struct L { int n; }; struct Y : L, private X {}; struct A { virtual X& f(); }; struct B : A { Y& f(); };
template<class T> struct A final {}; struct B : A<int> {};
struct A { virtual void f(); }; struct B : A { void f() = delete; };
struct A { virtual void f() = delete; }; struct B : A { void f(); };
struct A { virtual int n; };
struct A { virtual A(); };
struct A { static virtual void f(); };
struct A { virtual int f(); int n; }; A a{42};
INVALID
echo 'Single and multiple inheritance, covariant returns, lifetime and invalid overrides OK'

cp "$root"/tests/cxx17/template-references.cpp .
for compiler in "$tcpp" g++ clang++; do
    set -- -std=c++17
    if test "$compiler" = "$tcpp"; then set -- "$@" -I "$root/libcxx/include"; fi
    if ! "$compiler" "$@" template-references.cpp -o reference-args; then
        nl -ba template-references.cpp
        exit 1
    fi
    timeout 5 ./reference-args
done
# Clang can reject the writable reference in a decltype(auto) pack.
# Keep the divergence local to this one file and require both runtime reads.
cp "$root"/tests/cxx17/decltype-pack.cpp .
for compiler in "$tcpp" g++ clang++; do
    status=0
    timeout 10 "$compiler" -std=c++17 decltype-pack.cpp -o mixed-pack 2>log || status=$?
    if test "$compiler" = clang++ && test "$status" = 1 &&
       test "$(grep -c 'error:' log)" = 1 &&
       grep -Fq "error: no matching function for call to 'exact_sum'" log &&
       grep -Fq 'non-type template argument is not a constant expression' log; then
        echo 'Clang rejects the mutable reference in the decltype(auto) pack'
        continue
    fi
    if test "$status" != 0; then cat log >&2; exit 1; fi
    timeout 5 ./mixed-pack
done
for code in 'struct A { decltype(auto) &f(); };' \
            'struct A { decltype(auto) f(int &x) { if (x) return (x); return 1; } };' \
            'int n; template<decltype(auto)> struct A{}; A<n> a;' \
            'template<decltype(auto)> struct A{}; void f(){int n; A<(n)> a;}' \
            'struct S {int i;}; S s; template<decltype(auto)> struct A{}; A<(s.i)> a;' \
            'int f(int); template<int (&F)(int) noexcept> struct X{}; X<f> x;' \
            'int f(int); template<int (&F)(long)> struct X{}; X<f> x;' \
            'int f(int); template<auto &F> struct X{}; X<&f> x;' \
            'struct A { template<class T> static int operator()(T); };' \
            'struct A { template<class T> int operator()(T) &; }; int n=A{}(1);' \
            'struct A { template<class T> int operator()(T); }; void f(const A &a){a(0);}' \
            'auto &f(){return 42;}' 'auto &f(){return;}' 'auto &f(){}' \
            'int n; const auto &f(){return n;} void g(){++f();}' \
            'template<int &> struct X{}; const int n=1; X<n> x;' \
            'template<const auto &> struct X{}; X<42> x;' \
            'template<auto &> struct X{}; void f(){int n; X<n> x;}' \
            'template<const auto &> struct X{}; X<"abc"> x;' \
            'template<int &> struct X{}; long n; X<n> x;' \
            'template<const int &> struct X{}; struct S{int n;}; S s; X<s.n> x;' \
            'template<int &> struct X; template<int> struct X{};'; do
    printf '%s\n' "$code" >bad.cpp
    reject_source "$code"
done
echo 'Object and function references, decltype(auto) arguments and mixed packs OK'

cp "$root"/tests/cxx17/function-specializations.cpp .
for compiler in "$tcpp" g++ clang++; do
    if ! "$compiler" -std=c++17 function-specializations.cpp -o specializations; then
        nl -ba function-specializations.cpp
        exit 1
    fi
    timeout 5 ./specializations
done
for code in 'template<class T> int f(T,T); template<> int f(int,long);' \
            'template<class T> int f(T*); template<> int f(int);' \
            'template<class T> int f(T) noexcept; template<> int f(int);' \
            'template<class T> int f(T*,T); template<class T> int f(T,T*); template<> int f(int,int);' \
            'template<class T> int f(T,int); template<class U> int f(int,U); template<> int f(int,int);'; do
    printf '%s\n' "$code" >bad.cpp
    reject_source "$code"
done
echo 'Function specialization deduction, pointer ordering and exact signatures OK'

cp "$root"/tests/cxx17/literals-*.cpp "$root"/tests/cxx17/literals.h .
for unit in literals-main literals-lib; do
    if ! "$tcpp" -std=c++17 -c "$unit.cpp" -o "$unit.o"; then
        nl -ba "$unit.cpp"
        exit 1
    fi
done
nm literals-lib.o | grep -E ' T _Zli2_wPKc$'
"$tcpp" -E literals-main.cpp >literals-pre.cpp
"$tcpp" -c literals-pre.cpp -o literals-pre.o
cmp literals-main.o literals-pre.o
"$tcpp" literals-main.o literals-lib.o -o literals
timeout 5 ./literals
for host in g++ clang++; do
    "$host" -std=c++17 -pedantic-errors -c literals-main.cpp -o host-literals-main.o
    "$host" -std=c++17 -pedantic-errors -c literals-lib.cpp -o host-literals-lib.o
    for objects in 'host-literals-main.o literals-lib.o' 'literals-main.o host-literals-lib.o' \
                   'host-literals-main.o host-literals-lib.o' 'literals-main.o literals-lib.o'; do
        "$host" $objects -o literals
        timeout 5 ./literals
    done
done
for code in 'template<int N> int f(); template<> double f<3>();' \
            'template<class T> T pick(T); template<> int pick<int>(long);' \
            'template<int N> int f(){return N;} int x=f<1>(); template<> int f<1>(){return 0;}' \
            'template<int N> int f(); template<> int f<1>(){return 1;} template<> int f<1>(){return 2;}' \
            'template<int... N> int operator"" _x();' \
            'template<char... C> int operator"" _x(unsigned long long);' \
            'template<char... C> int operator"" _x(); int n = "a"_x;' \
            'int unsigned signed v;' 'long long long v;' 'int short long v;' 'char int v;' \
            'int operator"" _x(int);' 'int operator"" _x(const char *, int);' \
            'int operator"" _x(char *);' 'struct A { int operator"" _x(char); };' \
            'int operator"" _x(char, ...);' 'int operator"" _x(unsigned long long = 0);' \
            'int operator"" _x(char); int n = 1_x;' 'int n = 1_missing;' \
            'int operator"" _x(const char *, unsigned long); int n = u"abc"_x;' \
            'int operator"" _x(unsigned long long); int n = 1u_x;' \
            'int operator"" _x(const char *, unsigned long); int n = "a"_x "b"_y;'; do
    printf '%s\n' "$code" >bad.cpp
    reject_source "$code"
done
echo 'User-defined literals, exact lookup, spelling, concatenation and mixed Itanium ABI OK'

cp "$root"/tests/cxx17/unicode-*.cpp "$root"/tests/cxx17/unicode.h .
for unit in unicode-main unicode-lib; do
    if ! "$tcpp" -std=c++17 -I "$root/libcxx/include" -c "$unit.cpp" -o "$unit.o"; then
        nl -ba "$unit.cpp"
        exit 1
    fi
done
"$tcpp" unicode-main.o unicode-lib.o -o unicode
timeout 5 ./unicode
for host in g++ clang++; do
    "$host" -std=c++17 -pedantic-errors -c unicode-main.cpp -o host-unicode-main.o
    "$host" -std=c++17 -pedantic-errors -c unicode-lib.cpp -o host-unicode-lib.o
    for objects in 'host-unicode-main.o unicode-lib.o' 'unicode-main.o host-unicode-lib.o' \
                   'host-unicode-main.o host-unicode-lib.o' 'unicode-main.o unicode-lib.o'; do
        "$host" $objects -o unicode
        timeout 5 ./unicode
    done
done
for code in 'char16_t s[] = U"abc";' 'char32_t s[] = u"abc";' 'wchar_t s[] = "abc";' \
            'char16_t s[2] = u"🙂";' 'auto p = u"a" U"b";' 'auto p = L"x" u8"y";' \
            'auto p = u"\udf00";' 'const char32_t *p = L"x";' \
            'static_assert(u"x"[2] == 0);' 'char16_t x{65536};' 'char32_t x{-1};'; do
    echo "$code" >bad.cpp
    reject_source "$code"
done
echo 'Distinct Unicode character types, code units, promotions and mixed Itanium ABI OK'

cp "$root"/tests/cxx17/alignment-*.cpp "$root"/tests/cxx17/alignment.h .
"$tcpp" -std=c++17 -c alignment-lib.cpp -o aligned.o
"$tcpp" -std=c++17 -c alignment-main.cpp -o observe.o
readelf -SW aligned.o | grep -E '[[:space:]]\.data[[:space:]].*[[:space:]]4096$'
for linker in "$tcpp" g++ clang++; do
    "$linker" observe.o aligned.o -o aligned
    timeout 5 ./aligned
done
for host in g++ clang++; do
    "$host" -std=c++17 -pedantic-errors -c alignment-main.cpp -o host-observe.o
    "$host" -std=c++17 -pedantic-errors -c alignment-lib.cpp -o host-aligned.o
    for objects in 'host-observe.o aligned.o' 'observe.o host-aligned.o' 'host-observe.o host-aligned.o'; do
        "$host" $objects -o aligned
        timeout 5 ./aligned
    done
done
for code in 'alignas(1) int x;' 'alignas(8192) char x;' \
    'struct alignas(8192) S{int n;};' 'struct S{alignas(8192) int n;};' \
    'struct S{alignas(1) static int x;};' \
    'struct S{alignas(32) static int x;}; alignas(64) int S::x;' \
    'struct S{alignas(64) static int x;}; int S::x;' \
    'struct S{alignas(32) static int f();};' \
    'struct S{char __attribute__((aligned(3))) x;};' \
    'alignas(64) extern int x; alignas(16) int x;' \
    'alignas(64) extern int x; int x;' 'int x; alignas(64) extern int x;' \
    'template<class...T> struct S{alignas(int...) char c;}; S<> x;' \
    'struct alignas(1) S{int x;};' 'struct S{alignas(1) long x;};' \
    'struct alignas(8) S; struct alignas(16) S{int x;};' \
    'struct alignas(16) S; struct S{int x;};' 'struct S{alignas(8) int f();};' \
    'void f(){alignas(1) static long x;}'; do
    echo "$code" >bad.cpp
    if "$tcpp" -std=c++17 -fsyntax-only bad.cpp 2>log; then exit 1; fi
    grep -Fq 'alignment' log
done
for type in 'Matrix<int>::RowType<>' 'Matrix<>::RowType<int>' 'Matrix<char,short>::RowType<int>'; do
    printf '#include "alignment.h"\n%s value;\n' "$type" >bad.cpp
    reject_source "$type"
done
echo 'ELF data alignment, static storage and cross-compiler address checks OK'
for compiler in "$tcpp" clang++ g++; do
    "$compiler" -std=c++17 alignment-pack.cpp -o alignment-pack
    result=0
    timeout 5 ./alignment-pack || result=$?
    if test "$compiler" = g++ && test "$result" = 44; then
        echo 'G++ reference difference: alignment packs with a weaker final type produced 4/4 instead of 8/16'
    elif test "$result" -ne 0; then
        echo "Unexpected alignment pack result $result with $compiler" >&2
        exit 1
    else
        echo "Strongest alignment in non-monotone type packs: 8/16 with $compiler"
    fi
done

for code in \
    'int bad(int &n = 42);' \
    'struct A{}; struct B{}; int bad(const A &a=B());' \
    'struct A{template<class U> A(U);}; template<class T> A::A(T *){}' \
    'struct A{template<class U> explicit A(U);}; template<class U> A::A(U){} A a=1;' \
    'struct A{template<class U> A(U);}; template<class U> A::A(U)=delete;'
do
    echo "$code" >bad.cpp
    reject_source "$code"
done
echo 'Runtime defaults, temporary destruction and out-of-class constructor templates OK'
for code in \
    'struct S{template<class T> explicit S(T){}}; S s=1;' \
    'struct S{template<class T> explicit S(T){}}; S s={1};' \
    'struct S{template<class T> S(T)=delete;}; S s(1);' \
    'class S{template<class T> S(T){}}; S s(1);' \
    'struct S{template<class T> S(T,T){}}; S s(1,2L);' \
    'struct S{template<class T> S(T){}}; S s;' \
    'struct S{template<class T> S(T){} template<class U> S(U){}};' \
    'struct S{template<class T> S(T){} template<class U> S(U&){} }; int x; S s(x);' \
    'template<class T>struct S{template<class U> S(T&&,U){}}; int x; S s(x,2);' \
    'template<class T>struct S{template<class U> S(U){}}; S s(42);'
do
    echo "$code" >bad.cpp
    reject_source "$code"
done
echo 'Constructor template deduction, overload selection, access and lifecycle OK'
for code in \
    'int n; void f(int n){struct X{int get(){return n;}};}' \
    'void f(){struct X{static int value;};}' \
    'void f(){struct X{template<class T> int get(T t){return t;}};}'
do
    echo "$code" >bad.cpp
    reject_source "$code"
done
echo 'Local class methods, lifetime, scope isolation and distinct specializations OK'
echo 'Tuple construction, indexing, references and structured bindings OK'
for code in \
    'using Ref=int&; struct D{Ref *p;};' \
    'using Ref=int&; struct D{Ref value;}; int f(){D d{3};return d.value;}' \
    'template<class T> struct A{T n;}; A a{1};' \
    'template<class T> struct A{A(T,T);}; A a(1,2L);' \
    'template<class T> struct A{explicit A(T);}; A a=1;' \
    'template<class T> struct A{explicit A(T);}; A a={1};' \
    'template<class T> struct A{A(T&);}; A a(1);' \
    'template<class T> struct A{A(T&&);}; int x; A a(x);' \
    'template<class T=int> struct A{}; A a();' \
    'template<class T> struct A{A(T);}; A a;' \
    'template<class T> struct A{}; template<class U> A(U);' \
    'template<class T> struct A{}; template<class U> A(U)->A<U>{}' \
    'template<class T> struct A{}; template<class U> A(U)->int;' \
    'template<class T> struct A{}; template<class U> A(U)->A<U>; template<class V> A(V)->A<V>;' \
    'template<class T> struct A{}; struct D:A<int>,A<long>{}; D d; A a(d);'
do
    echo "$code" >bad.cpp
    reject_source "$code"
done
for code in \
    'A a{1,2L};' \
    'A<int> a{1.5,2.5};' \
    'A a{};'
do
    printf '%s\n' '#include <initializer_list>' \
        'template<class T> struct A{A(std::initializer_list<T>);};' "$code" >bad.cpp
    reject_source "$code"
done
echo 'C++17 class template deduction, list preference, defaults, copy candidates, written guides and single evaluation OK'

cp "$root/tests/cxx17/deduction.cpp" .
for compiler in "$tcpp" g++ clang++; do
    "$compiler" -std=c++17 deduction.cpp -o deduction
    ./deduction
done
for code in 'auto x;' 'auto x = x;' 'auto x = 1, y = 2LL;' \
    'int &x = 2;' 'int x=0; long &a=x;' 'const int a=1; auto &b=a; b++;' \
    'int x=2; constexpr int k=x;' 'constexpr auto a=1; a=2;' \
    'int n=1; if constexpr(n) return 2;' 'if(auto i=1;i){} return i;' \
    'if(auto i=1;i){int i=2;}' 'int x=1; static_cast<int *>(x);' \
    'switch(1U){case -1: break;}' 'switch(1){case 4294967296LL: break;}' \
    'switch(1LL){case 0xffffffffffffffffULL: break;}'; do
    echo "int main(){ $code }" >bad.cpp
    for compiler in "$tcpp" g++ clang++; do
        if "$compiler" -std=c++17 -fsyntax-only bad.cpp >out 2>log; then
            echo "unexpected acceptance by $compiler of $code" >&2
            exit 1
        fi
    done
done
echo 'C++17 deduction, references, constants, selection and wide dispatch OK'
cp "$root/tests/cxx17/range.cpp" .
for compiler in "$tcpp" g++ clang++; do
    "$compiler" -std=c++17 range.cpp -o range
    timeout 5 ./range
done
for code in 'auto [a] = v;' 'auto [a,b,c] = v;' 'auto [a,a] = v;' \
    'const auto &[a,b] = v; a=1;' 'auto [a,b] = v[0];' \
    'for (auto x : v[0]){}' 'for (auto &x : v){int x;}' \
    'for (auto x : v){} return x;' 'for (const auto &x : v) ++x;'; do
    echo "int main(){ int v[2]={}; $code }" >bad.cpp
    for compiler in "$tcpp" g++ clang++; do
        if "$compiler" -std=c++17 -fsyntax-only bad.cpp >out 2>log; then
            echo "unexpected acceptance by $compiler of $code" >&2
            exit 1
        fi
    done
done
for code in 'alignas(3) int n;' 'alignas(-8) char c;' 'int n=8; alignas(n) int x;' \
    'int x=alignof(1);' 'int x=alignof(void);' 'int x=alignof(int[2][]);' \
    'alignas(void) int n;'; do
    echo "int main(){ $code }" >bad.cpp
    reject_source "$code"
done
# GCC accepts alignment on a local function declaration as an extension.
for code in 'alignas(16) int f();' 'alignas(1) int n;' 'alignas(8192) char c;' '__attribute__((aligned(3))) int n;' 'alignas(2) auto [a,b] = v;'; do
    echo "int main(){int v[2]={}; $code }" >bad.cpp
    if "$tcpp" -std=c++17 -fsyntax-only bad.cpp 2>log; then exit 1; fi
    grep -Fq 'alignment' log
done
echo 'Array range loops, structured bindings and local object alignment OK'

# Both generators must consume actual header dependencies. Change only the
# library source's transitive include, then verify what was rebuilt and run it.
grep -Fx 'main.o: main.cpp wide.h' main.d
grep -Fx 'wide.h:' wide.d
printf '#define EXTRA 0\n' >extra.h
printf '#include "extra.h"\n' >wrapper.h
sed -i '1i#include "wrapper.h"' wide.cpp
sed -i 's/return (prefix/return EXTRA + (prefix/' wide.cpp
make CXX="$tcpp"
cmake --build ninja --verbose
./demo >reference
cmp actual reference
./ninja/demo >reference
cmp actual reference
ninja -C ninja -t deps >deps
grep -F 'extra.h' deps
make -q CXX="$tcpp"
ninja -C ninja -n | grep -F 'no work to do'
printf '#define EXTRA 1\n' >extra.h
make CXX="$tcpp" >make-log
cmake --build ninja --verbose >ninja-log
for log in make-log ninja-log; do
    grep -F 'wide.cpp' "$log"
    if grep -F ' -c ' "$log" | grep -F main.cpp; then exit 1; fi
done
for executable in ./demo ./ninja/demo; do
    status=0
    "$executable" || status=$?
    test "$status" -eq 1
done
printf '#define EXTRA 0\n' >extra.h
make CXX="$tcpp"
cmake --build ninja
./demo >reference
cmp actual reference
./ninja/demo >reference
cmp actual reference
echo 'Make and Ninja transitive header updates OK'
# Both translation units instantiate the same specialization. Changing the
# fold seed must rebuild the client and the static library, then relink.
cp wide.h original-wide.h
sed -i 's/(0ULL + \.\.\./(1ULL + .../' wide.h
make CXX="$tcpp" >make-log
cmake --build ninja --verbose >ninja-log
for log in make-log ninja-log; do
    grep -F ' -c ' "$log" | grep -F main.cpp
    grep -F ' -c ' "$log" | grep -F wide.cpp
done
for executable in ./demo ./ninja/demo; do
    status=0
    "$executable" || status=$?
    test "$status" -eq 5
done
cp original-wide.h wide.h
make CXX="$tcpp"
cmake --build ninja
./demo >reference
cmp actual reference
ctest --test-dir ninja --output-on-failure
echo 'Shared variadic header rebuild and static library relink OK'
CMAKE_NINJA_FORCE_RESPONSE_FILE=1 cmake -G Ninja -S . -B forced -DCMAKE_CXX_COMPILER="$tcpp"
ninja -C forced -d keeprsp -v >forced-log
grep -F '@' forced-log | grep -F '.rsp'
test -n "$(find forced -name '*.rsp' -print -quit)"
ctest --test-dir forced --output-on-failure
cmp ninja/demo forced/demo
echo 'Forced Ninja response files and identical executable OK'

mkdir 'with space'
printf '#define N 42\n' >'with space/price$#.h'
printf '#include "with space/price$#.h"\nint main(){return N-42;}\n' >'my file.cpp'
"$tcpp" -c 'my file.cpp' -MMD -MP -o 'my file.o' -d 2>log
grep -F 'wrote dependencies' log
make -q -f 'my file.d' 'my file.o'
"$tcpp" -c main.cpp -MD -MFcustom.dep -MTtarget -o app.o
grep -Fx 'target: main.cpp wide.h' custom.dep
cp wide.h safe
cp app.o original
cp custom.dep original.dep
ln wide.h alias.h
for bad in 'wide.h' 'alias.h' 'main.cpp' './app.o' 'missing/nofile'; do
    if "$tcpp" -c main.cpp -o app.o -MD -MF "$bad" 2>log; then exit 1; fi
    grep -Fq '[ERROR]' log
    cmp app.o original
    cmp safe wide.h
    cmp safe alias.h
done
if "$tcpp" -c main.cpp -o wide.h 2>log; then exit 1; fi
if "$tcpp" -c main.cpp -MF custom.dep 2>log; then exit 1; fi
if "$tcpp" -c bad.cpp -o app.o -MD -MF custom.dep 2>log; then exit 1; fi
cmp original.dep custom.dep
cmp app.o original
cmp safe wide.h
# Scan before semantic analysis. Both reference compilers must report the
# same transitive prerequisites without reading their system header trees.
mkdir scan
printf '#define VALUE 42\n' >scan/leaf.h
printf '#if ENABLE\n#include "leaf.h"\n#endif\n' >scan/top.h
printf '#include "top.h"\nthis is deliberately invalid C++\n' >scan/unit.cpp
"$tcpp" -M -DENABLE scan/unit.cpp >scan.d
grep -Fx 'unit.o: scan/unit.cpp scan/top.h scan/leaf.h' scan.d
test ! -e unit.o
test ! -e scan/unit.o
for compiler in g++ clang++; do
    "$compiler" -std=c++17 -MM -nostdinc -DENABLE scan/unit.cpp >reference.d
    cmp scan.d reference.d
done
"$tcpp" -E -MM -DENABLE -o named.d scan/unit.cpp
cmp scan.d named.d
"$tcpp" -MM -DENABLE -MF - scan/unit.cpp >stream.d
cmp scan.d stream.d
"$tcpp" -MM -DENABLE -UENABLE scan/unit.cpp | grep -Fx 'unit.o: scan/unit.cpp scan/top.h'
"$tcpp" -c -MD -MF - -MTtarget main.cpp -o stream.o >stream.d
cmp stream.d original.dep
cmp stream.o original
printf '%s\n' '-MM -MP -MQ "@named file.o" -MTplain -MQ"cost$#.o" -MF multi.d' >scan.rsp
"$tcpp" @scan.rsp 'my file.cpp'
grep -Fx '@named\ file.o plain cost$$\#.o: my\ file.cpp with\ space/price$$\#.h' multi.d
touch '@named file.o' plain 'cost$#.o'
make -q -f multi.d '@named file.o' plain 'cost$#.o'
# GNU Make must actually run the rule after a dependency changes.
printf '#include "top.h"\nint main(){return VALUE-42;}\n' >scan/unit.cpp
printf '%s\n' 'include scan.d' 'unit.o:' >scan.mk
printf '\t"$(CXX)" -DENABLE -c scan/unit.cpp -o unit.o\n' >>scan.mk
make -f scan.mk CXX="$tcpp" unit.o
"$tcpp" unit.o -o scanned
./scanned
make -q -f scan.mk unit.o
sleep 1
printf '#define VALUE 59\n' >scan/leaf.h
make -f scan.mk CXX="$tcpp" unit.o
"$tcpp" unit.o -o scanned
status=0
./scanned || status=$?
test "$status" -eq 17
cp scan.rsp saved.rsp
for bad in wide.h alias.h main.cpp scan.rsp; do
    if "$tcpp" @scan.rsp main.cpp -MF "$bad" 2>log; then exit 1; fi
    grep -Fq '[ERROR]' log
done
cmp scan.rsp saved.rsp
cmp safe wide.h
printf '#include "absent.h"\n' >scan/broken.cpp
if "$tcpp" -MM -MF named.d scan/broken.cpp 2>log; then exit 1; fi
cmp scan.d named.d
for args in '-M -c' '-MM -MD' '-M -fsyntax-only' '-MM -o out -MF dep' '-M main.cpp' '-MQ target'; do
    if "$tcpp" $args main.cpp 2>log; then exit 1; fi
    grep -Fq '[ERROR]' log
done
echo 'Preprocessing-only dependency scans, ordered quoted targets and Make rebuild OK'
echo 'Dependency escaping and input protection OK'

cp "$root"/tests/cxx17/overload* .
for file in overload overload-main; do
    "$tcpp" -c "$file.cpp" -o "$file.o"
    g++ -std=c++17 -pedantic-errors -c "$file.cpp" -o "host-$file.o"
done
for lib in overload.o host-overload.o; do
    for app in overload-main.o host-overload-main.o; do
        g++ "$app" "$lib" -o over
        ./over
    done
done
"$tcpp" overload-main.o overload.o -o over
./over
clang++ -std=c++17 -pedantic-errors overload-main.cpp overload.cpp -o over
./over
for code in 'int f(int); long f(int);' \
    'int f(int); int f(int, int=0); int g(){return f(1);}' \
    'int f(long); int f(long long); int g(){return f(1);}' \
    'int f(int,long); int f(long,int); int g(){return f(1,1);}' \
    'int f(int&); int f(int*); int g(){return f(1);}' \
    'int f(int*); int f(char*); int g(){return f(nullptr);}' \
    'int f(int); int f(int&); int g(int x){return f(x);}' \
    'extern "C" int f(int); extern "C" int f(long);' \
    'int f(int x){return x;} int f(const int y){return y;}' \
    'class A {public: int f(long); private: int f(int);}; int g(A &a){return a.f(1);}'; do
    echo "$code" >bad.cpp
    for compiler in "$tcpp" g++ clang++; do
        if "$compiler" -std=c++17 -fsyntax-only bad.cpp >out 2>log; then
            echo "unexpected acceptance by $compiler of $code" >&2
            exit 1
        fi
    done
done
echo 'Overload resolution, references, constructors, member cv and mixed ABI OK'

for compiler in "$tcpp" g++ clang++; do
    "$compiler" -std=c++17 "$root/tests/cxx17/construct.cpp" -o construct
    timeout 5 ./construct
done
for code in 'struct T { explicit T(int) {} }; T t = 1;' \
    'struct T { explicit T(int) {} T(long) {} }; T t = {1};' \
    'struct T { explicit T(int) {} }; int main(){ T x[1] = {{1}}; }' \
    'struct T { explicit T() {} }; T x[1] = {};' \
    'struct T { explicit ~T() {} };' \
    'struct T { explicit void f(); };' \
    'struct T { T(int) {} }; T t{2.5};' \
    'struct T { T(unsigned char) {} }; T t{256};' \
    'struct T { int operator++(long); };' \
    'struct T { int operator--(int, int); };' \
    'struct T { int operator[](int, int); };' \
    'struct T { static int operator()(); };' \
    'struct T { int operator++(); }; int f(T t){ return t++; }' \
    'struct T { int operator()(int); }; int f(const T &t){ return t(1); }'; do
    echo "$code" >bad.cpp
    reject_source "$code"
done
echo 'Explicit constructor selection, sequenced list arguments and member operator ABI OK'

cp "$root"/tests/cxx17/operators* .
for part in operators operators-main; do
    "$tcpp" -std=c++17 -c "$part.cpp" -o "$part.o"
    g++ -std=c++17 -pedantic-errors -c "$part.cpp" -o "host-$part.o"
done
for lib in operators.o host-operators.o; do
    for app in operators-main.o host-operators-main.o; do
        g++ "$app" "$lib" -o operator-mixed
        timeout 5 ./operator-mixed
    done
done
"$tcpp" operators-main.o operators.o -o operator-native
timeout 5 ./operator-native
clang++ -std=c++17 -pedantic-errors operators-main.cpp operators.cpp -o operator-clang
timeout 5 ./operator-clang
for compiler in "$tcpp" g++ clang++; do
    "$compiler" -std=c++17 "$root/tests/cxx17/operator-lookup.cpp" -o operator-lookup
    timeout 5 ./operator-lookup
done
for code in 'int operator+(int, int);' \
    'struct A{}; int operator*(A*, int);' \
    'struct A{}; int operator=(A&, int);' \
    'struct A{}; int operator->(A&);' \
    'struct A{}; int operator++(A&, long);' \
    'struct A{}; int operator+(A, int=3);' \
    'struct A{int operator+(int, int);};' \
    'struct A{int operator/();};' \
    'struct A{int operator+(int) const;}; int operator+(const A&,int); int f(const A &a){return a+1;}' \
    'struct A{int operator+(long);}; int operator+(const A&,int); int f(A &a){return a+1;}' \
    'class A{int operator+(int);}; int f(A &a){return a+1;}' \
    'struct A{A &operator->();}; int f(A &a){return a->n;}'; do
    echo "$code" >bad.cpp
    reject_source "$code"
done
echo 'Member/free operator overloads, lookup, sequencing and mixed ABI OK'

cp "$root/tests/cxx17/conditions.cpp" .
for compiler in "$tcpp" g++ clang++; do
    "$compiler" -std=c++17 conditions.cpp -o conditions
    timeout 5 ./conditions
done
for body in 'goto a; if constexpr(true){a:;}' \
    'if constexpr(false){goto a;}else{a:;}' \
    'switch(1) if constexpr(true){case 1:;}' \
    'switch(1) if constexpr(false){default:;}' \
    'while(int n=1){int n=2;}' 'if(int n){}' \
    'if(int n=1, k=2){}' 'if(int n=1){} return n;'; do
    echo "int main(){ $body }" >bad.cpp
    for compiler in "$tcpp" g++ clang++; do
        if "$compiler" -std=c++17 -fsyntax-only bad.cpp >out 2>log; then
            echo "unexpected acceptance by $compiler of $body" >&2
            exit 1
        fi
    done
done
echo 'Condition declarations and constexpr control-flow boundaries OK'

cp "$root/tests/cxx17/constant.cpp" .
for compiler in "$tcpp" g++ clang++; do
    "$compiler" -std=c++17 constant.cpp -o constant
    timeout 5 ./constant
done
for code in 'constexpr int f(int x){return 3/x;} static_assert(f(0));' \
    'constexpr int f(int x){return x+1;} constexpr int n=f(2147483647);' \
    'int n; constexpr int f(int x){return x ? x : n;} static_assert(f(0));' \
    'constexpr int f(int x){return x ? f(x+1) : 1;} static_assert(f(1));' \
    'constexpr int f(int n){int k;return n;}' \
    'constexpr int f(int n){goto end; end:return n;}' \
    'int f(int x){return x;} constexpr int n=f(1);' \
    'constexpr int f(int n); static_assert(f(1));'; do
    echo "$code" >bad.cpp
    reject_source "$code"
done
echo 'constexpr int spin(int n){while(n){} return n;} static_assert(spin(1));' >bad.cpp
status=0
timeout 5 "$tcpp" -fsyntax-only bad.cpp 2>log || status=$?
test "$status" -eq 1
grep -Fq 'expected a constant assertion' log
echo 'Constant calls, recursion, integer control flow and evaluation limits OK'

cp "$root"/tests/cxx17/inline* .
for file in inline inline-main; do
    "$tcpp" -c "$file.cpp" -o "$file.o"
    g++ -std=c++17 -fno-pie -fno-stack-protector -fno-asynchronous-unwind-tables -c "$file.cpp" -o "host-$file.o"
done
readelf -sW inline.o >symbols
grep -E 'WEAK +DEFAULT +[0-9]+ shared_value$' symbols
grep -E 'WEAK +DEFAULT +[0-9]+ _ZN6Reader6limitsE$' symbols
readelf -rW inline.o >relocations
grep -E 'R_X86_64_64 .*_ZN6Reader6limitsE \+ 8$' relocations
grep -E 'R_X86_64_64 .*bounds \+ 4$' relocations
grep -E 'WEAK +DEFAULT +[0-9]+ _Z9incrementv$' symbols
for lib in inline.o host-inline.o; do
    for app in inline-main.o host-inline-main.o; do
        "$tcpp" "$app" "$lib" -o merged
        ./merged
        "$tcpp" "$lib" "$app" -o reversed
        ./reversed
        g++ -no-pie "$app" "$lib" -o mixed
        ./mixed
    done
done
for code in 'inline int main(){}' 'inline inline int i=0;' \
    'int main(){[[fallthrough]];}' \
    'int main(){switch(0){case 0: [[fallthrough]]; return 1;}}' \
    'int main(){switch(0){case 0: [[fallthrough(1)]]; default: break;}}' \
    '[[nodiscard(42)]] int f();' '[[maybe_unused] int n;'; do
    echo "$code" >bad.cpp
    if "$tcpp" -fsyntax-only bad.cpp 2>log; then exit 1; fi
    grep -Fq '[ERROR]' log
done
echo 'Inline function and variable linkage, attributes and mixed ELF objects OK'

cp "$root"/tests/cxx17/enum* .
for compiler in "$tcpp" g++ clang++; do
    set -- -pedantic-errors
    if test "$compiler" = "$tcpp"; then set --; fi
    for src in enum-local enum-member enum-inferred; do
        "$compiler" -std=c++17 "$@" "$src.cpp" -o "$src"
        timeout 5 "./$src"
        echo "Checked $src with $compiler"
    done
done
# Strict Clang rejects repeated member declarations and duplicates the
# dependent enumerator candidates. Keep both cases on TinyCPP and G++.
for compiler in "$tcpp" g++; do
    "$compiler" -std=c++17 -DREPEAT_ENUM_DECLARATIONS enum-member.cpp -o member-repeated
    timeout 5 ./member-repeated
done
for code in 'int f(){enum class E{a}; enum class E{b}; return 0;}' \
    'void f(){enum class E:short; enum class E:int{a};}' \
    'void f(){enum class E; enum E:int{a};}' \
    'void f(){enum A:int{x}; enum B:int{x};}' \
    'void f(){{enum class E{a};} E x;}' \
    'int f(){{enum Code:short{ok};} return ok;}' \
    'void f(){enum class E{a}; E x=E::a; {enum class E{a}; x=E::a;}}' \
    'void f(){enum class E{a};} void g(){E x;}'; do
    echo "$code" >bad.cpp
    reject_source "$code"
done
echo 'Block enum shadowing, dependent bases, allocation and scope exit OK'
for code in 'struct X{enum E{a=[&]{return 1;}()};};' \
    'int f(); struct X{enum E{a=[]{return f();}()};};' \
    'struct X{enum E{a};}; X::E v{0};' \
    'struct X{enum E{a};}; X::E v=0;' \
    'struct X{enum E{a}; enum F{b};}; X::E v=X::b;' \
    'struct X{enum {a}; enum {a};};' 'struct X{enum E:int; enum E{a};};' \
    'void f(){enum E{a}; E x{1};}' 'void f(){{enum {a};} int n=a;}' \
    'struct X{enum class A:int; enum class A:short;};' \
    'struct X{enum A:int; enum class A:int;};' \
    'struct X{enum A:int{x}; enum B:int{x};};' \
    'struct X{enum A:short{x}; int x;};' 'struct X{int x; enum A:short{x};};' \
    'struct X{enum class A{v};}; auto x=X::v;' \
    'struct X{enum A:int{v};}; int x=v;' \
    'class X{enum A:int{v};}; int x=X::v;' \
    'class X{enum class A:short;}; X::A x;' \
    'struct X{enum A:int{v};}; auto p=&X::v;' \
    'struct X{enum A:int;}; enum X::A:short{x};' \
    'struct X{enum class A;}; enum class X::A;' \
    'struct X{enum class A;}; namespace N {enum class X::A{v};}' \
    'struct X{enum class A; using Alias=A;}; enum class X::Alias{v};' \
    'template<class T> struct X{enum class A:T{v};}; X<int>::A x=X<short>::A::v;'; do
    echo "$code" >bad.cpp
    reject_source "$code"
done
echo 'Member enum identity, access, templates and qualified definitions OK'
# Some reference versions truncate before converting to bool. Report the
# exact mismatch without allowing either TinyCPP generation to do so.
for compiler in "$tcpp" g++ clang++; do
    status=0
    set -- -pedantic-errors
    if test "$compiler" = "$tcpp"; then set --; fi
    "$compiler" -std=c++17 "$@" enum-bool.cpp -o bool-cast
    timeout 5 ./bool-cast || status=$?
    echo "enum : bool direct conversion $compiler mismatch mask=$status (1=256 2=-2)"
    case "$compiler:$status" in
        *:0|g++:3) ;;
        *) exit 1 ;;
    esac
done
for file in enum enum-main; do
    "$tcpp" -c "$file.cpp" -o "$file.o"
    g++ -std=c++17 -pedantic-errors -c "$file.cpp" -o "host-$file.o"
done
clang++ -std=c++17 -pedantic-errors enum.cpp enum-main.cpp -o scoped
./scoped
for lib in enum.o host-enum.o; do
    for app in enum-main.o host-enum-main.o; do
        echo "Checking enum ABI $app with $lib"
        g++ "$app" "$lib" -o scoped
        ./scoped
    done
done
"$tcpp" enum.o enum-main.o -o scoped
./scoped
for code in 'Legacy x=250;' 'Legacy x{250};' 'Legacy x=transfer::ready;' \
    'Counter x{42};' 'Counter x=past_edge; ++x;' 'transfer::State x=0;' \
    'int x=Code::next;' 'Code x=250;' 'Code x=Status::ok;' \
    'Mode m=41;' 'Mode m={41};' 'Mode m{256};' 'Mode m=high_bit;' \
    'Mode m{1}; m++;' 'Mode m{1}; ++m;' 'Mode m{1}; m+=1;' \
    'Mode m{1}; m=1;' 'Mode m{Status::ok};' \
    'Code x = {250};' 'Code x{256};' 'Code x{-1};' 'Code x{2.5};' \
    'int n=1; Code x{n};' 'Switch x{2};' 'Code x{1,2};' 'Code x{Status::ok};' \
    'auto x=Code{Status::ok};' 'static Code x = {250};' 'Code a[]={{1}};' \
    'auto x=Code::ok + 1;' 'int x=ok;' 'if(Status::ok){}' \
    'bool b=Code::ok == Status::ok;' 'switch(Code::ok){case 250:break;}' \
    'Code x=Code::ok; ++x;' 'while(Flag::low){}' 'static_assert(Code::ok);'; do
    printf '#include "enum.h"\nint main(){ %s }\n' "$code" >bad.cpp
    reject_source "$code"
done
for code in 'enum class Bad : unsigned char { x=256 };' \
    'enum class A { a [[fallthrough]] };' 'enum class Bad : unsigned char { x=255, y };' 'enum class Bad {x,x};'; do
    echo "$code" >bad.cpp
    if "$tcpp" -fsyntax-only bad.cpp 2>log; then exit 1; fi
    grep -Fq '[ERROR]' log
done
for code in 'enum class A; enum class A : short {};' \
    'enum class A : long; enum class A;' 'enum class A {}; enum class A {};' \
    'enum class A; enum A : int {};' 'enum class A : bool { a, b, c };' \
    'enum class A; enum class B; extern A a; B b{a};' \
    'enum class A; struct S { A a = {1}; };' 'enum class A; struct S{A a;}; S s{{1}};' \
    'enum E : short; enum E : int;' 'enum A : int; enum class A;' \
    'enum A : short {x}; enum B : int {x};' 'enum A : short {x}; enum B : A {y};' \
    'enum A : unsigned char {x=255,y};' 'enum A : int {x}; enum A : int {y};' \
    'namespace n {enum A : int {x};} int y=x;' 'enum E : short; int n; E e{n};' \
    'namespace n {enum class E {x};} auto a = n::x;' \
    'namespace n {enum class E {x};} auto a = E::x;' \
    'namespace n {enum class E {x};} using F=n::E; auto a = F::missing;' \
    'namespace n {enum class E;} namespace m {enum class n::E {x};}' \
    'namespace n {enum class E;} enum class n::E;' \
    'namespace n {enum class E {x};} namespace m {enum class E {x};} n::E e=m::E::x;' \
    'enum class E{}; template<E V> struct X{}; X<1> x;' \
    'enum class E{}; enum class F{v}; template<E V> struct X{}; X<F::v> x;' \
    'enum class E{v}; template<int V> struct X{}; X<E::v> x;' \
    'enum class E {}; using F=E; enum F item;' \
    'namespace n {enum {x};} int y=x;' \
    'enum class A; void f(A); void g(){f({1});}'
do
    echo "$code" >bad.cpp
    reject_source "$code"
done
echo 'Scoped and fixed unscoped enums, promotions, direct lists and mixed ABI OK'

cp "$root/tests/cxx17/functions.cpp" .
for compiler in "$tcpp" g++ clang++; do
    "$compiler" -std=c++17 functions.cpp -o functions
    timeout 5 ./functions
done
for code in 'auto f(int n){if(n)return 1;return 1L;}' \
    'auto f(int n){if(n)return;return 1;}' 'auto f(){return f();}' \
    'auto f(); int g(){return f();}' \
    'template<class T> T sum(T a,T b){return a+b;} int g(){return sum(1,2L);}' \
    'template<class T> T load(T *a){return *a;} int g(){return load(2);}' \
    'template<class T> int first(){return 1;} int g(){return first();}' \
    'template<class T> int field(T x){return x.bad;} int g(){return field(0);}'; do
    echo "$code" >bad.cpp
    reject_source "$code"
done
echo 'Function template deduction, explicit instantiation, recursion and auto return OK'

cp "$root/tests/cxx17/lambda.cpp" .
for compiler in "$tcpp" g++ clang++; do
    "$compiler" -std=c++17 lambda.cpp -o lambda
    timeout 5 ./lambda
done
for body in 'auto f=[](int, int){}; f(1);' 'auto f=[](void, int){};' \
    'auto f=[](auto &, auto){}; f(1,2);' 'auto f=[](int a, int a){};' \
    'auto f=[x=1,x=2]{};' 'auto f=[x=n](int x){};' 'auto f=[&x=1]{};' \
    'auto f=[x=1]{++x;};' 'auto f=[x()]{};' 'auto f=[x{1,2}]{};' \
    'auto f=[x=1]{}; f.x;' 'auto f=[x=missing]{};' 'using T=int; using T=int&;' \
    'auto f=[n]{n++;};' 'auto f=[]{return n;};' \
    'auto f=[missing]{};' 'auto f=[n](int n){return n;};' \
    'auto f=[&,&n]{};' 'const auto f=[n]() mutable {return ++n;}; f();' \
    'auto f=[n]{ [&n]{++n;}(); };' 'auto f=[]{ [&n]{++n;}(); };' \
    'auto f=[](auto &x){++x;}; f(1);'; do
    echo "int main(){ int n=1; $body }" >bad.cpp
    reject_source "$body"
done
echo 'Lambda capture, nested references, mutable copies, unnamed parameters, per-element folds and init-captures OK'

for code in \
    'template<class T> static inline static int bad(T);' \
    'template<class T> int f(T); template<> static int f<int>(int){return 1;}' \
    'struct C{template<class T> static int f(T);};template<class T> inline static int C::f(T){return 0;}' \
    'template<class T> struct C{static int n;};template<class T> static int C<T>::n=0;'
do
    echo "$code" >bad.cpp
    reject_source "$code"
done
# Check linkage diagnostics directly, independently of host extensions.
for code in \
    'template<class T> int f(T); template<class T> static int f(T){return 1;}' \
    'template<class T> static int f(T){return 1;} extern template int f<int>(int);'
do
    echo "$code" >bad.cpp
    status=0
    timeout 10 "$tcpp" -std=c++17 -fsyntax-only bad.cpp >out 2>log || status=$?
    if test "$status" -ne 1 || ! grep -Eq 'static follows external|extern template requires external' log; then
        cat log >&2
        echo "expected template linkage diagnostic for $code" >&2
        exit 1
    fi
done
cp "$root/tests/cxx17/static-local.cpp" .
for compiler in "$tcpp" g++ clang++; do
    "$compiler" -std=c++17 static-local.cpp -o static-local
    timeout 5 ./static-local
done
cp "$root/tests/cxx17/static-array.cpp" .
printf 'static cleanup complete\n' >static-expected
for compiler in "$tcpp" g++ clang++; do
    "$compiler" -std=c++17 static-array.cpp -o static-array
    timeout 5 ./static-array >static-result || { echo "$compiler static-array exit $?"; exit 1; }
    diff -u static-expected static-result
done
"$tcpp" -std=c++17 -c static-array.cpp -o static-array.o
g++ -no-pie -fsanitize=address static-array.o -o static-asan
ASAN_OPTIONS=detect_leaks=1:halt_on_error=1 timeout 10 ./static-asan >static-result
diff -u static-expected static-result
echo 'Static class array retry, aggregate identity and nested exit callbacks OK'
for code in 'void f(){static const int n;}' \
    'struct X{~X()=delete;};void f(){static X x;}' \
    'class X{~X()=default;};void f(){static X x;}' \
    'class X{~X(){}};void f(){static X x[2];}' \
    'struct X{X(int);~X();};void f(){static X x[2]={{1}};}' \
    'struct X{int n;~X(){}};void f(){static constexpr X x[1]={{42}};}' \
    'struct X{int n;};void f(){static X x[1]={{2}};static_assert(x[0].n==2);}' \
    'void f(){static constexpr int a[1];}' \
    'void f(){static constexpr int a[1]={a[0]};}' \
    'void f(){static int a[2]={42};static_assert(a[0]==42);}' \
    'void f(){static constexpr int a[]={1};static_assert(a[1]==0);}' \
    'template<int...I> void f(){int a[1]={I...};} void g(){f<1,2>();}' \
    'template<int...I> void f(){unsigned char a[]={I...};} void g(){f<256>();}' \
    'template<int...I> struct A{template<int...J> static int f(){int a[]={0,(I+J)...};return a[0];}}; int n=A<1>::f<2,3>();' \
    'void f(){static int n; int n;}' \
    'void f(int n){static constexpr int x=n;}' \
    'struct A { int x; }; void f(int n){static constexpr A a{n};}' \
    'struct A { int x; }; void f(){static constexpr A a;}' \
    'struct A { mutable int x; }; void f(){static constexpr A a{1}; const auto &[x]=a; static_assert(x==1);}' \
    'struct A { int x; }; void f(){static A a{1}; const auto &[x]=a; static_assert(x==1);}' \
    'struct A { A() = delete; }; void f(){static A a;}' \
    'struct A { A(int); }; void f(){static A a;}' \
    'struct A { virtual int f()=0; }; void f(){static A a;}' \
    'void f(){static unsigned char n{300};}' \
    'constexpr int f(){static int n=1;return n;}' \
    'int f(){ {static int n=1;} return n;}'; do
    echo "$code" >bad.cpp
    reject_source "$code"
done
for side in left right; do
    cat >"$side.cpp" <<EOF
int initialize_once();
int build_shared();
struct Shared {
    int first, last;
    Shared() : first(build_shared()), last(first + 2) {}
};
inline Shared *shared_record() { static Shared record; return &record; }
int *record_$side() {
    Shared *p = shared_record();
    return p->first == 40 && p->last == 42 ? &p->last : nullptr;
}
inline int *shared_value() { static int value = initialize_once(); return &value; }
int *from_$side() { return shared_value(); }
inline int *shared_array() { static int cells[] = {19,23}; return cells; }
int *array_$side() { return shared_array(); }
EOF
    "$tcpp" -std=c++17 -c "$side.cpp" -o "$side.o"
done
g++ -std=c++17 -pthread -no-pie "$root/tests/cxx17/static-thread.cpp" left.o right.o -o concurrent
timeout 15 ./concurrent
echo 'Local static storage, lexical lookup, specialization and 16-thread scalar and class initialization OK'

cp "$root/tests/cxx17/lambda-this.cpp" .
for compiler in "$tcpp" g++ clang++; do
    "$compiler" -std=c++17 lambda-this.cpp -o lambda-this
    timeout 5 ./lambda-this
done
for code in \
    'void f(){auto x=[this]{};}' \
    'struct A { static void f(){auto x=[*this]{};} };' \
    'struct A { int i; void f(){ [*this] { ++i; }(); } };' \
    'struct A { int i; void f()const{ [this]{ ++this->i; }(); } };' \
    'struct A { int i; void f(){ []{ return i; }(); } };' \
    'struct A { void f(){ []{ return this; }(); } };' \
    'struct A { void f(){ [this]{ this=nullptr; }(); } };' \
    'struct A { int i; void f(){ []{ [this]{ return i; }(); }(); } };'
do
    echo "$code" >bad.cpp
    reject_source "$code"
done
echo 'Lambda this and *this, private members, const receivers and nested copies OK'

cp "$root/tests/cxx17/order.cpp" "$root/tests/cxx17/order-lib.cpp" .
for file in order order-lib; do
    "$tcpp" -c "$file.cpp" -o "$file.o"
    g++ -std=c++17 -pedantic-errors -c "$file.cpp" -o "host-$file.o"
done
for lib in order-lib.o host-order-lib.o; do
    for app in order.o host-order.o; do
        g++ "$app" "$lib" -o ordered
        timeout 5 ./ordered
    done
done
"$tcpp" order.o order-lib.o -o ordered
timeout 5 ./ordered
for code in 'int &f(); int *f();' 'int &f(){return 42;}' \
    'int f(int x); int f(int){return x;}' \
    'int f(){ { using T = int; } T x = 1; return x; }' \
    'int f(int x){ (true ? x : 0) = 2; return x; }' \
    'void f(){typedef int (*F)(int); F f=0; f();}'; do
    echo "$code" >bad.cpp
    reject_source "$code"
done
echo 'Reference returns, expression sequencing, indirect calls and unnamed parameters OK'

cp "$root/tests/cxx17/constexpr-array.cpp" .
for compiler in "$tcpp" g++ clang++; do
    if ! "$compiler" -std=c++17 constexpr-array.cpp -o constant-array; then
        nl -ba constexpr-array.cpp
        exit 1
    fi
    timeout 5 ./constant-array
done
for code in \
    'long f(int *a, const unsigned *b){return a-b;}' \
    'struct A{}; struct B:A{}; long f(A *a, B *b){return a-b;}' \
    'struct A{A *p=this;}; void f(){constexpr A a{};}' \
    'struct A{A *p=this;}; constexpr A *p=A{}.p;' \
    'struct A{int a[2];}; constexpr int f(int i){A a{}; [&]{a.a[i]=42;}();return a.a[0];} static_assert(f(2)==0);' \
    'constexpr int f(int i){int a[2][2]={}; a[0][i]=1; return a[1][0];} static_assert(f(2)==1);' \
    'constexpr int f(int i){int a[2]={}; a[i]++;return a[0];} static_assert(f(-1)==0);' \
    'struct A{int a[2];}; constexpr int f(){constexpr A a{}; [&]{a.a[0]=42;}();return a.a[0];}' \
    'struct A{int a[2];}; constexpr int *f(){A a{};return a.a;} static_assert(*f()==0);' \
    'struct A{int a[2];}; constexpr int *p=A{}.a;' \
    'struct A{int a[2];}; static_assert(A{}.a[2]==0);' \
    'struct A{int n;}; A a{1}; constexpr A *p=&a; static_assert(p->n==1);' \
    'struct A{int n;}; A a{}; constexpr int *p=&a.n; static_assert(*p==0);' \
    'struct A{int n;}; constexpr A a{1}; constexpr auto p=&a+1; static_assert(p->n==1);' \
    'struct A{int n;}; constexpr A *p=nullptr; constexpr int *q=&p->n;' \
    'struct A{int n;}; void f(){A a{}; constexpr A *p=&a;}' \
    'void f(bool b){b?(void)0:42;}' \
    'constexpr int *p=nullptr; static_assert(*p==0);' \
    'constexpr int *f(){return nullptr;} static_assert(*f()==0);' \
    'constexpr int *p=nullptr; constexpr int *q=p+1;' \
    'int *p; constexpr bool b=!p;' \
    'int a[2]={42}; constexpr int *p[]={a}; static_assert(*p[0]==42);' \
    'constexpr int a[2]={}; constexpr const int *p[]={a+2}; static_assert(*p[0]==0);' \
    'constexpr int *p[]={nullptr}; static_assert(p[1]==nullptr);' \
    'constexpr int *p[]={nullptr}; static_assert(*p[0]==0);' \
    'int a[2]; constexpr int *p[]={p[1],a};' \
    'struct A{struct B{int n;} data[2];}; constexpr A a{}; static_assert(a.data[2].n==0);' \
    'struct A{struct B{int n;} data[2]; constexpr A(){}}; constexpr A a{};' \
    'struct A{struct B{int n;} data, data;};' \
    'struct A{struct B{int n;} f();};' \
    'struct A{struct B{int n;} data[1];}; constexpr A a{{{1},{2}}};' \
    'struct A{int x;}; constexpr A a[2]={{1},{2}}; static_assert(a[2].x==0);' \
    'struct A{int x;}; constexpr A a[2]={{1},{2}}; static_assert(a[-1].x==0);' \
    'struct A{mutable int x;}; constexpr A a[2]={{1},{2}}; static_assert(a[0].x==1);' \
    'struct A{int x;}; int n; constexpr A a[2]={{n}};' \
    'struct A{int x;}; constexpr A a[2];' \
    'struct A{int x;}; constexpr const int *f(){constexpr A a[]={{1}};return &a[0].x;} static_assert(*f()==1);' \
    'template<int I,int J> int f(); int n=f<1>();' \
    'template<int I,int J> struct A{}; A<1,2,3> a;' \
    'template<int I,int I> struct A{};' \
    'template<int I,unsigned char J> struct A{}; A<1,300> a;' \
    'enum E{x}; enum F{y}; template<E I,E J> void f(); void g(){f<x,y>();}' \
    'template<int I,int J> struct A; template<int I,long J> struct A{};' \
    'constexpr int x=42; static_assert(*(&x+1)==42);' \
    'constexpr int x=42; static_assert(*(&x-1)==42);' \
    'constexpr char c="tiny"[5];' \
    'constexpr const char *p="xy"; constexpr char c=p[-1];' \
    'struct A{int x,y;}; constexpr A a{3,4}; static_assert(*(&a.x+1)==4);' \
    'struct A{mutable int x;}; constexpr A a{3}; static_assert(*(&a.x)==3);' \
    'constexpr int a[2][2]={{1,2},{3,4}}; static_assert(a[0][2]==3);' \
    'constexpr int a[2][2]={{1,2},{3,4}}; static_assert(a[1][-1]==2);' \
    'constexpr int a[2][2]={{1,2},{3,4}}; static_assert(a[2][0]==0);' \
    'constexpr const int *f(){constexpr int a[2][2]={{1},{2}};return a[1];} static_assert(*f()==2);' \
    'typedef int Invalid[-2];' \
    'constexpr int a[]={1,2}; static_assert(a[2]==0);' \
    'constexpr int a[]={1,2}; static_assert(a[-1]==0);' \
    'int n; void f(){constexpr int a[]={n};}' \
    'struct A{static constexpr int a[2]={1,2};}; static_assert(A::a[2]==0);' \
    'struct A{static constexpr int a[2];};' \
    'constexpr int a[2]={a[1],7};' \
    'void f(){constexpr int a[]={7};constexpr const int *p=a;}' \
    'constexpr char a[]="abc";constexpr const char *p=a;static_assert(p[-1]==0);' \
    'constexpr int a[]={7};constexpr auto p=a+1;static_assert(*p==0);' \
    'struct A{static constexpr int a[2]={a[1],7};};' \
    'void f(){constexpr int a[]={1,2}; a[0]=3;}' \
    'void mutate(int (&a)[2]); void f(){constexpr int a[]={1,2}; mutate(a);}' \
    'constexpr const int *f(){constexpr int a[]={42}; return a;} static_assert(*f()==42);' \
    'constexpr const int *last(const int *p){return p+2;} constexpr int x[]={1,2}; static_assert(*last(x)==0);' \
    'constexpr int f(int i){constexpr int a[]={1,2}; return [&]{return a[i];}();} static_assert(f(2)==0);'
do
    echo "$code" >bad.cpp
    reject_source "$code"
done
# GCC can flatten rows, accept an invalid intermediate position or
# allow a read after scope exit. Keep its status visible for every case.
for code in \
    'struct A{int n;constexpr A& self(){return *this;}};constexpr int f(){A& a=A{1}.self();return a.n;}constexpr int v=f();' \
    'struct A{int n=1; A *p=this;}; constexpr A a[2][2]={}; static_assert(a[0][1].p[1].n==1);' \
    'struct A{int a[2];}; constexpr int f(){const int *p=A{}.a; return *p;} static_assert(f()==0);' \
    'constexpr int *f(){int a[1]={}; return a;} static_assert(f()==nullptr);' \
    'int a[2]; constexpr int *p[]={a+3};' \
    'int a[2]; constexpr int *p[]={a-1};' \
    'constexpr int a[2][2]={}; constexpr const int *p[]={a[1]}; static_assert(p[0][-1]==0);' \
    'constexpr int a[2][2]={{1,2},{3,4}}; constexpr auto p=a[0]+2; static_assert(*p==3);' \
    'constexpr int a[2][2]={{1,2},{3,4}}; static_assert(a[1]-a[0]==2);' \
    'constexpr int f(bool b){constexpr int a[]={1};const int *p=a;if(b){constexpr int x[]={2};p=x;}return *p;} static_assert(f(true)==2);' \
    'constexpr int f(bool b){constexpr int a[]={1};const int *p=a;while(b){constexpr int x[]={2};p=x;break;}return *p;} static_assert(f(true)==2);' \
    'constexpr int get(const int *p){return p[-2];} constexpr int a[]={1,2}; static_assert(get(a+3)==2);'
do
    echo "$code" >bad.cpp
    for compiler in "$tcpp" clang++ g++; do
        set -- -std=c++17 -fsyntax-only bad.cpp
        if test "$compiler" != "$tcpp"; then set -- -pedantic-errors "$@"; fi
        status=0
        timeout 10 "$compiler" "$@" >out 2>log || status=$?
        echo "constexpr pointer check $compiler status=$status for $code"
        if test "$compiler" = g++ && test "$status" = 0; then continue; fi
        test "$status" = 1 || { cat log >&2; exit 1; }
        if test "$compiler" = "$tcpp"; then grep -Fq '[ERROR]' log; fi
    done
done
echo 'Constant arrays, bounded cursors, reference captures and diagnostics OK'

cp "$root/tests/cxx17/constexpr-lambda.cpp" .
for compiler in "$tcpp" g++ clang++; do
    if ! "$compiler" -std=c++17 constexpr-lambda.cpp -o constant-lambda; then
        nl -ba constexpr-lambda.cpp
        exit 1
    fi
    timeout 5 ./constant-lambda
done
for code in \
    'auto f=[](auto... a){auto g=[](auto x){return x;}; if constexpr(sizeof...(a)==0) return g(a...);}; f();' \
    'auto f=[](auto... a){auto g=[](auto x){return x;}; if constexpr(false) return g(unknown,a...);}; f();' \
    'auto f=[]() constexpr constexpr {return 1;};' \
    'auto f=[]() mutable mutable {return 1;};' \
    'auto f=[]() constexpr {int i; i=1; return i;};' \
    'auto f=[]() constexpr {static int i; return 1;};' \
    'auto f=[](int n){static int i; return n;}; static_assert(f(1)==1);' \
    'int n=42; auto f=[n]{return n;}; static_assert(f()==42);' \
    'int n=42; static_assert([&n]{return n;}()==42);' \
    'constexpr int (*f)(int)=[](int x){static int n; return x;}; static_assert(f(1)==1);'
do
    echo "void test(){ $code }" >bad.cpp
    reject_source "$code"
done
for code in \
    'struct A{int i; int x=[]{return i;}();};' \
    'struct A{int i; static constexpr auto f=[this]{return i;};};' \
    'struct A{int a=[this]{return b;}(); int b=42;}; constexpr A a{};' \
    'struct I{explicit constexpr operator int() const{return 42;}}; Number<I{}> x;' \
    'struct I{operator int() const{return 42;}}; Number<I{}> x;' \
    'struct I{constexpr operator int() const{return 256;}}; Number<I{}> x;' \
    'struct I{int n; constexpr operator int() const{return n;}}; void f(I n){ Number<n> x; }'
do
    echo "template<unsigned char N> struct Number{}; $code" >bad.cpp
    reject_source "$code"
done
echo 'C++17 constexpr lambdas, captures and callback evaluation OK'

cp "$root"/tests/cxx17/lambda-members* .
for compiler in "$tcpp" g++ clang++; do
    set -- -pedantic-errors -no-pie
    if test "$compiler" = "$tcpp"; then set --; fi
    "$compiler" -std=c++17 "$@" lambda-members-lib.cpp lambda-members-main.cpp -o via-members
    timeout 5 ./via-members
done
for code in \
    'struct X { int (*f)() = [this] {return 1;}; };' \
    'struct X { long (*f)() = [] {return 1;}; };' \
    'struct X { int (*f)(int) = [](long) {return 1;}; };' \
    'struct X { int (*f)() noexcept = [] {return 1;}; };' \
    'struct X { static int (*f)(); }; long (*X::f)() = nullptr;' \
    'struct X { int (*f)(); }; int (*X::f)() = nullptr;' \
    'template<class T> struct X { int (*f)(); }; template<class T> int (*X<T>::f)() = nullptr;' \
    'template<class T> struct X {}; template<class T> int (*X<T>::f)() = nullptr;' \
    'template<class T> struct X { static int n; }; template<class T> int X<T>::n; template<class T> int X<T>::n;' \
    'template<class T> struct X { static T (*f)(); }; template<class T> T (*X<T>::f)() = [] {return 1;}; long g(){return X<long>::f();}' \
    'template<class T> struct X { static int n; }; template<class T> int X<T>::n = T::missing; int g(){return X<int>::n;}'
do
    echo "$code" >bad.cpp
    reject_source "$code"
done
echo 'C++17 lambda member defaults, shared template callbacks and object lifetimes OK'

cp "$root/tests/cxx17/lambda-pointer.cpp" "$root/tests/cxx17/lambda-pointer-lib.cpp" .
for compiler in "$tcpp" g++ clang++; do
    set -- -pedantic-errors
    if test "$compiler" = "$tcpp"; then set -- -I "$root/libcxx/include" -DVARIADIC_CALLBACK; fi
    if ! "$compiler" -std=c++17 "$@" -c lambda-pointer.cpp -o lambda-user.o; then
        if test "$compiler" = "$tcpp"; then "$compiler" "$@" -E lambda-pointer.cpp | nl -ba | tail -55; fi
        exit 1
    fi
    for provider in "$tcpp" g++ clang++; do
        "$provider" -std=c++17 -c lambda-pointer-lib.cpp -o lambda-provider.o
        g++ -no-pie lambda-user.o lambda-provider.o -o via-pointer
        timeout 5 ./via-pointer
        if test "$compiler" = "$tcpp" && test "$provider" = "$tcpp"; then
            "$tcpp" lambda-user.o lambda-provider.o -o native-pointer
            timeout 5 ./native-pointer
        fi
    done
done
for code in \
    'int n=1; int (*p)()=[n]{return n;};' \
    'int (*p)()=[=]{return 1;};' \
    'int (*p)()=[&]{return 1;};' \
    'int (*p)(int) noexcept=[](auto x){return x;};' \
    'long (*p)(int)=[](int x){return x;};' \
    'int (*p)(long)=[](int x){return x;};' \
    'int i=1; auto p=static_cast<int (*)()>([i]{return i;});' \
    'auto p=(int (*)(int))[](long x){return 42;};' \
    'int i=1; auto p=*[i]{return i;};' \
    'int (*p)(int)=[](int x,...){return x;};' \
    'auto p=+[](auto x){return x;};'
do
    echo "void test(){ $code }" >bad.cpp
    reject_source "$code"
done
echo 'Captureless lambda callback conversion and nine cross-compiler combinations OK'

for sample in cleanup-scope transfer-unwind aggregate-unwind; do
    cp "$root/tests/cxx17/$sample.cpp" .
    for compiler in "$tcpp" g++ clang++; do
        "$compiler" -std=c++17 "$sample.cpp" -o scope
        timeout 5 ./scope || { echo "$compiler $sample exited $?"; exit 1; }
    done
    "$tcpp" -std=c++17 -c "$sample.cpp" -o scope.o
    g++ -no-pie -fsanitize=address scope.o -o scope-asan
    ASAN_OPTIONS=detect_leaks=1:halt_on_error=1 timeout 10 ./scope-asan
    echo "$sample execution and ASan OK"
done
cp "$root/tests/cxx17/omitted-argument.cpp" .
for compiler in "$tcpp" g++ clang++; do
    "$compiler" -std=c++17 omitted-argument.cpp -o omitted-argument
    status=0
    timeout 5 ./omitted-argument || status=$?
    echo "Subobject default argument $compiler exit $status"
    if test "$compiler" != "$tcpp" && test "$status" = 3; then
        echo "$compiler reports noexcept for the outer defaulted constructor"
        continue
    fi
    test "$status" = 0 || exit "$status"
done
# A separate copy of every rollback prefix would grow quadratically.
echo 'struct Ticket{Ticket();~Ticket();};void book(){Ticket tickets[128];}' >prefix.cpp
"$tcpp" -std=c++17 -c prefix.cpp -o prefix.o
readelf -rW prefix.o >prefix.relocs
calls=$(grep -c '_ZN6TicketD1Ev' prefix.relocs)
echo "128-element array destructor relocations: $calls"
test "$calls" -ge 128 && test "$calls" -le 256 || exit 1
for sample in exception exception-objects exception-rtti exception-allocation destructor-try destructor-spec constructor-spec; do
    cp "$root/tests/cxx17/$sample-main.cpp" "$root/tests/cxx17/$sample-lib.cpp" "$root/tests/cxx17/$sample.h" .
    for compiler in "$tcpp" g++ clang++; do
        set -- -std=c++17
        if test "$compiler" = "$tcpp"; then set -- "$@" -I "$root/include" -I "$root/libcxx/include"; fi
        "$compiler" "$@" "$sample-lib.cpp" "$sample-main.cpp" -o exceptions
        timeout 5 ./exceptions || { echo "$compiler $sample program exited $?"; exit 1; }
    done
    "$tcpp" -std=c++17 -c "$sample-lib.cpp" -o thrown.o
    "$tcpp" -std=c++17 -I "$root/include" -I "$root/libcxx/include" -c "$sample-main.cpp" -o caught.o
    ar rcs libthrown.a thrown.o
    "$tcpp" caught.o libthrown.a -o exceptions
    timeout 5 ./exceptions
    # Only the allocator and the process entry come from the host here.
    # Both sides of exception propagation use the TinyCPP calling convention.
    g++ -no-pie -fsanitize=address caught.o libthrown.a -o exceptions-asan
    ASAN_OPTIONS=detect_leaks=1:halt_on_error=1 timeout 10 ./exceptions-asan
    echo "$sample cross-unit and allocation lifetime OK"
done
for code in 'void f(){try{}}' 'void f(){try{}catch(...){}catch(int){}}' \
    'void f(){try{}catch(void){}}' 'void f(){try{}catch(int&&){}}' \
    'void f(){try{}catch(int n){int n;}}' 'void f(){goto l;try{l:;}catch(...){}}' \
    'void f(){goto l;try{}catch(...){l:;}}' 'void f(int a){switch(a){try{case 1:;}catch(...){}}}' \
    'void g(); void f(){throw g();}' 'struct T; void f(T *p){throw p;}' \
    'struct T; void f(){try{}catch(T&){}}' 'void f() try {}' \
    'struct X{X() try {} catch(...){return;}};' \
    'struct X{~X() try {}};' \
    'struct X{~X() try {} catch(...){} catch(int){}};' \
    'struct P{~P() noexcept(false);};struct B{virtual ~B() noexcept{}};struct D:B{~D(){} P p;};void f(){D d;}' \
    'struct P{~P() noexcept(false);};struct B{virtual ~B() noexcept{}};struct D:B{P p;};void f(){D d;}' \
    'struct P{~P() noexcept(false);};struct B{virtual ~B() noexcept{}};struct D:B{~D()=default; P p[2];};void f(){D d;}' \
    'struct P{~P() noexcept(false);};struct X{~X(); P p;};X::~X() noexcept{}' \
    'struct X{~X();};X::~X() noexcept(false){}' \
    'struct X{X() noexcept;};X::X() noexcept(false)=default;' \
    'struct X{X(const X&);};X::X(const X&) noexcept=default;' \
    'struct X{X& operator=(X&&) noexcept;};X& X::operator=(X&&) noexcept(false)=default;' \
    'void f();struct X{~X() try {} catch(...){return f();}};' \
    'void f();struct X{X(){return f();}};' \
    'struct X{X(const X&)=delete;}; void f(const X &x){throw x;}' \
    'struct X{X(const X&)=delete;}; void f(){try{}catch(X x){}}' \
    'struct X{virtual void f()=0;}; void f(){try{}catch(X x){}}' \
    'struct X{virtual void f()=0;}; void f(X& x){throw x;}'; do
    echo "$code" >bad.cpp
    reject_source "$code"
done
for code in 'int main(){throw 42;}' 'int main(){throw;}' \
    'struct P{P(){throw 42;}};struct X{P p;X() noexcept=default;};int main(){try{X x;}catch(...){return 9;}}' \
    'struct P{P(){} P(const P&){throw 42;}};struct X{P p;X()=default;X(const X&) noexcept=default;};int main(){try{X x;X y(x);}catch(...){return 9;}}' \
    'struct X{~X(){throw 1;}};int main(){try{X x;}catch(...){return 9;}}' \
    'struct X{~X() noexcept(false){throw 42;}};int main(){static X x;return 0;}' \
    'struct X{~X() noexcept(false){throw 42;}};int main(){static X x[2];return 0;}' \
    'struct P{~P() noexcept(false){throw 2;}};struct X{P p;~X() noexcept{}};int main(){try{X x;}catch(...){return 9;}}' \
    'struct X{~X() try {throw 1;}catch(int){}}; int main(){try{X x;}catch(...){return 9;}}' \
    'struct Part{~Part() noexcept(false){throw 2;}};struct X{Part p;~X() noexcept(false) try {throw 1;}catch(...){return;}};int main(){X x;}' \
    'void f() noexcept {throw 42;} int main(){try{f();}catch(...){return 9;}}' \
    'struct T{T(){} T(const T&){throw 2;}}; int main(){try{try{throw T();}catch(T t){return 1;}}catch(...){return 2;}}' \
    'struct T{~T() noexcept(false){throw 2;}}; int main(){try{T t;throw 1;}catch(...){return 9;}}'; do
    echo "$code" >terminate.cpp
    "$tcpp" -std=c++17 terminate.cpp -o terminate
    python3 - <<'END_TERMINATE'
import signal, subprocess
rc = subprocess.run(["./terminate"], timeout=3).returncode
if rc != -signal.SIGABRT:
    raise SystemExit(f"expected termination via SIGABRT, got {rc}")
END_TERMINATE
done
echo 'Exceptions, cross-object rethrow, static retry, cleanup, ASan and termination OK'
cp "$root/tests/cxx17/noexcept.cpp" "$root/tests/cxx17/type-queries.cpp" "$root/tests/cxx17/lambda-signatures.cpp" "$root/tests/cxx17/exception-deduction.cpp" "$root/tests/cxx17/callback-packs.cpp" "$root/tests/cxx17/methods-packs.cpp" .
for compiler in "$tcpp" g++ clang++; do
    "$compiler" -std=c++17 noexcept.cpp -o exception-spec
    timeout 5 ./exception-spec
    set -- -pedantic-errors
    if test "$compiler" = "$tcpp"; then set -- -I "$root/libcxx/include"; fi
    if ! "$compiler" -std=c++17 "$@" type-queries.cpp -o type-queries; then
        if test "$compiler" = "$tcpp"; then "$compiler" "$@" -E type-queries.cpp | nl -ba; fi
        exit 1
    fi
    timeout 5 ./type-queries
    if ! "$compiler" -std=c++17 "$@" lambda-signatures.cpp -o lambda-signatures; then
        if test "$compiler" = "$tcpp"; then "$compiler" "$@" -E lambda-signatures.cpp | nl -ba; fi
        exit 1
    fi
    timeout 5 ./lambda-signatures
    if ! "$compiler" -std=c++17 "$@" exception-deduction.cpp -o exception-deduction; then
        nl -ba exception-deduction.cpp
        exit 1
    fi
    timeout 5 ./exception-deduction
    if ! "$compiler" -std=c++17 "$@" callback-packs.cpp -o callback-packs; then
        nl -ba callback-packs.cpp
        exit 1
    fi
    timeout 5 ./callback-packs
    if ! "$compiler" -std=c++17 "$@" methods-packs.cpp -o methods-packs; then
        nl -ba methods-packs.cpp
        exit 1
    fi
    timeout 5 ./methods-packs
done
for code in \
    'template<class C,class R,class...A> void f(C&,R(C::*)(A...)){} struct X{}; struct Y{int a();}; void g(X& x){f(x,&Y::a);}' \
    'template<class R,class C,class...A> void f(R(C::*)(A...) &, A...){} struct X{int a(int)&;}; void g(){f(&X::a,1L);}' \
    'template<class R,class C,class...A> void f(R(C::*)(A...) const &){} struct X{int a()&;}; void g(){f(&X::a);}' \
    'template<class R,class C,class...A> void f(R(C::*)(A...) &&){} struct X{int a()&;}; void g(){f(&X::a);}' \
    'template<class R,class C,class...A> void f(R(C::*)(A...) noexcept){} struct X{int a();}; void g(){f(&X::a);}' \
    'template<class R,class C,class...A> void f(R(C::*)(A..., ...)){} struct X{int a(int);}; void g(){f(&X::a);}' \
    'template<class R,class C,class...C> struct Bad{};' \
    'template<class R,class C,class...A> struct Pack{}; Pack<int> p;' \
    'template<class T> void f(T); template<class U> void f(U)=delete;' \
    'template<class T> void f(T)=delete; void g(){f(1);}' \
    'template<class T> void f(void() noexcept(T::value)){} struct X{}; void g(){f<X>(nullptr);}' \
    'template<class R,class...A> void f(R(*)(A...) noexcept){} int g(int); void run(){f(g);}' \
    'template<class R,class...A> void f(R(*)(A...),R(*)(A...)){} int g(); int h(int); void run(){f(g,h);}' \
    'template<class R,class...A> void f(R(*)(A...),R(*)(A...)){} int g(int); int h(long); void run(){f(g,h);}' \
    'template<class R,class...A> void f(R(*)(A...),R(*)(A...)){} int g(int); long h(int); void run(){f(g,h);}' \
    'template<class R,class...A> void f(R(*)(A...),A...){} int g(int); void run(){f(g,1L);}' \
    'template<class R,class...A,bool B> void f(R(*)(A...) noexcept(B),R(*)(A...) noexcept(B)){} int g(int); int h(int) noexcept; void run(){f(g,h);}' \
    'template<class> struct F; template<class R,class...A> struct F<R(A...)>{}; template<class T,class...B> struct F<T(B...) noexcept(false)>{};' \
    'template<class> struct F; template<class R,class...A> struct F<R(*)(A...) const>{};' \
    'template<class> struct F; template<class R,class...A> struct F<R(A...) const &>{}; F<int() const &&> x;' \
    'template<class> struct X; template<class R,class...A,bool B> struct X<R(A...)>{};' \
    'template<class> struct X; template<class R,class...A,bool B> struct X<R(A...) noexcept(B)>{}; template<class T,class...P,bool N> struct X<T(P...) noexcept(N)>{};' \
    'template<class> struct X; template<class R,class...A,bool B> struct X<R(A...) noexcept(B)>{}; X<void(*)(int)> x;' \
    'template<class R,class...A,bool B> struct X {};'
do
    echo "$code" >bad.cpp
    reject_source "$code"
done
echo 'Variadic callback deduction, return references and conflicting signatures OK'
for code in \
    'int n=sizeof(int[]);' 'int n=sizeof(int &[2]);' \
    'int n=alignof(int &[2]);' 'int n=alignof(int (*)[0]);' \
    'int n=alignof(int (&)(long));' \
    'struct S{int n;}; int f(){return S::n;}' \
    'struct S{int f();}; static_assert(noexcept(S::f()));' \
    'class S{int n;}; using A = decltype(S::n);' \
    'struct S{int n; static int get(){return n;}};' \
    'struct S{int n; static auto get() -> decltype(this->n);};' \
    'using P=void(int a, int a);' \
    'using P=void(int a) noexcept(a);' \
    'using P=void(int a) noexcept(noexcept(a)); int x=a;' \
    'int n; int f(int n, int x=n);' \
    'int value(int &); using F=int &(*)(int &); F fp=value;' \
    'int &value(int &); using F=int &&(*)(int &); F fp=value;'
do
    echo "$code" >bad.cpp
    reject_source "$code"
done
echo 'Unevaluated fields, named prototypes and reference-returning callbacks OK'

for code in \
    'void a(); template<bool B> void f(void (*)() noexcept(B)){} void test(){f<true>(a);}' \
    'void a(); void b() noexcept; template<bool B> void f(void (*)() noexcept(B),void (*)() noexcept(B)){} void test(){f(a,b);}' \
    'void a(int); template<bool B> void f(void (*)() noexcept(B)){} void test(){f(a);}' \
    'template<bool B> void f(void (*)() noexcept(B)){} void test(){f(nullptr);}' \
    'template<class> struct X; template<bool B> struct X<int() noexcept(B)>{}; template<bool V> struct X<int() noexcept(V)>{};' \
    'int a(); constexpr int f(int (*p)()){return p();} static_assert(f(a)==1);' \
    'constexpr int f(int (*p)()){return p();} static_assert(f(nullptr)==0);' \
    'constexpr int a(){return 1;} auto p=a; constexpr int f(int (*cb)()){return cb();} static_assert(f(p)==1);'
do
    echo "$code" >bad.cpp
    reject_source "$code"
done
echo 'Exception specification deduction, partial specialization and constexpr callbacks OK'

for code in 'int f() throw(int);' 'int f() throw(); int f();' \
    'void f(){auto a=[](int x) noexcept(x){};}' \
    'void f(){auto a=[](auto x) noexcept(x){}; a(1);}' \
    'void f(){auto a=[](auto x) throw(int){};}' \
    'using F=void() noexcept; F f; void f();' \
    'using F=void() const; F f;' 'using F=void() const; F *p;' \
    'using F=void() &&; using R=F &;' 'using F=void(); F f {}' \
    'using F=int(int); F f; int f(int x=1); F g; int main(){return g();}' \
    'int f() noexcept; int f();' 'int f(); int f() noexcept;' \
    'int n; int f() noexcept(n);' 'int f() noexcept(2);' \
    'int f(); static_assert(noexcept(f()));' \
    'int f(int); typedef int (*P)(int) noexcept; int main(){P p=f;}' \
    'static_assert(noexcept(unknown()));' 'int f() noexcept();'; do
    echo "$code" >bad.cpp
    reject_source "$code"
done
# Defaults belong to a declaration, not to decltype(f). Some GCC versions
# retain them on g. Keep that disagreement visible and enforce the rule here.
echo 'int f(int x=1); decltype(f) g; int main(){return g();}' >bad.cpp
for compiler in "$tcpp" clang++ g++; do
    status=0
    set -- -std=c++17 -fsyntax-only bad.cpp
    if test "$compiler" != "$tcpp"; then set -- -pedantic-errors "$@"; fi
    timeout 10 "$compiler" "$@" >out 2>log || status=$?
    if test "$compiler" = g++ && test "$status" -eq 0; then
        echo 'G++ accepted a missing argument via decltype(f)'
    else
        test "$status" -eq 1 || { cat log >&2; exit 1; }
        if test "$compiler" = "$tcpp"; then grep -Fq '[ERROR]' log; fi
    fi
done
echo 'Noexcept declarations, unevaluated operands and function pointer conversions OK'

cp "$root/tests/cxx17/decltype.cpp" .
for compiler in "$tcpp" g++ clang++; do
    "$compiler" -std=c++17 decltype.cpp -o declared
    timeout 5 ./declared
done
for code in 'decltype(missing) x;' 'using R = int&; R *p;' \
    'int main(){int n=1; decltype((n)) x=1;}' \
    'int main(){const int n=1; decltype(n) x=1; ++x;}' \
    'int main(){int x=1; decltype(auto) &ref=x;}' \
    'int main(){decltype(auto) x=x;}' \
    'decltype(auto) f(int &x){if(x) return (x);return 1;}' \
    'auto f(int x) -> decltype(y) {return x;}' 'int f() -> int;'; do
    echo "$code" >bad.cpp
    reject_source "$code"
done
echo 'Decltype, parenthesized names, declaration aliases and trailing results OK'

cp "$root"/tests/cxx17/state.h "$root"/tests/cxx17/state-*.cpp .
for compiler in "$tcpp" g++ clang++; do
    "$compiler" -std=c++17 state-main.cpp state-lib.cpp -o state
    timeout 5 ./state
    "$compiler" -std=c++17 state-lib.cpp state-main.cpp -o state
    timeout 5 ./state
done
for code in \
    'template<class T> auto v;' \
    'template<class T> constexpr int v; int f(){return v<int>;}' \
    'template<class T> int v = ;' \
    'template<int H, unsigned char... T> int v=H; int f(){return v<1,256>;}' \
    'template<int H, int... T> struct X {}; X<> x;' \
    'template<int H, int... H> struct X {};'
do
    echo "$code" >bad.cpp
    reject_source "$code"
done
echo 'Mutable variable template storage, cross-object identity and fixed value plus pack OK'

cp "$root/tests/cxx17/member-templates.cpp" .
for compiler in "$tcpp" g++ clang++; do
    if ! "$compiler" -std=c++17 member-templates.cpp -o member-templates; then
        nl -ba member-templates.cpp
        exit 1
    fi
    timeout 5 ./member-templates
done
for code in \
    'struct A{template<class T> int f(T*); template<class T> int f(T*&);}; int i(A &a, int *p){return a.f(p);}' \
    'struct A{template<class T> int f(T,int); template<class U> int f(int,U);}; int i=A{}.f(1,1);' \
    'struct A{template<class T> int f(T*); template<class U> int f(U*);};' \
    'struct A{int f(int)=delete; template<class T> int f(T){return 0;}}; int i=A{}.f(1);' \
    'struct A{template<class T> int f(T); int f;};' \
    'class A{int f(int); public: template<class T> int f(T);}; int i=A{}.f(1);' \
    'struct A{int f(int); template<class T> int f(T*) ;}; int i=A{}.f<>(1);' \
    'struct A{int f(int); template<class T> int f(T) const;}; int i=A{}.f(1L);' \
    'struct {int x;} a; struct {int x;} b; void f(){a=b;}' \
    'struct A{}; template<class T> int f(T *p){if constexpr(true) return *p; else return 1;} int g(){A a;return f(&a);}' \
    'template<class T> void f(T x){if constexpr(true) x[0];} void g(){f(1);}' \
    'template<class T> void f(T x){if constexpr(true) x(1);} void g(){f(1);}' \
    'template<class T> void f(T x){if constexpr(false) x[undeclared];} void g(){f(1);}' \
    'template<class T> void f(T x){if constexpr(false) x(undeclared);} void g(){f(1);}' \
    'template<class T> void f(T x){if constexpr(false) x[];} void g(){f(1);}' \
    'template<class T> void f(T x){if constexpr(false){int x=0; x[0];}} void g(){f(1);}' \
    'template<class T> void f(int x){if constexpr(false) x[0];} void g(){f<int>(1);}' \
    'template<class T> void f(T x){if constexpr(true) x.missing();} void g(){f(1);}' \
    'template<class T> void f(T x){if constexpr(false) x.missing(undeclared);} void g(){f(1);}' \
    'template<class T> void f(T x){if constexpr(false){int x=0; x.bad();}} void g(){f(1);}' \
    'template<class T> void f(int x){if constexpr(false) x.bad();} void g(){f<int>(1);}' \
    'class A{template<class T> void f(T){} }; void g(){A a; a.f(1);}' \
    'struct A{template<int> void f(){} }; void g(){const A a{}; a.f<2>();}' \
    'struct A{template<int> void f() && {} }; void g(){A a; a.f<2>();}' \
    'struct A{template<class T> void f(T){} }; void g(){A::f(1);}' \
    'struct A{template<class T> static void f(T) const {} };' \
    'struct A{}; template<class T> void A::f(T){}' \
    'struct A{template<class T> void f(T) &;}; template<class T> void A::f(T) &&{}' \
    'struct A{template<class T> int f(T);}; template<class T> void A::f(T){}' \
    'struct A{template<class T> int f(T);}; template<class T> int A::f(T*){return 1;}' \
    'struct A{template<class T> void f(T);}; template<class T> void A::f(T){} template<class T> void A::f(T){}' \
    'class A{template<class T> void f(T);}; template<class T> void A::f(T){} void g(A &a){a.f(1);}' \
    'struct A{template<class T> struct V{}; template<class T> void f(V<T>&){} }; struct B{template<class T> struct V{};}; void g(A &a,B::V<int>&v){a.f(v);}' \
    'struct A{template<class T> void f(T){} template<class U> void f(U){} };' \
    'template<class T> struct A{template<class T> void f(T){} }; A<int> a;' \
    'void g(){struct A{template<class T> void f(T){} };}' \
    'struct A{template<class T> void f(T){T::bad();} }; void g(){A a; a.f(1);}'
do
    echo "$code" >bad.cpp
    reject_source "$code"
done
echo 'Member templates, unnamed classes, discarded dependent members, cv/ref receivers and packs OK'

cp "$root/tests/cxx17/nested-templates.cpp" .
for compiler in "$tcpp" g++ clang++; do
    set -- -std=c++17
    if test "$compiler" = "$tcpp"; then set -- "$@" -I "$root/libcxx/include"
    else set -- "$@" -pedantic-errors; fi
    if ! "$compiler" "$@" nested-templates.cpp -o nested-templates; then
        if test "$compiler" = "$tcpp"; then "$compiler" "$@" -E nested-templates.cpp | nl -ba; fi
        exit 1
    fi
    timeout 5 ./nested-templates
done
for code in \
    'class A{template<class T> struct Hidden{};}; A::Hidden<int> x;' \
    'class A{template<class T> using Hidden=T;}; A::Hidden<int> x;' \
    'struct A{template<class T> struct N{};}; N<int> n;' \
    'struct A{template<class T> struct N{};}; struct B{template<class T> struct N{};}; void f(A::N<int> x){B::N<int> y=x;}' \
    'struct A{template<class T> struct N{}; int N;};' \
    'struct A{using N=int; template<class T> struct N{};};' \
    'struct A{template<class T> using N=T; template<class T> struct N{};};' \
    'struct A{template<class T> struct N{}; template<class U> void N(U){} };' \
    'template<class T> struct A{template<class U,class T> struct N{};}; A<int> a;' \
    'template<auto *P> struct X{}; X<2> bad;' \
    'int n; template<auto **P> struct X{}; X<&n> bad;' \
    'template<auto> struct X; template<auto *P> struct X<P>{}; template<auto *Q> struct X<Q>{};'
do
    echo "$code" >bad.cpp
    reject_source "$code"
done
echo 'Nested class and alias templates, owner isolation, access and pointer specializations OK'

cp "$root/tests/cxx17/template-overload.cpp" "$root/tests/cxx17/overload-provider.cpp" "$root/tests/cxx17/overload-consumer.cpp" .
for compiler in "$tcpp" g++ clang++; do
    "$compiler" -std=c++17 template-overload.cpp -o template-overload
    timeout 5 ./template-overload
    "$compiler" -std=c++17 -c overload-provider.cpp -o provider.o
    "$compiler" -std=c++17 -c overload-consumer.cpp -o consumer.o
    "$compiler" consumer.o provider.o -o overload-link
    timeout 5 ./overload-link
done
for code in \
    'template<class T> struct A{}; template<class T> struct B{}; template<class T> void f(A<T>){} void g(){f(B<int>{});}' \
    'template<class T> struct A{}; template<class T> void f(A<T>, A<T>){} void g(){f(A<int>{},A<int&>{});}' \
    'template<class T> void f(T,int){} template<class T> void f(int,T){} void g(){f(1,2);}' \
    'template<class T> void f(T*){} template<class T> void f(T,T){} void g(){f(1);}' \
    'template<class T> void f(T){} template<class U> void f(U){}' \
    'template<class T> void f(T){} template<class T> void f(const T){}' \
    'template<class T> void f(T){} template<class T> void f(T*){} auto p=&f<int>;' \
    'template<class T> int f(T){return 1;} template<class T> int f(T *p){return p->missing;} int g(int *p){return f(p);}' \
    'template<class T> int f(T,char) {return 1;} template<class T> int f(char,T) {return 2;} int g(){return f(1,2);}'
do
    echo "$code" >bad.cpp
    reject_source "$code"
done
echo 'Function template overloads, partial ordering, substitution failures and cross-unit instantiations OK'

cp "$root/tests/cxx17/template-forward.cpp" .
for compiler in "$tcpp" g++ clang++; do
    "$compiler" -std=c++17 template-forward.cpp -o template-forward
    timeout 5 ./template-forward
done
for code in \
    'template<class T> int f(T); template<class U> int f(U) {return U::missing;} int n(){return f(1);}' \
    'template<class T> int f(T); int n(){return f(1);} template<class U> int f(U) {return U::missing;}' \
    'template<class T=int> void f(); template<class U=int> void f(){}' \
    'template<class T> void f(T); template void f<int>(int);'
do
    echo "$code" >bad.cpp
    reject_source "$code"
done
echo 'Forward template calls, deferred bodies, renamed parameters and defaults OK'

class_errors=0
for code in \
    'template<class T>struct A;extern template struct A<int>;' \
    'template<class T>struct A{};extern template union A<int>;' \
    'template<class T>struct A{T n;};extern template int A<int>::n;' \
    'template<class T>struct A{static T n;};extern template long A<int>::n;' \
    'template<class T>struct A{static T n;};template int A<int>::n;' \
    'template<class T>struct A{static T n;};template<class T>T A<T>::n=1;template int A<int>::n;template int A<int>::n;' \
    'template<class T>struct A{A(T){}};template A<int>::A(long);' \
    'template<class T>struct A{operator T()const{return 1;}};template A<int>::operator long()const;' \
    'template<class T>struct A{T operator()(T n){return n;}};template int A<int>::operator()(long);' \
    'template<class T>struct A{T f(){return T::missing;}};extern template struct A<int>;template struct A<int>;'
do
    echo "$code" >bad.cpp
    (reject_source "$code") || class_errors=1
done
cp "$root"/tests/cxx17/extern-class* .
for part in lib main; do
    "$tcpp" -std=c++17 -c "extern-class-$part.cpp" -o "extern-class-$part.o"
    readelf -sW "extern-class-$part.o" >"$part.symbols"
done
# Four Ledger members, one Storage variable, four Ticket functions, one union member and four Parcel functions.
# Compare complete-object constructor/destructor entries, ignoring their base aliases.
awk '$7=="UND" && $3==0 && /Ledger.*(5total|5twice|3add|6adjust)E|Storage.*5countE|Ticket.*(C1|D1|cvi|cl)E|Code.*3getE|Parcel.*(C1|D1|ix|4read)E/ {print $8}' main.symbols | sort >imports
awk '$5=="WEAK" && $7!="UND" && $3>0 && /Ledger.*(5total|5twice|3add|6adjust)E|Storage.*5countE|Ticket.*(C1|D1|cvi|cl)E|Code.*3getE|Parcel.*(C1|D1|ix|4read)E/ {print $8}' lib.symbols | sort >exports
if test "$(wc -l <imports)" -ne 14 || ! cmp imports exports; then
    cat main.symbols lib.symbols >&2
    exit 1
fi
# An implicitly instantiated member template stays local to its caller.
if ! awk '$5=="LOCAL" && $7!="UND" && $3>0 && /Ledger.*local/ {found=1} END {exit !found}' main.symbols; then
    cat main.symbols >&2
    exit 1
fi
if grep -q 'Ledger.*local' lib.symbols; then exit 1; fi
echo '#include "extern-class.h"' >missing.cpp
echo 'int main(){return Storage<int>::count;}' >>missing.cpp
if "$tcpp" -std=c++17 missing.cpp -o missing 2>log || ! grep -q "undefined symbol" log; then
    cat log >&2
    exit 1
fi
"$tcpp" extern-class-main.o extern-class-lib.o -o combined
timeout 5 ./combined
"$tcpp" extern-class-lib.o extern-class-main.o -o combined
timeout 5 ./combined
for compiler in g++ clang++; do
    "$compiler" -std=c++17 -pedantic-errors extern-class-main.cpp extern-class-lib.cpp -o combined
    timeout 5 ./combined
done
test "$class_errors" -eq 0
echo 'Extern classes, static storage, special members and fourteen ELF imports OK'

cp "$root"/tests/cxx17/explicit* .
for part in lib main; do
    "$tcpp" -std=c++17 -c "explicit-$part.cpp" -o "explicit-$part.o"
done
# Each consumer reference must have a matching weak definition in the provider.
readelf -sW explicit-main.o | awk '$7=="UND" && /[$](fn|MR|KR|MO|KO|MM|KM)[$]/ {print $8}' | sort >imports
readelf -sW explicit-lib.o | awk '$5=="WEAK" && $7!="UND" && /[$](fn|MR|KR|MO|KO|MM|KM)[$]/ {print $8}' | sort >exports
if test "$(wc -l <imports)" -ne 12; then
    echo "Unexpected explicit template imports" >&2
    cat imports exports >&2
    exit 1
fi
test "$(grep -Fc 'rank$KM$' imports)" -eq 2
cmp imports exports
readelf -sW explicit-main.o | awk '$7=="UND" && /Select.*(3get|5bonus)E/ {print $8}' | sort >member-imports
readelf -sW explicit-lib.o | awk '$5=="WEAK" && $7!="UND" && $3>0 && /Select.*(3get|5bonus)E/ {print $8}' | sort >member-exports
if test "$(wc -l <member-imports)" -ne 3 || ! cmp member-imports member-exports; then
    readelf -sW explicit-main.o explicit-lib.o >&2
    exit 1
fi
echo "Explicit ordinary members: two ref-qualified definitions and one constexpr import OK"
"$tcpp" explicit-main.o explicit-lib.o -o explicit
timeout 5 ./explicit
"$tcpp" explicit-lib.o explicit-main.o -o explicit
timeout 5 ./explicit
for compiler in g++ clang++; do
    "$compiler" -std=c++17 -pedantic-errors explicit-main.cpp explicit-lib.cpp -o explicit
    timeout 5 ./explicit
done
for code in \
    'struct A{template<class T> void f(T) & {} }; template void A::f<int>(int) &&;' \
    'struct A{template<class T> void f(T) const {} }; template void A::f<int>(int);' \
    'struct A{template<class T> void f(T){} }; template void A::f<int>(long);' \
    'struct A{template<class T> void f(T){} }; template void A::f(int); template void A::f<int>(int);' \
    'template<class T> struct A{void f(T) & {} }; template void A<int>::f(int) &&;' \
    'template<class T>struct A{int bad()const{return T::missing;}};template int A<int>::bad()const;' \
    'template<class T>struct A{int bad()const;};template<class X>int A<X>::bad()const{return X::missing;}template int A<int>::bad()const;' \
    'template<class T>struct A{int f(){return 1;}};template int A<int>::f();template int A<int>::f();' \
    'template<class T>struct A{int f(){return 1;}};extern template long A<int>::f();' \
    'template<class T> T f(T t){return t;} template int f<int>(long);' \
    'template<class T> T &f(T &t){return t;} template int *f(int &);' \
    'template<class T> T f(T t){return t;} template long f(int);' \
    'template<class T> T f(T t){return t;} template int f(int); template int f<int>(int);' \
    'template<class T> void f(T &t){} template void f<int>(int &&);' \
    'template<class T> struct Box {}; template struct Box<int>; template struct Box<int>;' \
    'template<class T> int f(){return T::missing;} template int f<int>();'
do
    echo "$code" >bad.cpp
    reject_source "$code"
done
echo 'Explicit class, member and function instantiations, extern templates and fifteen ELF imports OK'

cp "$root/tests/cxx17/template-addresses.cpp" .
if ! "$tcpp" -std=c++17 -I "$root/libcxx/include" template-addresses.cpp -o template-addresses; then
    "$tcpp" -E -I "$root/libcxx/include" template-addresses.cpp | nl -ba
    exit 1
fi
timeout 5 ./template-addresses
for compiler in g++ clang++; do
    "$compiler" -std=c++17 -pedantic-errors template-addresses.cpp -o template-addresses
    timeout 5 ./template-addresses
done
for code in \
    'template<auto> struct X; template<class R,class...A,R(*F)(A...)> struct X<F>{}; X<3> x;' \
    'template<auto> struct X; template<class R,class...A,R(*F)(A...) noexcept> struct X<F>{}; int f(); X<f> x;' \
    'template<auto> struct X; template<class R,class...A,R(*F)(A...)> struct X<F>{}; template<class T,class...B,T(*G)(B...)> struct X<G>{};' \
    'template<class R,class...A,R(*F)(A...)> struct X{};' \
    'int f(int); constexpr int (*p)(int) noexcept = f;' \
    'int f(int); constexpr int (*p)(int)=f; static_assert(p(0)==0);' \
    'constexpr int f(int i){return i;} auto p=f; static_assert(p(0)==0);' \
    'constexpr int (*p)(int)=nullptr; static_assert(p(1)==1);' \
    'int f(int); int (*p)(int)=f; constexpr int (*q)(int)=p;' \
    'int f(int); template<auto> struct X{}; void g(){auto p=f; X<p> x;}' \
    'template<int *P> struct X {}; void f(){ int n; X<&n> x; }' \
    'struct A { int n; }; A a; template<int *P> struct X {}; X<&a.n> x;' \
    'template<const char *P> struct X {}; X<"bad"> x;' \
    'template<int (*F)(int)> struct X {}; int f(); X<f> x;' \
    'template<int *P> struct X {}; X<0> x;' \
    'const int n = 1; template<int *P> struct X {}; X<&n> x;'
do
    echo "$code" >bad.cpp
    reject_source "$code"
done
echo 'Template addresses, pointer packs, function identity and invalid arguments OK'

cp "$root/tests/cxx17/nontype-auto.cpp" .
if ! "$tcpp" -std=c++17 -I "$root/libcxx/include" nontype-auto.cpp -o nontype-auto; then
    nl -ba nontype-auto.cpp
    exit 1
fi
timeout 5 ./nontype-auto
for compiler in g++ clang++; do
    "$compiler" -std=c++17 -pedantic-errors nontype-auto.cpp -o nontype-auto
    timeout 5 ./nontype-auto
done
for code in \
    'template<auto> struct V{}; template<auto N> int f(V<N>,V<N>); int i=f(V<1>{},V<2>{});' \
    'template<auto> struct V{}; template<auto N> int f(V<N>,V<N>); int i=f(V<1>{},V<1L>{});' \
    'template<int> struct A{}; template<int> struct B{}; template<int N> int f(A<N>); int i=f(B<1>{});' \
    'template<auto> struct V{}; template<auto I, decltype(I) N> int f(V<N>); int i=f<1>(V<2L>{});' \
    'template<int> struct V{}; struct S{}; template<class T=S, typename T::type N> int f(V<N>); int i=f(V<2>{});' \
    'template<class> struct E; template<class T,T N> struct E<int[N]>{}; template<class U,U M> struct E<int[M]>{};' \
    'template<int> struct A{}; template<int> struct B{}; template<class> struct E; template<class T,T N> struct E<A<N>>{}; E<B<1>> e;' \
    'template<auto...> struct E; template<auto V> struct E<V>{}; E<> e;' \
    'template<auto...> struct E; template<auto V> struct E<V>{}; E<1,2> e;' \
    'struct X { auto a=1; };' 'struct X { static constexpr auto a; };' \
    'using Row=int[0];' 'using Row=int[-1];' 'using Row=int&[2];'
do
    echo "$code" >bad.cpp
    reject_source "$code"
done
# GCC accepts this multi-declarator class member in C++17 mode. Record
# both reference outcomes and check our consistency diagnostic separately.
echo 'struct X { inline static auto a=1,b=2L; };' >bad.cpp
for compiler in "$tcpp" g++ clang++; do
    status=0
    set -- -std=c++17 -fsyntax-only bad.cpp
    if test "$compiler" != "$tcpp"; then set -- -pedantic-errors "$@"; fi
    timeout 10 "$compiler" "$@" >out 2>log || status=$?
    echo "Static member auto consistency: $compiler exit $status"
    test "$status" -le 1
    if test "$compiler" = "$tcpp"; then
        test "$status" -eq 1
        grep -Fq 'inconsistent static auto initializer' log
    fi
done
echo 'Converted nested values, array bounds, singleton packs and non-type decltype OK'

cp "$root/tests/cxx17/template-defaults.cpp" .
"$tcpp" -std=c++17 -I "$root/libcxx/include" template-defaults.cpp -o template-defaults
timeout 5 ./template-defaults
for compiler in g++ clang++; do
    "$compiler" -std=c++17 -pedantic-errors template-defaults.cpp -o template-defaults
    timeout 5 ./template-defaults
done
for code in 'template<class T=int, class U> struct S{};' \
    'template<class T=int, class U> using A=T;' \
    'template<class T=int> struct S; template<class X=int> struct S{};' \
    'template<class... T=int> struct S{};' \
    'template<class T, int... N=42> struct S{};' \
    'template<class T> struct S{}; template<class T=int> struct S<T *>{};' \
    'template<class T, class U=typename T::type> struct S{}; S<int> x;' \
    'template<unsigned char N=256> struct S{}; S<> x;' \
    'template<class T=int, int N=3> struct S{}; S<long,> x;' \
    'template<class T> struct S{}; S<> x;' \
    'template<class T, class... U> void f(T, U... t){f(t...);} void g(){f(1);}'; do
    echo "$code" >bad.cpp
    reject_source "$code"
done
echo 'Template defaults, dependent arguments, declaration merging and discarded pack calls OK'

cp "$root/tests/cxx17/template-values.cpp" .
for compiler in "$tcpp" g++ clang++; do
    "$compiler" -std=c++17 template-values.cpp -o template-values
    timeout 5 ./template-values
done
for code in 'template<int N> int f(){return N;} int g(int i){return f<i>();}' \
    'template<unsigned N> int f(){return N;} int g(){return f<-1>();}' \
    'template<bool B> int f(){return 0;} int g(){return f<2>();}' \
    'template<class T, class U> int f(T,U,U){return 0;} int g(){return f(1,1L,2);}' \
    'template<class T, int N> int f(T){return N;} int g(){return f(1);}' \
    'template<int N> void f(){static_assert(N==0);} void g(){if constexpr(true) f<1>();}' \
    'template<int N> void f(){static_assert(N==0);} void g(){if constexpr(false) f<1>(); f<1>();}' \
    'template<int N> void f(int){} void g(){if constexpr(false) f<1>();}'; do
    echo "$code" >bad.cpp
    reject_source "$code"
done
echo 'Two-type deduction, integral and auto arguments, discarded calls and recursion OK'

cp "$root/tests/cxx17/namespaces.cpp" "$root/tests/cxx17/namespaces-lib.cpp" .
for file in namespaces namespaces-lib; do
    "$tcpp" -c "$file.cpp" -o "$file.o"
    g++ -std=c++17 -pedantic-errors -c "$file.cpp" -o "host-$file.o"
done
for lib in namespaces-lib.o host-namespaces-lib.o; do
    for app in namespaces.o host-namespaces.o; do
        g++ "$app" "$lib" -o qualified
        timeout 5 ./qualified
    done
done
"$tcpp" namespaces.o namespaces-lib.o -o qualified
timeout 5 ./qualified
for code in 'namespace n {int f();} int g(){return f();}' \
    'namespace n {int f();} int g(){{using n::f;} return f();}' \
    'namespace n::m {int x;} int y=n::x;' \
    'namespace n::m {int x;} int y=m::x;' \
    'namespace n {int m;} namespace n::m {}' \
    'namespace n::m {} namespace n {int m;}' \
    'namespace n::m {} using n::m;' \
    'namespace n:: {}' 'namespace n {using T = int;} T x;' 'namespace n {int a;} int x=n::b;'; do
    echo "$code" >bad.cpp
    reject_source "$code"
done
echo 'Namespace reopening, overloads, using declarations and cross-compiler linkage OK'

cp "$root/tests/cxx17/member-range.cpp" .
for compiler in "$tcpp" g++ clang++; do
    "$compiler" -std=c++17 member-range.cpp -o member-range
    timeout 5 ./member-range
    if ! "$compiler" -std=c++17 "$root/tests/cxx17/iterators.cpp" -o iterators; then
        nl -ba "$root/tests/cxx17/iterators.cpp"
        exit 1
    fi
    timeout 5 ./iterators
done
for code in 'struct A{struct B{int n;};}; B outside;' \
    'class A{struct B{int n;};}; A::B outside;' \
    'struct A{struct B{}; struct B{};};' \
    'struct X{friend int hidden(int i){return i;}}; int main(){return hidden(1);}' \
    'class X{int n; friend int read(X &);}; int read(const X &x){return x.n;}' \
    'struct S{}; struct R{int *begin(); S end();}; void f(R &r){for(auto x:r){}}' \
    'struct I{int &operator*(); bool operator!=(I);}; struct R{I begin(); I end();}; void f(R &r){for(auto x:r){}}' \
    'struct I{I &operator++(); bool operator!=(I);}; struct R{I begin(); I end();}; void f(R &r){for(auto x:r){}}' \
    'namespace ns{struct R{};} int *begin(ns::R &); int *end(ns::R &); void f(ns::R &r){for(auto x:r){}}' \
    'struct X { int *begin(); }; int f(X &x){for(auto v:x){} return 0;}' \
    'struct X { int begin(); int end(); }; int f(X &x){for(auto v:x){} return 0;}' \
    'struct X { int *begin(); int *end(); }; void f(const X &x){for(auto v:x){}}' \
    'struct X { const int *begin(); const int *end(); }; void f(X &x){for(auto &&v:x) ++v;}' \
    'struct X; static_assert(__is_trivial(X));'; do
    echo "$code" >bad.cpp
    reject_source "$code"
done
echo 'Range receiver order, iterators, sentinels, hidden friends and structured references OK'

cp "$root/tests/cxx17/matrix.cpp" "$root/tests/cxx17/matrix-lib.cpp" .
for file in matrix matrix-lib; do
    "$tcpp" -c "$file.cpp" -o "$file.o"
    g++ -std=c++17 -pedantic-errors -c "$file.cpp" -o "host-$file.o"
done
for lib in matrix-lib.o host-matrix-lib.o; do
    nm -g --defined-only "$lib" >matrix-symbols
    grep -Eq ' T _Z5firstRA3_Ki$' matrix-symbols
    grep -Eq ' T _Z5totalPA3_Kij$' matrix-symbols
    for app in matrix.o host-matrix.o; do
        g++ "$app" "$lib" -o grids
        timeout 5 ./grids
    done
done
"$tcpp" matrix.o matrix-lib.o -o grids
timeout 5 ./grids
for code in 'int a[2][] = {{1},{2}};' 'int a[2][2]={{1,2,3}};' \
    'int x[2][2]={1,2,3,4,5};' 'char x[][2]={"abc"};' \
    'void f(int a[][3]); int main(){ int x[2][4]; f(x); }' \
    'int main(){ int a[2]; int (&r)[3]=a; }' \
    'int main(){ int a[2][3]; int **p=a; }' \
    'int main(){ const int a[2][3]={}; int (*p)[3]=a; }'; do
    echo "$code" >bad.cpp
    reject_source "$code"
done
echo 'Multidimensional arrays, partial rows, row pointers, references and mixed ABI OK'

cp "$root/tests/cxx17/temporary.cpp" .
for compiler in "$tcpp" g++ clang++; do
    "$compiler" -std=c++17 temporary.cpp -o temporary
    timeout 5 ./temporary
done
for code in 'struct P{int x;}; int main(){auto &[x]=P{};}' \
    'struct P{int x;}; int main(){P{}.x = 1;}' \
    'struct P{int x;}; int main(){P &p=P{};}' \
    'struct P{int x;}; int main(){auto p=P(1);}' \
    'int main(){auto n=bool{2};}' 'int main(){auto n=int{1,2};}' \
    'using B=unsigned char; int f(int x){return B{x};}'; do
    echo "$code" >bad.cpp
    reject_source "$code"
done
echo 'Functional conversions, direct initialization and trivial aggregate temporaries OK'

cp "$root/tests/cxx17/static-members.h" "$root/tests/cxx17/static-main.cpp" "$root/tests/cxx17/static-lib.cpp" .
for file in static-main static-lib; do
    "$tcpp" -std=c++17 -c "$file.cpp" -o "$file.o"
    g++ -std=c++17 -pedantic-errors -c "$file.cpp" -o "host-$file.o"
done
for app in static-main.o host-static-main.o; do
    for lib in static-lib.o host-static-lib.o; do
        g++ "$app" "$lib" -o members
        timeout 5 ./members
    done
done
"$tcpp" static-main.o static-lib.o -o members
timeout 5 ./members
clang++ -std=c++17 -pedantic-errors static-main.cpp static-lib.cpp -o members
timeout 5 ./members
for code in 'class A{static constexpr int x=1;}; int n=A::x;' \
    'class A{static int f(){return 1;}}; int f(){return A::f();}' \
    'struct A{int x; static int f(){return x;}};' \
    'struct A{static int f() const;};' 'struct A{static A();};' \
    'struct A{static constexpr int x;};' 'struct A{int x; static int x;};' \
    'struct A{inline int x;};' 'struct A{static int x=2;};' \
    'struct A{static int x;}; long A::x;' \
    'struct A{int x;}; int f(){return A::x;}'; do
    echo "$code" >bad.cpp
    reject_source "$code"
done
echo 'Static members, constexpr calls, object evaluation and shared storage across compilers OK'

cp "$root/tests/cxx17/return-record.h" "$root/tests/cxx17/return-main.cpp" "$root/tests/cxx17/return-lib.cpp" .
for file in return-main return-lib; do
    "$tcpp" -std=c++17 -c "$file.cpp" -o "$file.o"
    g++ -std=c++17 -pedantic-errors -c "$file.cpp" -o "gcc-$file.o"
    clang++ -std=c++17 -pedantic-errors -c "$file.cpp" -o "clang-$file.o"
done
for app in return-main.o gcc-return-main.o clang-return-main.o; do
    for lib in return-lib.o gcc-return-lib.o clang-return-lib.o; do
        echo "Checking aggregate returns from $lib into $app"
        g++ "$app" "$lib" -o records
        timeout 5 ./records
    done
done
"$tcpp" return-main.o return-lib.o -o records
timeout 5 ./records
for code in 'struct A{int x;}; struct B{int x;}; A f(){return B{1};}' \
    'struct A{int x;}; A f(){return {1,2};}' \
    'struct A{int x;}; A f(); int g(){A &a=f(); return a.x;}' \
    'struct A{int x;}; A f(); int g(){auto &[v](f()); return v;}' \
    'struct A{int x;}; A f(); int g(){f().x=1;return 0;}'; do
    echo "$code" >bad.cpp
    reject_source "$code"
done
echo 'Aggregate return ABI, cleanups, direct decomposition and temporary ranges OK'

cp "$root/tests/cxx17/member-defaults.cpp" .
"$tcpp" -I "$root/libcxx/include" -std=c++17 -c member-defaults.cpp -o defaults.o
readelf -rW defaults.o | grep -F ".rela.data"
readelf -rW defaults.o | grep -E 'R_X86_64_64 .*table \+ '
"$tcpp" defaults.o -o defaults
timeout 5 ./defaults
for compiler in g++ clang++; do
    "$compiler" defaults.o -o linked
    timeout 5 ./linked
    "$compiler" -pedantic-errors -std=c++17 member-defaults.cpp -o reference
    timeout 5 ./reference
done
for code in 'struct A{mutable const int n=2;};' 'struct A{mutable int &n;};' \
    'struct A{mutable static int n;};' 'struct A{mutable int f();};' \
    'struct A{int x{1.5};};' 'struct A{unsigned char n{256};};' \
    'struct A{int n{1,2};};' 'struct A{int &r=4;};' \
    'struct A{const int n=3; int &r=n;};' \
    'struct A{int n=3;int &r=n;};void f(A &x,A &y){x=y;}' \
    'struct A{int x=3;mutable int y=0;};void f(const A&a){a.x=2;}' \
    'struct A{mutable int n=3;};constexpr A a{}; static_assert(a.n==3);'; do
    echo "$code" >bad.cpp
    reject_source "$code"
done
echo 'Default member initialization, mutable fields and static reference relocation OK'

cp "$root/tests/cxx17/reference-fields.cpp" .
for compiler in "$tcpp" g++ clang++; do
    "$compiler" -std=c++17 reference-fields.cpp -o references
    timeout 5 ./references || { status=$?; echo "$compiler reference-fields returned $status"; exit "$status"; }
    "$compiler" -std=c++17 -DCOPY_LIST_RESULT reference-fields.cpp -o copy-list-result
    status=0
    timeout 5 ./copy-list-result || status=$?
    echo "$compiler aggregate prvalue lifetime returned $status"
    # Ubuntu Clang can destroy the referent at the semicolon (DR 1697).
    if test "$compiler" = clang++ && test "$status" -eq 10; then continue; fi
    test "$status" -eq 0
done
for code in 'struct V{int &x;}; int f(){V a;return 0;}' \
    'struct V{int &&x;}; void f(int &n){V v{n};}' \
    'struct V{int &&x;}; void f(V &v){V other=v;}' \
    'struct V{int &&x;}; void g(V); void f(V &v){g(v);}' \
    'struct V{int &&x;}; void f(V &v){auto [x]=v;}' \
    'struct V{int &&x;}; void f(V &v){decltype(v.x) value=v.x;}' \
    'struct V{int &&x; V(int &n):x(n){} };' \
    'struct V{int &&x;}; void f(){V v{};}' \
    'struct V{int &x;}; int f(){V a{};return 0;}' \
    'struct V{int &x;}; int f(){V a{2};return 0;}' \
    'struct V{int &x;}; int f(){const int n=2;V a{n};return 0;}' \
    'struct V{int &x;}; void f(V &a, V &b){a=b;}' \
    'struct V{int &x;}; void f(int &x){V a[2]={{x}};}' \
    'struct V{int &x; V(){} };' \
    'struct V{int &x; V():x(2){} };' \
    'void f(){struct S{int x;};} S outside;' \
    'void f(){int a[1]={};struct A{};auto [A]=a;}' \
    'void f(){int a[1]={};auto [A]=a;struct A{};}' \
    'struct V{int &x;}; void f(V v){auto [A]=v;struct A{};}' \
    'struct V{const int &x;}; void f(V &a){++a.x;}'; do
    echo "$code" >bad.cpp
    reject_source "$code"
done
echo 'Reference fields, constructor binding, structured aliases and local record scopes OK'

cp "$root/tests/cxx17/class-patterns.cpp" .
for compiler in "$tcpp" g++ clang++; do
    "$compiler" -std=c++17 class-patterns.cpp -o patterns
    timeout 5 ./patterns
done
for code in 'template<class,class> struct S; template<class T> struct S<T,T>{}; S<int,long> x;' \
    'template<class,class> struct S{}; template<class T> struct S<T,int>{}; template<class U> struct S<U,int>{};' \
    'template<class,class> struct S{}; template<class T> struct S<int,T>{}; template<class T> struct S<T,long>{}; S<int,long> s;' \
    'template<class,class> struct S{}; template<class T> struct S<T,T>{}; template<class T> struct S<T,int>{}; S<int,int> s;' \
    'template<class> struct S; template<int> struct S{};' \
    'int g(); int g(int); template<class> void f(){if constexpr(g){}}' \
    'int g(); int g(int); template<class T> void f(){while(!g){}}' \
    'template<class T,T V> struct Val{}; Val<unsigned char, 256> bad;' \
    'template<class T,T V> constexpr T val=V; int n=val<bool,2>;' \
    'template<class T> constexpr int width=sizeof(T); void f(){width<int> = 1;}' \
    'template<bool> struct Flag{}; Flag<2> value;' \
    'template<int N> struct Box{}; int n; Box<n> value;' \
    'template<class T> struct S{}; template<class U> struct S{};'; do
    echo "$code" >bad.cpp
    reject_source "$code"
done
echo 'Class forward declarations, repeated-type specialization and integral class arguments OK'

cp "$root/tests/cxx17/constant-members.cpp" .
for compiler in "$tcpp" g++ clang++; do
    "$compiler" -std=c++17 constant-members.cpp -o constant-members
    timeout 5 ./constant-members
done
for code in 'struct P{int x;}; int n; constexpr P p{n};' \
    'struct P{int x;}; void f(int n){constexpr P p{n};}' \
    'struct P{int x;}; constexpr P p{p.x};' \
    'struct P{int x; constexpr int read() const{return x;}}; P p{1}; static_assert(p.read()==1);' \
    'struct P{int x; constexpr int read() const{return x;}}; int n; static_assert(P{n}.read()==1);' \
    'struct P{int x;}; constexpr P p{1}; void f(){p.x=2;}'; do
    echo "$code" >bad.cpp
    reject_source "$code"
done
echo 'Constant aggregates, member evaluation, nested calls and runtime reads OK'

cp "$root/tests/cxx17/constant-constructors.cpp" .
for compiler in "$tcpp" g++ clang++; do
    if ! "$compiler" -std=c++17 -c constant-constructors.cpp -o constructors.o; then
        nl -ba constant-constructors.cpp
        exit 1
    fi
    readelf -SW constructors.o >sections
    if grep -E '\.(init_array|ctors)\b' sections; then exit 1; fi
    "$compiler" constructors.o -o constructors
    timeout 5 ./constructors || { status=$?; echo "$compiler constant construction returned $status"; exit "$status"; }
done
# Indirect delegation cycles are ill-formed, no diagnostic required.
# TinyCPP promises a diagnostic even when a reference compiler accepts.
echo 'struct A{A():A(1){} A(int):A(2L){} A(long):A(){}};' >bad.cpp
status=0
timeout 10 "$tcpp" -std=c++17 -fsyntax-only bad.cpp >out 2>log || status=$?
test "$status" = 1 && grep -Fq 'constructor delegation cycle' log || { cat log >&2; exit 1; }
for code in 'struct A{int n; constexpr A(){} };' \
    'int g(); constexpr int f(...){return 0;} static_assert(f(g())==0);' \
    'int n; constexpr int f(int i,...){return i;} constexpr int x=f(42,n);' \
    'constexpr int f(int i,...){return i;} constexpr int x=f(42,1/0);' \
    'template<int... V>struct A{static constexpr int x[1]={};}; template<int... N>constexpr int A<N...>::y[];' \
    'template<int... V>struct A{static constexpr int x[1]={};}; template<int... N>constexpr long A<N...>::x[];' \
    'template<int... V>struct A{static constexpr int x[1]={};}; template<long... N>constexpr int A<N...>::x[];' \
    'template<int... V>struct A{static constexpr int x[1]={};}; template<int... N>constexpr int A<N...>::x[]={1};' \
    'template<int... V>struct A{}; template<int... V>struct B{}; struct C{template<int... V>C(A<V...>){} }; C c=B<1>();' \
    'struct V{const int *p;}; int n[1]; constexpr V v{n}; static_assert(*v.p==0);' \
    'struct V{const int *p;}; constexpr int n[1]={}; constexpr V v{n+1}; static_assert(*v.p==0);' \
    'struct V{const int *p;}; constexpr V f(){int n[2]={};return V{n};} constexpr V v=f();' \
    'struct V{mutable const int *p;}; constexpr int n[1]={}; constexpr V v{n}; static_assert(*v.p==0);' \
    'struct A{int n; int extra=2; A()=default; constexpr A(int v):A(){n+=v+extra;}}; constexpr A a(40);' \
    'struct A{int n; A()=default; constexpr A(int):A(){}}; constexpr A a;' \
    'struct A{A():A(){}};' \
    'struct A{int x; A(int n):x(n){} A():A(1),x(2){}};' \
    'struct A{int x; A(int n):x(n){} A():x(2),A(1){}};' \
    'struct A{A(int)=delete; A():A(1){}};' \
    'struct A{int x; A(int n):x(n){} constexpr A():A(1){}}; constexpr A a{};' \
    'struct A{int x; constexpr A(int n):x(n){} constexpr A():A{1.5}{}};' \
    'struct A{int n; constexpr A(int x):n(x){} }; struct B{A a;}; int x; constexpr B b{A(x)};' \
    'struct A{int n; constexpr A(int x):n(x){} }; A f(){return A(42);} constexpr auto x=f();' \
    'struct A{int n;}; constexpr A f(int x){return {42/x};} constexpr A x=f(0);' \
    'struct A{int n;}; constexpr int f(const A &x){return x.n;} A a{1}; static_assert(f(a)==1);' \
    'struct A{int n;}; constexpr A f(int n){return f(n+1);} constexpr A x=f(1);' \
    'struct A{int n; constexpr A(int x):n(x){} ~A(){} }; struct B{A a;}; constexpr B b{A(1)};' \
    'struct A{int x,y; constexpr A(int i):x(i?i:y),y(1){} }; constexpr A a(0);' \
    'struct A{int n; A(int x):n(x){} }; constexpr A a(1);' \
    'struct A{int n; constexpr A(int x):n(x){} }; int k; constexpr A a{k};' \
    'struct A{int n; constexpr A(int x):n(x){} }; void f(int x){constexpr A a{x};}' \
    'struct A{int n; constexpr A(int x):n(42/x){} }; constexpr A a(0);' \
    'struct A{int n; constexpr A(int x):n(x){} ~A(){} }; constexpr A a(1);' \
    'struct A{constexpr ~A(){} };' \
    'struct A{const int n; constexpr A(int x):n(x){} }; void f(A &a,A &b){a=b;}' \
    'struct A{int n; constexpr A(int x):n(x){} }; constexpr A a(1); void f(){a.n=3;}'; do
    echo "$code" >bad.cpp
    reject_source "$code"
done
echo 'Constant construction, direct field updates, static data and runtime construction OK'

cp "$root"/tests/cxx17/conversion-* .
for file in conversion-main conversion-lib; do
    "$tcpp" -std=c++17 -c "$file.cpp" -o "$file.o"
    g++ -std=c++17 -pedantic-errors -c "$file.cpp" -o "gcc-$file.o"
    clang++ -std=c++17 -pedantic-errors -c "$file.cpp" -o "clang-$file.o"
done
for app in conversion-main.o gcc-conversion-main.o clang-conversion-main.o; do
    for lib in conversion-lib.o gcc-conversion-lib.o clang-conversion-lib.o; do
        echo "Checking scalar and reference conversion ABI $app $lib"
        g++ "$app" "$lib" -o conversion-app
        timeout 5 ./conversion-app
    done
done
"$tcpp" conversion-main.o conversion-lib.o -o conversion-app
timeout 5 ./conversion-app
for compiler in "$tcpp" g++ clang++; do
    "$compiler" -std=c++17 conversion-templates.cpp -o conversion-templates
    timeout 5 ./conversion-templates || { status=$?; echo "$compiler conversion templates returned $status"; exit "$status"; }
    "$compiler" -std=c++17 conversion-qualified.cpp -o conversion-qualified
    timeout 5 ./conversion-qualified || { status=$?; echo "$compiler qualified conversions returned $status"; exit "$status"; }
    "$compiler" -std=c++17 conversion-arguments.cpp -o conversion-arguments
    timeout 5 ./conversion-arguments || { status=$?; echo "$compiler conversion arguments returned $status"; exit "$status"; }
    "$compiler" -std=c++17 conversion-return.cpp -o conversion-return
    status=0
    timeout 5 ./conversion-return || status=$?
    if test "$compiler" = clang++ && test "$status" -eq 10; then
        echo 'Clang selected Copy(const Input &) in the C++17 return probe'
    elif test "$status" -ne 0; then
        echo "$compiler implicit move returned $status"
        exit "$status"
    fi
done
for code in \
    'struct A{}; struct B{B(A&&);}; B f(A& a){return a;}' \
    'struct A{}; struct B{B(A&&);}; B f(){static A a; return a;}' \
    'struct A{}; struct B{B(A&&);}; B f(const A a){return a;}' \
    'struct A{}; struct B{B(A&&);}; struct H{A a;}; B f(H h){return h.a;}' \
    'struct A{}; struct B{B(A&&);}; B f(A a,A b,bool c){return c?a:b;}' \
    'struct A{}; struct B{explicit B(A&&);}; B f(A a){return a;}' \
    'struct B{}; struct A{operator B() &&;}; B f(A& a){return (a);}' \
    'template<class T>struct X{}; template<class T>struct X<T&>; X<int&> x;' \
    'template<class T>struct X{}; template<class T>struct X<T&>; template<class U>struct X<U&>{}; template<class V>struct X<V&>{};' \
    'template<class A,class B,class C> struct Box{}; Box<int,int> x;' \
    'template<class A,class B=int,class C> struct Box{};' \
    'template<class A,class B,class B> struct Box{};' \
    'template<class A,class B,class C> struct Box; template<class A,class B> struct Box{};' \
    'template<class A,class B,class C=int> struct Box; template<class X,class Y,class Z=int> struct Box{};' \
    'template<class A> struct X{int f();}; template<class B> int X<B>::g(){return 1;}' \
    'template<class A> struct X{int f();}; template<class B> int X<B>::f() const{return 1;} X<int> x;' \
    'template<class T> struct X{int f();}; template<class T> int X<T>::f(){return T::missing;} int test(){X<int> x;return x.f();}' \
    'struct X{operator int()=delete;}; void f(){auto p=&X::operator int;}' \
    'class X{operator int();}; void f(){auto p=&X::operator int;}' \
    'struct X{operator int() const;}; void f(){int (X::*p)()=&X::operator int;}' \
    'struct X{operator int(); operator int() const;}; void f(){auto p=&X::operator int;}' \
    'struct X{operator int();}; struct Y{int f(){return X::operator int();}};' \
    'struct A{template<class T> static operator T();};' \
    'struct A{template<class T> operator T(int);};' \
    'struct A{template<class T> operator T(...);};' \
    'struct A{template<class T> operator auto(){return 1;}}; int f(A a){return a;}' \
    'struct A{template<class T> operator T() -> int;};' \
    'struct A{template<class T> explicit operator T();}; int f(A a){return a;}' \
    'struct A{template<class T> operator T()=delete; operator bool();}; int f(A a){return a;}' \
    'class A{template<class T> operator T();}; int f(A a){return a;}' \
    'struct A{template<class T> operator T&();}; int f(A a){return a.operator int();}' \
    'struct A{template<class T> operator const T*();}; int *f(A a){return a;}' \
    'struct A{template<class T> operator T*();}; int f(A a){return *a;}' \
    'struct A{template<class T> operator T() &&;}; long f(A &a){return a;}' \
    'struct A{template<class T> operator T();}; void f(int); void f(long); void test(A a){f(a);}' \
    'struct A{template<class T> operator T();}; template<class U> A::operator U*(){return 0;}' \
    'struct A{template<class T> operator T(); template<class U> operator U();};' \
    'struct A{}; struct B{explicit operator A();}; A f(B b){return b;}' \
    'struct S; struct T{T(const S&);}; struct S{operator T()=delete;}; void test(){T t(S{});}' \
    'struct S; struct T{T(const S&);}; struct S{operator T()const;}; void test(S s){T t=s;}' \
    'struct A{}; struct B{operator A()=delete;}; void f(B b){A a=b;}' \
    'struct A{operator const int&();}; void f(int&); void test(A a){f(a);}' \
    'struct A{operator int&();}; void f(int&&); void test(A a){f(a);}' \
    'struct A{operator int&&();}; void f(int&); void test(A a){f(a);}' \
    'struct A{explicit operator int&();}; int& test(A &a){return a;}' \
    'struct A{operator int&()=delete;}; void test(A a){int &n=a;}' \
    'struct A{operator int&() &&;}; void test(A a){int &n=a;}' \
    'struct A{operator int&();}; void test(A a){int *p=a;}' \
    'struct A{operator int&();}; void test(A a){long &n=a;}' \
    'struct X{}; struct A{operator const X&();}; void test(A a){X &n=a;}' \
    'struct A{explicit A(int);}; void f(A); void test(){f(1);}' \
    'struct A{A(int)=delete;}; void f(A); void test(){f(1);}' \
    'class A{A(int);}; void f(A); void test(){f(1);}' \
    'struct A{A(int);}; void f(A&); void test(){f(1);}' \
    'struct A{A(int);}; struct B{B(A);}; void f(B); void test(){f(1);}' \
    'struct A{operator int();}; struct B{B(int);}; void f(B); void test(A a){f(a);}' \
    'struct A{A(int);}; struct B{B(long);}; void f(A); void f(B); void test(){f(1);}' \
    'struct A{operator int();operator long();}; void f(int); void f(long); void test(A a){f(a);}' \
    'struct A{operator int();operator long();}; double test(A a){return a;}' \
    'struct A{explicit operator int*() const;}; void f(int*); void test(A a){f(a);}' \
    'struct A{operator int*() &&;}; void f(int*); void test(A a){f(a);}' \
    'struct A{operator const int*();}; void f(int*); void test(A a){f(a);}' \
    'struct A{operator int*();operator long*();}; void test(A a){*a;}' \
    'struct A{explicit operator int*();}; int test(A a){return a[0];}' \
    'struct A{int *p;}; int test(A a){return *a;}' \
    'bool test(){return nullptr;}'
do
    echo "$code" >bad.cpp
    reject_source "$code"
done
# N4659 [conv.bool], [dcl.init] and [over.match.conv]. Record which
# direction each reference compiler accepts. TinyCPP must diagnose the
# copy-initialization and execute direct initialization with side effects.
for compiler in "$tcpp" g++ clang++; do
    set -- -std=c++17
    if test "$compiler" != "$tcpp"; then set -- "$@" -pedantic-errors; fi
    status=0
    timeout 10 "$compiler" "$@" -DPASS_ARGUMENT -fsyntax-only conversion-bool.cpp >out 2>log || status=$?
    echo "nullptr_t conversion to bool argument $compiler status $status"
    if test "$compiler" = "$tcpp"; then
        test "$status" = 1 && grep -Fq 'no viable scalar conversion' log || { cat log >&2; exit 1; }
    elif test "$status" -gt 1; then
        cat log >&2
        exit 1
    fi
    status=0
    timeout 10 "$compiler" "$@" conversion-bool.cpp -o conversion-bool >out 2>log || status=$?
    echo "nullptr_t conversion to direct bool $compiler status $status"
    if test "$status" = 0; then
        timeout 5 ./conversion-bool
    elif test "$compiler" = "$tcpp" || test "$status" -ne 1; then
        cat log >&2
        exit 1
    else
        head -n 3 log
    fi
done
echo 'Scalar and reference conversion ABI, single user conversion, constructor selection and lifetime OK'

cp "$root/tests/cxx17/conversions.cpp" .
for compiler in "$tcpp" g++ clang++; do
    "$compiler" -std=c++17 conversions.cpp -o conversions
    timeout 5 ./conversions
done
"$tcpp" -c conversions.cpp -o conversions.o
readelf -sW conversions.o >conversion-symbols
grep -q '_ZNK6NumbercviEv' conversion-symbols
grep -q '_ZNK4FlagcvbEv' conversion-symbols
for code in 'struct X{explicit operator bool(){return true;}}; bool f(X x){return x;}' \
    'struct X{explicit operator bool(){return true;}}; void f(X x){bool b=x;}' \
    'struct X{operator bool(int);};' 'struct X{static operator int();};' \
    'struct X{operator int(){return 1;}}; int f(const X &x){return x;}' \
    'class X{operator int(){return 1;}}; int f(X x){return x;}' \
    'struct X{}; int f(X x){if(x)return 1;return 0;}'; do
    echo "$code" >bad.cpp
    reject_source "$code"
done
echo 'Integer and explicit boolean conversions, short circuit, access and ABI OK'

cp "$root/tests/cxx17/rvalue.h" "$root/tests/cxx17/rvalue-main.cpp" "$root/tests/cxx17/rvalue-lib.cpp" .
for file in rvalue-main rvalue-lib; do
    "$tcpp" -I "$root/libcxx/include" -std=c++17 -c "$file.cpp" -o "$file.o"
    g++ -std=c++17 -pedantic-errors -c "$file.cpp" -o "gcc-$file.o"
    clang++ -std=c++17 -pedantic-errors -c "$file.cpp" -o "clang-$file.o"
done
for app in rvalue-main.o gcc-rvalue-main.o clang-rvalue-main.o; do
    for lib in rvalue-lib.o gcc-rvalue-lib.o clang-rvalue-lib.o; do
        echo "Checking rvalue references from $lib into $app"
        g++ "$app" "$lib" -o rvalues
        timeout 5 ./rvalues
    done
done
"$tcpp" rvalue-main.o rvalue-lib.o -o rvalues
timeout 5 ./rvalues
for code in 'void f(){int i=0; int &&r=i;}' \
    'void f(int *p){reinterpret_cast<int>(p);}' \
    'void f(const int *p){reinterpret_cast<char *>(p);}' \
    'void f(const int &x){reinterpret_cast<int &>(x);}' \
    'void f(){reinterpret_cast<int *>(nullptr);}' \
    'void f(){reinterpret_cast<long>(1);}' \
    'void f(){const_cast<int &>(1);}' \
    'void f(int *p){const_cast<long *>(p);}' \
    'void f(const int *p){const_cast<long &>(*p);}' \
    'void f(){const_cast<int *>(0);}' \
    'int x; static_assert(reinterpret_cast<unsigned long>(&x) != 0);' \
    'struct A{void f() &;}; void g(){A{}.f();}' \
    'struct A{void f() &&;}; void g(A &&a){a.f();}' \
    'struct A{void f() const &&;}; void g(const A &a){a.f();}' \
    'struct A{void f() &; void f() const;};' \
    'struct A{void f() const; void f() &&;};' \
    'struct A{void f() &;}; void A::f() && {}' \
    'struct A{void f() &; void f() &;};' \
    'struct A{void f() const && &;};' \
    'struct A{A() &;};' 'struct A{~A() &&;};' \
    'struct A{static void f() &&;};' 'void f() &;' \
    'void f(){int i=0; const int &&r=i;}' \
    'void f(int &&); void g(int &&n){f(n);}' \
    'void f(){int i=0; int &r=static_cast<int &&>(i);}' \
    'void f(){const int i=0; int &&r=static_cast<int &&>(i);}' \
    'void f(){int i=0; static_cast<int &&>(i)=1;}' \
    'int &&f(int &n){return n;}' 'void f(){void &&r=0;}'; do
    echo "$code" >bad.cpp
    reject_source "$code"
done
# GCC folds the same-type cast before checking this constant expression.
# Require the C++17 restriction on TinyCPP independently of GCC's behavior.
echo 'static_assert(reinterpret_cast<int>(1) == 1);' >bad.cpp
status=0
timeout 10 "$tcpp" -std=c++17 -fsyntax-only bad.cpp >out 2>log || status=$?
test "$status" -eq 1 && grep -Fq '[ERROR]' log || { cat log >&2; exit 1; }
echo 'Rvalue references, qualified members, pointer casts, forwarding, move constructors and mixed ABI OK'

cp "$root/tests/cxx17/packs.cpp" .
"$tcpp" -I "$root/libcxx/include" -std=c++17 packs.cpp -o packs
timeout 5 ./packs
for compiler in g++ clang++; do
    "$compiler" -pedantic-errors -std=c++17 packs.cpp -o reference-packs
    timeout 5 ./reference-packs
done
for code in 'constexpr int f(const int *p){return *p;} static_assert(f(nullptr)==0);' \
    'int x; constexpr int f(int *p){return *p;} static_assert(f(&x)==0);' \
    'int x; constexpr int f(int &n){return ++n;} static_assert(f(x)==1);' \
    'void f(){auto g=[](auto &... xs){(++xs,...);}; g(1);}' \
    'void f(){auto g=[](auto... xs){return (xs + ...);}; g();}' \
    'void f(){int n=0; auto g=[n...]{return n;};}' \
    'void f(){auto g=[](auto... xs){return xs;}; g(1);}' \
    'void sink(...); void f(){[](auto... xs){[]{sink(xs...);}();}(1);}' \
    'void f(){[](auto... xs){[]{return sizeof...(missing);}();}(1);}' \
    'template<class... T> auto f(T... xs){return (... + xs);} int g(){return f();}' \
    'template<class... T> auto f(T... xs){return (xs + ... * 1);} int g(){return f(1);}' \
    'template<class... T> auto f(T... xs){return (xs + ... + xs);} int g(){return f(1);}' \
    'template<class... T> auto f(T... xs){return (1 + ... + 2);} int g(){return f(1);}' \
    'template<class... T> auto f(T... xs){return (xs * 2 + ...);} int g(){return f(1);}' \
    'template<class... T> int f(T... xs){return xs;} int g(){return f(1);}' \
    'template<class... T> int f(T... xs){return sizeof...(unknown);} int g(){return f(1);}' \
    'template<class... T> int f(T... xs){return 1;} int g(){return f<int,int>(1);}' \
    'template<class... T> int f(T &... xs){return 1;} int g(){return f(1);}' \
    'template<class... T> int f(T... xs){return (1 + ... + xs);} int g(){return f(1, (void)0);}'; do
    echo "$code" >bad.cpp
    reject_source "$code"
done
echo 'Variadic templates, forwarding, constexpr folds, short circuit and expansion order OK'

cp "$root/tests/cxx17/base-packs.cpp" .
"$tcpp" -I "$root/libcxx/include" -std=c++17 base-packs.cpp -o base-packs
timeout 5 ./base-packs
for compiler in g++ clang++; do
    "$compiler" -pedantic-errors -std=c++17 base-packs.cpp -o reference-base-packs
    timeout 5 ./reference-base-packs
done
for code in 'struct B{}; template<class... T> struct X:T...{}; X<B,B> x;' \
    'struct B{}; template<class... T> struct X:B,T...{}; X<B> x;' \
    'struct B; template<class... T> struct X:T...{}; X<B> x;' \
    'template<class... T> struct X:T...{}; X<int> x;' \
    'struct B{}; template<class... T> struct X:B...{}; X<> x;' \
    'struct B{}; template<class... T> struct X:T...{ X():T()...,B(){} }; void f(){ X<B> x; }' \
    'struct A{int n;};struct B{int n;};template<class... T> struct X:T...{}; int f(X<A,B> &x){return x.n;}' \
    'template<class T>struct B{}; struct X:B<int>{ X():B<long>(){} };'; do
    echo "$code" >bad.cpp
    reject_source "$code"
done
echo 'Base pack expansion, template initializers and ambiguous member rejection OK'

cp "$root/tests/cxx17/array-packs.cpp" .
"$tcpp" -I "$root/include" -I "$root/libcxx/include" -std=c++17 array-packs.cpp -o array-packs
timeout 5 ./array-packs
for compiler in g++ clang++; do
    "$compiler" -pedantic-errors -std=c++17 array-packs.cpp -o reference-array-packs
    timeout 5 ./reference-array-packs
done
for code in \
    'struct A{int x;};constexpr A a[]={{1}};constexpr const A &get(int i){return a[i];} static_assert(get(1).x==0);' \
    'struct A{int x;};constexpr const A &get(){constexpr A a[]={{1}};return a[0];} static_assert(get().x==1);' \
    'struct A{int x;};template<int... I> void f(){A a[1]={A{I}...};} void g(){f<1,2>();}' \
    'struct A{int x;};struct B{int x;};template<int... I> void f(){A a[]={B{I}...};} void g(){f<1>();}' \
    'template<int... I> void f(const int *p){int *a[]={(p+I)...};} void g(){f<0,1>(nullptr);}' \
    'template<int... I> void f(){unsigned char a[]={I...};} void g(){f<1,256>();}' \
    'struct A{int x;};template<int... I> void f(){A a[]={A{I}...};} void g(){f<>();}'; do
    echo "$code" >bad.cpp
    reject_source "$code"
done
echo 'Array pack bounds, records, pointers and evaluation order OK'

cp "$root/tests/cxx17/pack-bound.cpp" .
for compiler in "$tcpp" g++ clang++; do
    status=0
    timeout 10 "$compiler" -std=c++17 pack-bound.cpp -o pack-bound 2>log || status=$?
    if test "$compiler" = clang++ && test "$status" = 1 &&
       grep -Fq 'array without known bound' log && test "$(grep -c 'error:' log)" = 1; then
        echo "Clang reports unknown array bound during pack expansion"
        continue
    fi
    test "$status" = 0 || { cat log >&2; exit 1; }
    timeout 5 ./pack-bound
done
cp "$root/tests/cxx17/class-packs.cpp" .
"$tcpp" -I "$root/libcxx/include" -std=c++17 class-packs.cpp -o class-packs
timeout 5 ./class-packs
for compiler in g++ clang++; do
    "$compiler" -pedantic-errors -std=c++17 class-packs.cpp -o reference-class-packs
    timeout 5 ./reference-class-packs
done
for code in 'template<class...> struct A{}; template<class T,class... U> void f(A<T,U...>){} void g(){f(A<>());}' \
    'template<class...> struct A{}; template<class... U> void f(A<U...>){} void g(){f<int>(A<long>());}' \
    'template<class...> struct A{}; template<class...> struct B{}; template<class... U> void f(A<U...>){} void g(){f(B<int>());}' \
    'template<class...> struct A{}; template<class> struct X{}; template<class...T> struct X<A<T...>>{}; template<class...U> struct X<A<U...>>{};' \
    'template<class...> struct A{}; template<class,class> struct X; template<class H,class...T> struct X<A<T...>,H>{}; template<class H,class...T> struct X<H,A<T...>>{}; X<A<>,A<int>> x;' \
    'template<class...> struct A{}; template<class> struct X{}; template<class H,class...T> struct X<A<T...>>{};' \
    'template<template<class> class... M> struct A{}; A<int> x;' \
    'template<template<class> class... M> struct A{}; template<int> struct B{}; A<B> x;' \
    'template<template<class> class... M> struct A{}; template<class,class> struct B{}; A<B> x;' \
    'template<template<class> class... M> struct A{}; template<class> struct B{}; A<B<int>> x;' \
    'template<template<class> class... M> struct A; template<class... M> struct A{};' \
    'template<class> struct X; X<int> *p; X<int> x;' \
    'template<class> struct X; X<int> *p; static_assert(sizeof(*p)==1);' \
    'template<class> struct X; struct Y{X<int> x;};' \
    'template<class...> struct X; template<class T,template<class> class...M> struct X<M<T>...>{}; template<class U,template<class> class...N> struct X<N<U>...>{};' \
    'class A{using Key=int;}; A::Key k;' \
    'struct A{using Key=int; int Key;};' 'struct A{int Key; typedef long Key;};' \
    'struct A{using Key=int; using Key=long;};' \
    'template<class T> using Ref=T &; Ref<void> x;' \
    'template<class T> using A=typename T::missing; A<int> n;' \
    'template<class T> using A=T; template<> struct A<int>{};' \
    'template<class T> int f(T x=42){return x;} int n=f();' \
    'template<class T> int f(int x=1,int y){return y;}' \
    'struct A{static const int x=2;}; const int A::x=3;' \
    'int f(); struct A{static const int x=f();};' \
    'template<class> struct X{}; X<int> n; template<> struct X<int>{};' \
    'template<int> struct X; template<> struct X<42>{}; template<> struct X<6*7>{};' \
    'template<> struct Unknown<int>{};' \
    'template<class> struct X; template<> struct X<int>{static_assert(false);};' \
    'template<class> struct X{}; template<class T> struct X<T *>{}; template<class U> struct X<U *>{};' \
    'template<class> struct X{}; template<class T> struct X<T>{};' \
    'template<class> struct X{}; template<class T> struct X<T const>{}; template<class U> struct X<const U>{};' \
    'void f(){int a=1, b=2; int *const p=&a; p=&b;}' \
    'template<class... T> struct X; template<class T> struct X{};' \
    'template<class... T> struct X; template<int... N> struct X{};' \
    'template<class T, int... N> struct X{}; X<> x;' \
    'template<class... T> struct X{}; X<int, 2> x;' \
    'template<class... T> struct X{}; X<int,> x;' \
    'template<int... N> struct X{}; X<int> x;' \
    'template<int... N> struct X{}; int n; X<n> x;' \
    'template<class T, unsigned... N> struct X{}; X<int, -1> x;' \
    'template<class T, unsigned char N> struct X{}; X<long, 256> x;' \
    'template<class T, auto... N> struct X{}; X<long, 2.0> x;' \
    'template<class T, T... N> struct X{}; X<unsigned char, 256> x;' \
    'template<class... T> struct X{ T x; }; X<int> x;' \
    'template<class... T> struct X{ void f(T... args){} }; void g(){X<int> x; x.f();}' \
    'template<class... T> struct X{ void f(T... args){} }; void g(){X<> x; x.f(1);}' \
    'template<class... T> struct X{ void f(T &... args){} }; void g(){X<int> x; x.f(1);}' \
    'template<int... N> struct X{static constexpr int v=(N + ...);}; int v=X<>::v;'; do
    echo "$code" >bad.cpp
    reject_source "$code"
done
echo 'Class template packs, member expansions, type identity and integer sequences OK'

for code in 'std::make_integer_sequence<int, -1> bad;' 'std::make_index_sequence<257> bad;'; do
    printf '#include <utility>\n%s\n' "$code" >bad.cpp
    status=0
    timeout 10 "$tcpp" -I "$root/libcxx/include" -std=c++17 -fsyntax-only bad.cpp >out 2>log || status=$?
    test "$status" -eq 1 && grep -Fq 'invalid integer pack range' log || { cat log >&2; exit 1; }
done
echo 'Sequence generators, bounded ranges and deduction from class template arguments OK'

cp "$root"/tests/cxx17/float.h "$root"/tests/cxx17/float-*.cpp .
for src in float-main float-lib; do
    "$tcpp" -std=c++17 -c "$src.cpp" -o "$src.o"
    g++ -std=c++17 -pedantic-errors -c "$src.cpp" -o "gcc-$src.o"
    clang++ -std=c++17 -pedantic-errors -c "$src.cpp" -o "clang-$src.o"
done
for app in float-main.o gcc-float-main.o clang-float-main.o; do
    for lib in float-lib.o gcc-float-lib.o clang-float-lib.o; do
        echo "Checking floating ABI $app $lib"
        g++ "$app" "$lib" -o real
        timeout 5 ./real
    done
done
"$tcpp" float-main.o float-lib.o -o real
timeout 5 ./real
for code in 'int h(int); void f(){double (*p)(double)=h;}' \
    'double h(double); void f(){double (*p)(double)=h; p();}' \
    'double x = 0x1.2;' 'double x = 1e+;' 'double x = 1.0u;' \
    'double x=1.2.3;' 'double x=1e2fL;' 'int f(){return 1.5 % 2;}' \
    'int f(){return ~.5f;}' 'int f(){return 1 << 1.f;}' 'int x[1.5];' \
    'void f(){switch(1.5){}}' 'int *p=0.0;' 'int i{1.25};' \
    'float x{16777217};' 'float f(double x){float y{x}; return y;}' \
    'const float f=1.f; static_assert(f==1.f);' \
    'void f(){const double d=1.; static_assert(d==1.);}' \
    'void f(){const auto d=1.f; constexpr auto a=d;}' \
    'const auto x=1.; constexpr double d=x;' \
    'struct A{inline static const double x=1.;}; static_assert(A::x==1.);' \
    'constexpr double d=1.0/0.;' 'constexpr int x=static_cast<int>(1e100);' \
    'template<double V> struct A{};' 'template<auto V> struct A{}; A<1.5> a;'; do
    echo "$code" >bad.cpp
    reject_source "$code"
done
echo 'Floating literals, constexpr, arithmetic, unordered comparisons and mixed SysV ABI OK'

cp "$root"/tests/cxx17/nullptr-*.cpp .
for file in nullptr-main nullptr-lib; do
    if ! "$tcpp" -I "$root/libcxx/include" -I "$root/include" -std=c++17 -c "$file.cpp" -o "$file.o"; then
        "$tcpp" -I "$root/libcxx/include" -I "$root/include" -E "$file.cpp" | nl -ba | tail -90
        exit 1
    fi
    g++ -std=c++17 -pedantic-errors -c "$file.cpp" -o "gcc-$file.o"
    clang++ -std=c++17 -pedantic-errors -c "$file.cpp" -o "clang-$file.o"
done
for app in nullptr-main.o gcc-nullptr-main.o clang-nullptr-main.o; do
    for lib in nullptr-lib.o gcc-nullptr-lib.o clang-nullptr-lib.o; do
        echo "Checking nullptr_t ABI $app $lib"
        g++ "$app" "$lib" -o null-app
        timeout 5 ./null-app
    done
done
"$tcpp" nullptr-main.o nullptr-lib.o -o null-app
timeout 5 ./null-app
for code in "int *p='\\0';" "bool f(int *p){return p==L'\\0';}" 'int *p=false;' \
    'void f(){int n=0; int *p=n;}' 'void f(){switch(nullptr){}}' \
    'int x=nullptr;' 'bool x=nullptr;' 'auto x=nullptr+1;' 'auto x=+nullptr;' \
    'decltype(nullptr) n=1;' 'void f(){auto n=nullptr; ++n;}' 'auto x=nullptr<nullptr;' \
    'void f(int); void test(){f(nullptr);}' 'template<int N> struct A{}; A<nullptr> a;'; do
    printf '%s\n' "$code" >bad.cpp
    reject_source "$code"
done
echo 'nullptr_t ABI, conversion side effects and overloads OK'
cp "$root"/tests/cxx17/data-members* .
for file in data-members-main data-members-lib; do
    "$tcpp" -I "$root/libcxx/include" -std=c++17 -c "$file.cpp" -o "$file.o"
    g++ -std=c++17 -pedantic-errors -c "$file.cpp" -o "gcc-$file.o"
    clang++ -std=c++17 -pedantic-errors -c "$file.cpp" -o "clang-$file.o"
done
for app in data-members-main.o gcc-data-members-main.o clang-data-members-main.o; do
    for lib in data-members-lib.o gcc-data-members-lib.o clang-data-members-lib.o; do
        echo "Checking data member pointer ABI $app $lib"
        g++ "$app" "$lib" -o data-app
        timeout 5 ./data-app
    done
done
"$tcpp" data-members-main.o data-members-lib.o -o data-app
timeout 5 ./data-app
for code in \
    'struct A{int n;}; struct B{int n;}; int A::*p=&B::n;' \
    'struct A{int n;}; void f(){const A a{}; a.*&A::n=1;}' \
    'struct A{int n;}; void f(){A a; a->*&A::n=1;}' \
    'struct A{int n;}; int *p=&A::n;' \
    'struct A{int n;}; template<int A::*P> struct T{}; T<0> x;' \
    'struct A{int n;}; struct B{int n;}; template<int A::*P> struct T{}; T<&B::n> x;' \
    'struct A{int n;}; int A::*const p=&A::n; template<auto> struct T{}; T<p> x;' \
    'struct A{int n;}; constexpr int A::*p=nullptr; static_assert(A{}.*p==0);' \
    'struct A{mutable int n;}; constexpr A a{1}; static_assert(a.*&A::n==1);' \
    'struct A{int n;}; int A::*p=1;' \
    'struct A{int n;}; void f(int A::*p){++p;}' \
    'struct A{int &n;}; auto p=&A::n;' \
    'class A{int n;}; auto p=&A::n;' \
    'struct A{int n;}; struct B{}; int f(B b){return b.*&A::n;}' \
    'struct A{int n;}; int f(A a,int *p){return a.*p;}'
do
    echo "$code" >bad.cpp
    reject_source "$code"
done
echo 'Data member pointers, null values, projection folds and nine ABI combinations OK'

# Collect independent compile, link and execution failures in one CI run.
cp "$root"/tests/cxx17/methods* .
methods_failed=0
for file in methods-main methods-lib methods-template methods-constant methods-address methods-cv-lib methods-cv-main; do
    "$tcpp" -I "$root/libcxx/include" -std=c++17 -c "$file.cpp" -o "$file.o" || methods_failed=1
    g++ -std=c++17 -pedantic-errors -c "$file.cpp" -o "gcc-$file.o" || methods_failed=1
    clang++ -std=c++17 -pedantic-errors -c "$file.cpp" -o "clang-$file.o" || methods_failed=1
done
methods_run() {
    echo "Checking member function pointers $*"
    if "$@" -o methods-app && timeout 5 ./methods-app; then
        return 0
    else
        echo "Failed member function pointer combination ($?) $*" >&2
        methods_failed=1
    fi
}
for app in methods-main.o gcc-methods-main.o clang-methods-main.o; do
    for lib in methods-lib.o gcc-methods-lib.o clang-methods-lib.o; do
        methods_run g++ "$app" "$lib"
    done
done
methods_run "$tcpp" methods-main.o methods-lib.o
for app in methods-cv-main.o gcc-methods-cv-main.o clang-methods-cv-main.o; do
    for lib in methods-cv-lib.o gcc-methods-cv-lib.o clang-methods-cv-lib.o; do
        methods_run g++ "$app" "$lib"
    done
done
methods_run "$tcpp" methods-cv-main.o methods-cv-lib.o
for code in \
    'volatile int volatile n;' \
    'int *volatile volatile p;' \
    'volatile int n; int *p=&n;' \
    'volatile int n; const int *p=&n;' \
    'volatile int n; const void *p=&n;' \
    'void f(volatile int **p) {int **q=p;}' \
    'void f(int **p) {volatile int **q=p;}' \
    'void f(volatile int &v){const int &r=v;}' \
    'void f(){const volatile int &r=1;}' \
    'void f(volatile int *p){int *q=static_cast<int *>(p);}' \
    'void f(volatile int *p){char *q=reinterpret_cast<char *>(p);}' \
    'const volatile int n=1; static_assert(n==1);' \
    'struct R{int n;}; void f(volatile R &r){int &n=r.n;}' \
    'struct R{int f() const;}; int g(volatile R &r){return r.f();}' \
    'struct R{int f() volatile;}; int g(const R &r){return r.f();}' \
    'struct R{void f() volatile volatile;};' \
    'struct R{virtual void f() volatile;}; struct D:R{void f() override;};' \
    'struct R{void f();}; void g(volatile R &r){(r.*&R::f)();}' \
    'void f(int){} void f(volatile int){}' \
    'void f(const int &); void f(volatile int &); void g(int &n){f(n);}' \
    'template<class>struct X; template<class T>struct X<const T>{}; template<class T>struct X<volatile T>{}; X<const volatile int> x;'
do
    echo "$code" >bad.cpp
    reject_source "$code"
done
echo 'Volatile qualification, casts, reference binding and method qualifiers checked'
methods_run "$tcpp" methods-template.o
methods_run g++ gcc-methods-template.o
methods_run clang++ clang-methods-template.o
methods_run "$tcpp" methods-constant.o
methods_run g++ gcc-methods-constant.o
methods_run clang++ clang-methods-constant.o
methods_run "$tcpp" methods-address.o
methods_run g++ gcc-methods-address.o
methods_run clang++ clang-methods-address.o
for code in \
    'struct C{static void f(int); void f(int) const;};' \
    'struct C{void f(int) &; static void f(const int);};' \
    'struct C{static int f(long); int f(int);}; int g(){return C::f(0);}' \
    'struct C{int f(); static int f(int);}; auto p=&C::f;' \
    'struct C{static int f(int); int f();}; auto p=&C::f;' \
    'class C{static int f(int); public:int f();}; int g(){return C::f(0);}' \
    'class C{int f(); public:static int f(int);}; int (C::*p)()=&C::f;' \
    'int f(int); int f(double); long (*p)(int)=f;' \
    'int f(int); int f(double); int (*p)(long)=&f;' \
    'int f(int); int f(long); int (*p)(int) noexcept = f;' \
    'template<class T> T id(T); int (*p)(double)=id;' \
    'template<class T> T id(T); long (*p)(long)=&id<int>;' \
    'template<class T> T create(); auto p=&create;' \
    'template<class T> int f(T,int); template<class T> int f(int,T); int (*p)(int,int)=f;' \
    'template<class T> int f(T); int f(int)=delete; int (*p)(int)=&f;' \
    'struct C{template<class T> int f(T) const;}; int (C::*p)(int)=&C::f;' \
    'struct C{template<class T> int f(T) &;}; int (C::*p)(int) &&=&C::f;' \
    'struct C{template<class T> int f(T);}; int (*p)(int)=&C::f<int>;' \
    'struct C{template<class T> static int f(T);}; int (C::*p)(int)=&C::f;' \
    'struct C{template<class T> int f(T);}; int (C::*p)(int)=C::f<int>;' \
    'class C{template<int> int f();}; auto p=&C::f<1>;' \
    'struct C{template<int> int f(); template<int> long f();}; auto p=&C::f<1>;' \
    'struct B{}; struct D: virtual B{int f();}; auto p=static_cast<int(B::*)()>(&D::f);' \
    'struct B{}; struct D:B{int f();}; auto p=static_cast<long(B::*)()>(&D::f);' \
    'struct A{int n;}; struct B{int n;}; template<class T> int f(T A::*); int g(){return f(&B::n);}' \
    'struct A{int n;}; struct B{int n;}; template<class C,class T> int f(C&,T C::*); int g(){A a;return f(a,&B::n);}' \
    'struct A{int f();}; using P=int(A::*)(); struct R{P p;}; P g(); struct S{static constexpr R r{g()};};' \
    'struct A{int f();}; using P=int(A::*)(); struct R{mutable P p;}; constexpr R r{&A::f}; static_assert(r.p!=nullptr);' \
    'struct A{int f();}; using P=int(A::*)(); struct R{P p;}; constexpr R r{nullptr}; static_assert((A{}.*r.p)()==1);' \
    'struct A{int n;}; struct R{int A::*p; constexpr R(){}};' \
    'struct A{int f();}; using P=int(A::*)(); struct R{P p; constexpr R(){}};' \
    'struct A{int i;}; struct S{static constexpr A a{1};}; constexpr A S::a{2};' \
    'struct A{int i;}; struct S{static constexpr A a{1};}; constexpr int S::a;' \
    'struct A{int i;}; struct S{static constexpr A a[]={{1},{2}};}; constexpr A S::a[1];' \
    'class S{struct X{int i;}; static constexpr X x{1};}; constexpr S::X other{1};' \
    'struct A{int f() const;}; constexpr auto p=&A::f; static_assert((A{}.*p)()==1);' \
    'struct A{int f() const;}; using P=int(A::*)()const; constexpr P p=nullptr; static_assert((A{}.*p)()==1);' \
    'struct A{int f();}; int (*p)()=&A::f;' \
    'struct A{int f();}; int A::*p=&A::f;' \
    'struct A{int n;}; int (A::*p)()=&A::n;' \
    'struct A{int f();}; struct B{}; int (B::*p)()=&A::f;' \
    'struct A{int f();}; int (A::*p)() noexcept=&A::f;' \
    'struct A{int f() const;}; int (A::*p)()=&A::f;' \
    'struct A{int f() = delete;}; auto p=&A::f;' \
    'class A{int f();}; auto p=&A::f;' \
    'struct A{int f(); int f(int);}; auto p=&A::f;' \
    'struct A{int f(int x=0);}; int g(A a){return (a.*&A::f)();}' \
    'struct A{int f();}; int g(const A &a){return (a.*&A::f)();}' \
    'struct A{int f() &&;}; int g(A a){return (a.*&A::f)();}' \
    'struct A{int f() &;}; int g(){return (A{}.*&A::f)();}' \
    'struct A{int f();}; struct B{}; int g(B b){return (b.*&A::f)();}' \
    'struct A{int f();}; void g(A a){a.*&A::f;}' \
    'struct A{int f();}; struct D:private A{}; int (D::*p)()=&A::f;' \
    'struct A{int f();}; struct B:A{}; struct C:A{}; struct D:B,C{}; int (D::*p)()=&A::f;'
do
    echo "$code" >bad.cpp
    (reject_source "$code") || methods_failed=1
done
test "$methods_failed" = 0
echo 'Member function pointers, nine ABI combinations, self-link, templates and diagnostics OK'

cp "$root"/tests/cxx17/function-types* .
for file in function-types-main function-types-lib; do
    "$tcpp" -I "$root/libcxx/include" -std=c++17 -c "$file.cpp" -o "$file.o"
    g++ -std=c++17 -pedantic-errors -c "$file.cpp" -o "gcc-$file.o"
    clang++ -std=c++17 -pedantic-errors -c "$file.cpp" -o "clang-$file.o"
done
readelf -rW function-types-lib.o | grep -E 'R_X86_64_64 .*_Z8plus_onei'
readelf -rW function-types-main.o | grep -E 'R_X86_64_64 .*global_data \+ 4'
for app in function-types-main.o gcc-function-types-main.o clang-function-types-main.o; do
    for lib in function-types-lib.o gcc-function-types-lib.o clang-function-types-lib.o; do
        echo "Checking function type ABI $app $lib"
        g++ "$app" "$lib" -o callback-app
        timeout 5 ./callback-app
    done
done
"$tcpp" function-types-main.o function-types-lib.o -o callback-app
timeout 5 ./callback-app
for code in 'int f(int); int (*p)(double) = &f;' 'int f(int); void g(){auto p=&f; ++p;}' \
    'int f(int); void g(){ int (&ref)(int) = &f; }' \
    'int f(int); void g(int (&)(int)); void h(){g(&f);}' \
    'int f(int); void g(){int (*p)(int)=f; p++;}' \
    'int f(int); int (*const p)(int)=f; void g(){p=nullptr;}' \
    'using F=int(void,int);' 'using F=int(int,void);' \
    'using F=int(); using G=F(int);' 'using F=int(int); F a[2];' \
    'using F=int(int) noexcept; int g(int); void f(){ F *p=g; }' \
    'using F=int(int &); int g(int); void f(){ F *p=g; }' \
    'using F=int(int,...); int g(int); void f(){ F *p=g; }' \
    'template<class... T>struct S{ typedef int F(T...); }; S<void,int> x;'; do
    echo "$code" >bad.cpp
    reject_source "$code"
done
echo 'Function types, variadic signatures, noexcept, reference callbacks and mixed linking OK'

cp "$root"/tests/cxx17/inheritance* .
for file in inheritance-main inheritance-lib; do
    "$tcpp" -std=c++17 -c "$file.cpp" -o "$file.o"
    g++ -std=c++17 -pedantic-errors -c "$file.cpp" -o "gcc-$file.o"
    clang++ -std=c++17 -pedantic-errors -c "$file.cpp" -o "clang-$file.o"
done
for app in inheritance-main.o gcc-inheritance-main.o clang-inheritance-main.o; do
    for lib in inheritance-lib.o gcc-inheritance-lib.o clang-inheritance-lib.o; do
        echo "Checking inheritance ABI $app $lib"
        g++ "$app" "$lib" -o derived
        timeout 5 ./derived
    done
done
"$tcpp" inheritance-main.o inheritance-lib.o -o derived
timeout 5 ./derived
for code in 'struct X; struct Y:X{};' 'struct X:X{};' \
    'struct X{}; struct Y:X,X{};' 'struct X{}; struct Y:int{};' \
    'struct X{int n;}; struct Y{int n;}; struct Z:X,Y{}; int f(Z z){return z.n;}' \
    'struct A{}; struct L:A{}; struct R:A{}; struct D:L,R{}; A *f(D *d){return d;}' \
    'struct A{int n;}; struct L:A{}; struct R:A{}; struct D:L,R{}; int f(D &d){return d.n;}' \
    'struct A{}; struct D:A{}; D *f(A *p){return p;}' \
    'struct A{}; struct D:A{}; A *f(const D *p){return p;}' \
    'struct A{}; struct D:A{}; A **f(D **p){return p;}' \
    'class A{int n;}; struct D:A{int f(){return n;}};' \
    'struct A{int n;}; struct D:A{int i;}; void f(D d){auto [a,b]=d;}' \
    'struct A{int n;}; struct B{int i;}; struct D:A,B{}; void f(D d){auto [a,b]=d;}'; do
    echo "$code" >bad.cpp
    reject_source "$code"
done
for code in 'struct B{int n;}; class D:B{}; int f(D &d){return d.n;}' \
    'struct B{int n;}; struct D:protected B{}; int f(D &d){return d.B::n;}' \
    'struct B{int n;}; struct D:private B{}; struct E:D{int f(){return n;}};' \
    'struct B{int n;}; struct D:private B{}; void f(D &d){auto &[x]=d;}' \
    'struct B{int n;}; struct D:private B{}; auto p=&D::n;' \
    'struct B{int n;}; struct D:private B{}; int f(D &d){return d.*&B::n;}' \
    'struct B{int f(){return 2;}}; class D:B{}; int f(D &d){return d.f();}' \
    'struct B{using T=int;}; class D:B{}; D::T x;' \
    'struct B{static constexpr int x=2;}; class D:B{}; int v=D::x;' \
    'struct B{static int f();}; class D:B{}; int f(D &d){return d.f();}' \
    'struct B{}; struct D:private B{}; B *f(D *d){return d;}' \
    'struct B{}; class D:B{}; D d; B *p=&d;' \
    'struct B{}; class D:B{}; B &f(D &d){return d;}' \
    'struct B{}; class D:B{}; B f(D &d){return d;}' \
    'struct B{}; class D:B{}; D *f(B *p){return static_cast<D *>(p);}' \
    'struct B{}; class D:B{}; D &f(B &b){return static_cast<D &>(b);}' \
    'struct B{}; class D:B{}; B *f(D *p){return static_cast<B *>(p);}' \
    'struct B{}; class D:B{}; int f(B *); int f(void *); int g(D *p){return f(p);}' \
    'struct B{}; class D:B{}; bool f(B *p,D *q){return p==q;}' \
    'struct A{int n;}; struct B{}; struct D:A,private B{}; D d{{1}};' \
    'struct B{int n;}; struct D:private B{}; D d{{1}};'; do
    echo "$code" >bad.cpp
    reject_source "$code"
done
echo 'Base access, pointer adjustment, inherited members, decomposition and slicing OK'

for compiler in "$tcpp" g++ clang++; do
    "$compiler" -std=c++17 "$root"/tests/cxx17/member-spelling.cpp -o member-spelling
    timeout 5 ./member-spelling
done
echo 'Member and namespace lookup with matching names OK'
for compiler in "$tcpp" g++ clang++; do
    "$compiler" -std=c++17 "$root"/tests/cxx17/prototypes.cpp -o prototypes
    timeout 5 ./prototypes
done
for code in \
    'extern int f(int), g(int) { return 1; }' \
    'int f(int), f(int,);' \
    'void f(), &g();' \
    'struct X { ~X() {} }; constexpr int f(X x) { return 3; }'; do
    echo "$code" >bad.cpp
    reject_source "$code"
done
echo 'Mixed namespace declarations and constexpr indirection OK'

cp "$root"/tests/cxx17/using-operators.cpp .
for compiler in "$tcpp" g++ clang++; do
    "$compiler" -std=c++17 using-operators.cpp -o using-operators
    timeout 5 ./using-operators
done
for code in \
    'struct B{operator int();};struct D:B{using B::operator long;};' \
    'class B{operator int();};struct D:B{using B::operator int;};' \
    'struct B{operator int();};struct D:B{using B::operator int; using B::operator int;};' \
    'struct B{operator int();};class D:private B{using B::operator int;};int f(D d){return d;}' \
    'struct B{operator int();operator long();};struct D:private B{using B::operator int;};long f(D d){return d;}' \
    'struct B{explicit operator int();};struct D:private B{using B::operator int;};int f(D d){return d;}' \
    'struct A{operator int();};struct B{operator int();};struct C:A,B{using A::operator int,B::operator int;}; int f(C c){return c;}' \
    'struct B{int operator+(int);};class D:public B{using B::operator+;};int f(D d){return d+1;}' \
    'struct B{int operator+(int);};struct D:B{using B::operator-;};' \
    'struct A{int operator+(int);};struct B{int operator+(int);};struct D:A,B{using A::operator+,B::operator+;};int f(D d){return d+1;}' \
    'struct A{int operator+(int);};struct B{int operator+(long);};struct D:A,B{using A::operator+,B::operator+;};auto p=&D::operator+;' \
    'struct A{int operator+(int);};struct D:A{using A::operator+;int operator+(long);};auto p=&D::operator+;' \
    'struct B{int operator+(int);};class D:public B{using B::operator+;};auto p=&D::operator+;' \
    'template<class T>struct B{operator T() const;};template<class U>B<U>::operator U(){return U();} B<int> b;' \
    'template<class T>struct B{operator T();};template<class U>B<U>::operator long(){return 1;} B<int> b;'; do
    echo "$code" >bad.cpp
    reject_source "$code"
done
echo 'Using conversion packs, operator overloads, member addresses and access diagnostics OK'

cp "$root"/tests/cxx17/member-using.cpp .
for compiler in "$tcpp" g++ clang++; do
    "$compiler" -std=c++17 member-using.cpp -o member-using
    timeout 5 ./member-using
done
for code in 'class B{int n;}; struct D:B{using B::n;};' \
    'struct B{int n;}; struct D{using B::n;};' \
    'struct B{int n;}; struct D:B{using B::missing;};' \
    'struct B{int n;}; struct D:B{using B::n; using B::n;};' \
    'struct B{int n;}; class D:public B{using B::n;}; int f(D &d){return d.n;}' \
    'struct B{int n;}; struct D:private B{using B::n;}; B *f(D *d){return d;}' \
    'struct B{int f();}; class D:public B{using B::f;}; int f(D &d){return d.f();}' \
    'struct A{int f(int);}; struct B{int f(int);}; struct D:A,B{using A::f,B::f;}; int f(D &d){return d.f(1);}' \
    'class A{template<class T> struct X{};}; struct D:A{using A::X;};' \
    'struct A{template<class T> struct X{};}; class D:A{using A::X;}; D::X<int> x;' \
    'struct A{int x;}; class B:A{using A::x;}; struct C:B{using B::x;};' \
    'struct A{int x;}; struct B:private A{using A::x;}; struct C:B{using B::x;}; A *f(C *p){return p;}' \
    'template<class T> struct B{}; template<class... T> struct D:B<T>...{using B<T>::x...;}; D<int> d;' \
    'class B{static int f(int);}; auto p=&B::f;' \
    'int f(int n=1); int g(){auto p=&f; return p();}' \
    'struct B{static int f(int n=1);}; struct D:B{using B::f;}; int g(){auto p=&D::f; return p();}' \
    'struct B{int f(int);private:int f(long);}; struct D:B{using B::f;};'; do
    echo "$code" >bad.cpp
    reject_source "$code"
done
# Clang accepts some field conflicts. Keep both orders mandatory for TinyCPP and GCC.
for members in 'using B::n; int n;' 'int n; using B::n;'; do
    echo "struct B{int n;}; struct D:B{$members};" >bad.cpp
    for compiler in "$tcpp" g++ clang++; do
        status=0
        set -- -std=c++17 -fsyntax-only bad.cpp
        if test "$compiler" != "$tcpp"; then set -- -pedantic-errors "$@"; fi
        timeout 10 "$compiler" "$@" >out 2>log || status=$?
        echo "Member field conflict [$members] $compiler exit $status"
        case "$compiler:$status:$members" in
            "clang++:0:using B::n; int n;"|*:1:*) ;;
            *) cat log >&2; exit 1 ;;
        esac
        if test "$compiler" = "$tcpp"; then
            case "$members" in
                using*) diagnostic='member conflicts with using declaration' ;;
                *) diagnostic='using conflicts with member field' ;;
            esac
            grep -F '[ERROR]' log | grep -Fq "$diagnostic"
        fi
    done
done
echo 'Member using-declarations, access changes, overload sets and base pack expansion OK'

cp "$root"/tests/cxx17/replace-*.cpp "$root"/tests/cxx17/allocation-*.cpp .
for compiler in "$tcpp" g++ clang++; do
    set -- -pedantic-errors
    if test "$compiler" = "$tcpp"; then set -- -I "$root/include" -I "$root/libcxx/include"; fi
    for sample in allocation-overloads allocation-late allocation-aligned allocation-direct; do
        if ! "$compiler" -std=c++17 "$@" "$sample.cpp" -o "$sample"; then
            if test "$compiler" = "$tcpp"; then "$compiler" "$@" -E "$sample.cpp" | nl -ba; fi
            exit 1
        fi
        status=0
        timeout 5 "./$sample" || status=$?
        if test "$sample" = allocation-aligned; then
            echo "Sized aligned rollback $compiler exit $status"
            if test "$compiler" != "$tcpp" && test "$status" = 19; then
                echo "$compiler omitted sized aligned delete[] on constructor failure"
                status=0
            fi
            "$compiler" -std=c++17 "$@" -DUNSIZED_ARRAY_CONTROL "$sample.cpp" -o unsized-control
            timeout 5 ./unsized-control || { echo "Unsized aligned rollback $compiler returned $?"; exit 1; }
            echo "Unsized aligned rollback $compiler OK"
        fi
        if test "$status" != 0; then echo "$sample $compiler returned $status"; exit "$status"; fi
    done
    "$compiler" -std=c++17 "$@" -c replace-lib.cpp -o replace-lib.o
    "$compiler" -std=c++17 "$@" -c replace-main.cpp -o replace-main.o
    for order in 'replace-main.o replace-lib.o' 'replace-lib.o replace-main.o'; do
        "$compiler" $order -o replace
        timeout 5 ./replace || { status=$?; echo "replace $compiler $order returned $status"; exit "$status"; }
    done
    if test "$compiler" = "$tcpp"; then
        for op in _Znwm _Znam _ZdlPv _ZdaPv; do
            nm replace-main.o | grep -F " W $op"
            nm replace-lib.o | grep -F " T $op"
        done
        cc -no-pie -fsanitize=address replace-main.o replace-lib.o -o replace-host
        ASAN_OPTIONS=detect_leaks=1:halt_on_error=1 timeout 5 ./replace-host
    fi
done
for code in \
    'void *operator new[](int);' \
    'int *operator new(unsigned long);' \
    'void operator delete[](int *);' \
    'int operator delete(void *);' \
    'void *operator new(unsigned long &);' \
    'namespace std{enum class align_val_t:unsigned long;} void *operator new(unsigned long,std::align_val_t); void *operator new(unsigned long,std::align_val_t) noexcept;' \
    'struct X { static void *operator new[](unsigned long, int); }; X *p=new X[1];' \
    'struct X { void *operator new(unsigned long)=delete; }; X *p=new X;' \
    'struct X { void operator delete(void *)=delete; }; void f(X *p){delete p;}' \
    'class X { void operator delete(void *); }; X *f(){return new X;}' \
    'class X { void operator delete[](void *); }; X *f(){return new X[3];}' \
    'class X { void operator delete(void *,unsigned long); }; X *f(){return new X;}' \
    'struct X { void *operator new(unsigned long,int); private: void operator delete(void*,int); }; X *f(){return new(1) X;}' \
    'class X { void operator delete[](void *); }; void f(X *p){delete[] p;}' \
    'struct X { void operator delete(void *, int); }; void f(X *p){delete p;}' \
    'struct X { void *operator new[](unsigned long,int); private: void operator delete[](void*,int); public: X(); }; void f(){new(1) X[4];}'
do
    echo "$code" >bad.cpp
    reject_source "$code"
done
echo 'C++17 scalar and array replacements, sized delete, nothrow and rollback OK'

"$tcpp" -std=c++17 -I "$root/include" -I "$root/libcxx/include" -c allocation-aligned.cpp -o aligned-new.o
for op in _ZnwmSt11align_val_t _ZnamSt11align_val_t _ZdlPvSt11align_val_t _ZdaPvSt11align_val_t; do
    nm aligned-new.o | grep -E " W $op$"
done
cc -fsanitize=address -no-pie aligned-new.o -o aligned-new-asan
ASAN_OPTIONS=detect_leaks=1:halt_on_error=1 timeout 10 ./aligned-new-asan
echo 'C++17 over-aligned new, placement fallback and constructor rollback OK'

sh "$root/tests/cxx17/storage.sh" "$root" "$tcpp"
sh "$root/tests/cxx17/new-handler.sh" "$root" "$tcpp"
for compiler in "$tcpp" g++ clang++; do
    set -- -pedantic-errors -fsized-deallocation
    if test "$compiler" = "$tcpp"; then set --; fi
    "$compiler" -std=c++17 "$@" "$root/tests/cxx17/implicit-storage.cpp" -o direct-storage
    timeout 5 ./direct-storage
done
for code in \
    'void *operator new(unsigned long,unsigned long); struct X{X();}; void f(){new(42) X;}' \
    'void *operator new[](unsigned long,unsigned long); struct X{X();}; void f(){new(42) X[2];}' \
    'void *operator new(unsigned long,const unsigned long); struct X{X();}; void f(){new(42) X;}' \
    'struct X{X(); void *operator new(unsigned long,unsigned long); void operator delete(void*,unsigned long);}; void f(){new(42) X;}'
do
    echo "$code" >bad.cpp
    reject_source "$code" sized
    "$tcpp" -std=c++17 -fsyntax-only bad.cpp 2>log && exit 1
    grep -Fq 'placement new selects a usual sized deallocation function' log
done
for code in \
    'void operator delete(void*) noexcept(false);' \
    'void operator delete[](void*,unsigned long) noexcept(false);' \
    'namespace std{enum class align_val_t:unsigned long;} void operator delete(void*,std::align_val_t) noexcept(false);' \
    'namespace std{enum class align_val_t:unsigned long;} void operator delete[](void*,unsigned long,std::align_val_t) noexcept(false);'
do
    echo "$code" >bad.cpp
    status=0
    timeout 5 "$tcpp" -std=c++17 -fsyntax-only bad.cpp 2>log || status=$?
    test "$status" = 1 && grep -Fq 'conflicting exception specification for global deallocation' log ||
        { cat log >&2; echo "unexpected global delete result for $code"; exit 1; }
done
for code in \
    'int f(int *p){return int(p);}' \
    'double f(int *p){return double(p);}' \
    'long f(int *p){return long{p};}' \
    'int n; constexpr long address=long(&n);'
do
    echo "$code" >bad.cpp
    reject_source "$code"
done
echo 'Implicit storage declarations and pointer-to-integer cast boundaries OK'

cp "$root"/tests/cxx17/allocation.cpp .
for compiler in g++ clang++; do
    "$compiler" -std=c++17 -pedantic-errors allocation.cpp -o allocation
    timeout 5 ./allocation
done
"$tcpp" -std=c++17 -I "$root/include" -I "$root/libcxx/include" -DTCPP_CHECK_SHORT_BOUND -c allocation.cpp -o allocation.o
"$tcpp" -std=c++17 -I "$root/include" -I "$root/libcxx/include" "$root/tests/cxx17/allocation-failure.cpp" -o allocation-failure
timeout 5 ./allocation-failure || { echo "allocator failure checks exited $?"; exit 1; }
echo 'bad_alloc, bad_array_new_length and balanced standalone frees OK'
for linker in "$tcpp" cc; do
    "$linker" allocation.o -o allocation
    timeout 5 ./allocation
done
cc -fsanitize=address -no-pie allocation.o -o allocation-asan
ASAN_OPTIONS=detect_leaks=1:halt_on_error=1 timeout 10 ./allocation-asan
for code in 'int main(){int *&p=new int;}' \
    'int main(){int *&p=new int[2];}' \
    'int main(){(new int)=nullptr;}' \
    'typedef int Row[]; Row missing;' \
    'using Row=int[]; Row a={1,2}; static_assert(sizeof(Row)==sizeof(a));' \
    'using Row=int[]; Row a={};' \
    'using Row=int[][2]; Row a={{1,2,3}};' \
    'using Row=int[]; int main(){auto p=new Row;}' \
    'using Row=int[]; using Grid=Row[2];' \
    'using Row=int[]; int n=sizeof(Row);' \
    'using Row=int[][0];' \
    'int main(){auto p=new int[1]{1,2};}' \
    'int main(){auto p=new unsigned char[2]{256};}' \
    'int main(){auto p=new int[2]{1.5};}' \
    'int main(){int n=1; auto p=new short[2]{n};}' \
    'int main(){int n; auto p=new int*[2]{&n,1};}' \
    'void f(void (*p)()){delete p;}' \
    'int main(){auto p=new int[-2];}' \
    'int main(){auto p=new int[~0UL];}' \
    'struct X{X();private: ~X();}; int main(){auto p=new X[2];}' \
    'struct X{void *operator new(unsigned long, int); X(); private: void operator delete(void*, int);}; void f(){new(1) X;}' \
    'struct T{int *operator new(unsigned long,void*);};' \
    'struct T{void *operator new(int,void*);};' \
    'struct T{void operator delete(int*,void*);};' \
    'struct T{void *operator new(unsigned long,void*);}; T *p=new T;' \
    'class T{void *operator new(unsigned long,void*);}; T *f(void *p){return new(p) T;}' \
    'int *f(void *p){return new(p) int(1);}' \
    'int main(){auto p=new const int;}' \
    'int main(){auto p=new const int{1}; *p=2;}' \
    'int main(){int n=2; auto p=new (int[n]);}' \
    'struct X{X(int){}}; int main(){auto p=new X[2][3];}' \
    'struct X{X()=delete;}; int main(){auto p=new X[1][1];}' \
    'int main(){auto p=new const int[2][3];}' \
    'int main(){int n=2; auto p=new int[2][n];}' \
    'int main(){auto p=new int[2][0];}' \
    'struct X{int x;}; int main(){auto p=new X(1);}' \
    'struct X{}; struct Y{}; int main(){auto p=new X(Y());}' \
    'struct X{int x,y;}; int main(){auto p=new X(1,2);}' \
    'struct X{int &x;}; int main(){auto p=new X();}' \
    'struct A{}; class B:A{}; int main(){B b; auto p=new A(b);}' \
    'int main(){int *x=new int{1.5};}' \
    'int main(){int *x=new int{1,2};}' \
    'struct X{X()=delete;}; int main(){X *p=new X();}' \
    'class X{X(int){}}; int main(){X *p=new X(1);}'; do
    echo "$code" >bad.cpp
    reject_source "$code"
done
echo 'Header-free allocation, scalar and class construction, reverse destruction and release OK'

cp "$root"/tests/cxx17/protected.cpp .
for compiler in "$tcpp" g++ clang++; do
    "$compiler" -std=c++17 protected.cpp -o protected
    timeout 5 ./protected
done
for code in 'struct B{protected:int n;}; int f(B &b){return b.n;}' \
    'struct B{protected:int n;}; struct D:B{int f(B &b){return b.n;}};' \
    'struct B{protected:int n;}; struct S:B{}; struct D:B{int f(S &s){return s.n;}};' \
    'struct B{protected:int n;}; struct D:B{int f(){auto p=&B::n;return this->*p;}};' \
    'struct B{protected:int f(){return 1;}}; struct D:B{int g(B &b){return b.f();}};' \
    'struct B{protected:static int f(){return 1;}}; int x=B::f();' \
    'struct B{protected:using T=int;}; B::T x;' \
    'struct B{protected:int n;}; int main(){B b{1};}' \
    'class B{int n;}; int main(){B b{1};}'; do
    echo "$code" >bad.cpp
    reject_source "$code"
done
echo 'Protected access, base qualification and single-element record initialization OK'

cp "$root"/tests/cxx17/base-life* .
for file in base-life-main base-life-lib; do
    "$tcpp" -std=c++17 -c "$file.cpp" -o "$file.o"
    g++ -std=c++17 -pedantic-errors -c "$file.cpp" -o "gcc-$file.o"
    clang++ -std=c++17 -pedantic-errors -c "$file.cpp" -o "clang-$file.o"
done
for suffix in C1Ei C2Ei D1Ev D2Ev; do
    readelf -sW base-life-lib.o | grep -F "_ZN9FirstBase$suffix"
done
readelf -rW base-life-main.o | grep -F '_ZN10SecondBaseC2Ei'
readelf -rW base-life-main.o | grep -F '_ZN10SecondBaseD2Ev'
for app in base-life-main.o gcc-base-life-main.o clang-base-life-main.o; do
    for lib in base-life-lib.o gcc-base-life-lib.o clang-base-life-lib.o; do
        echo "Checking base lifetime ABI $app $lib"
        g++ "$app" "$lib" -o base-life
        timeout 5 ./base-life
    done
done
"$tcpp" base-life-main.o base-life-lib.o -o base-life
timeout 5 ./base-life
for code in 'struct A{A(int){}}; struct D:A{D(){}};' \
    'struct A{A(int){}}; struct D:A{}; int main(){D d;}' \
    'struct A{A(int){}}; struct D:A{}; int main(){D d{};}' \
    'struct A{int n;}; struct D:A{D():n(1){}};' \
    'struct A{A(int){}}; struct D:A{D():A(1),A(2){}};' \
    'class A{A(){}}; struct D:A{D():A(){}};' \
    'class A{~A(){}}; struct D:A{}; int main(){D d;}'; do
    echo "$code" >bad.cpp
    reject_source "$code"
done
echo 'Base initialization order, reverse destruction and C1/C2/D1/D2 entry points OK'

cp "$root/tests/cxx17/special-members.cpp" .
for compiler in "$tcpp" g++ clang++; do
    if ! "$compiler" -std=c++17 special-members.cpp -o special-members; then
        nl -ba special-members.cpp
        exit 1
    fi
    timeout 5 ./special-members || { status=$?; echo "special-members $compiler returned $status"; exit "$status"; }
done
"$tcpp" -std=c++17 -c special-members.cpp -o special-members.o
nm -C special-members.o >special-symbols
if grep -E 'unavailable\(|pick\(int\)|Locked::Locked\(Locked const&\)' special-symbols; then exit 1; fi
grep -F 'pick(long)' special-symbols
for code in 'void f() = default;' \
    'struct X { X(int) = default; };' \
    'struct X { void operator=(const X &) = default; };' \
    'void f(); void f() = delete;' \
    'void f() = delete; auto p = &f;' \
    'struct X { static int f() = delete; }; auto p = X::f;' \
    'int f(int) = delete; int f(long); int g(){return f(1);}' \
    'struct X { X() = delete; }; void f(){X x;}' \
    'struct X { ~X() = delete; }; void f(){X x;}' \
    'struct X { X &operator=(const X &) = delete; }; void f(X &a,X &b){a=b;}' \
    'struct X { X(const X &) = delete; }; void f(X &x){auto y=[x]{};}' \
    'struct X { X(const X &) = delete; void f(){auto y=[*this]{};} };' \
    'class X { X(const X &); }; void f(X &x){auto y=[z=x]{};}' \
    'struct X { ~X() = delete; }; void f(X &x){auto y=[x]{};}'; do
    echo "$code" >bad.cpp
    reject_source "$code"
done
echo 'Defaulted and deleted members, overload selection, closure copy and destruction OK'

cp "$root"/tests/cxx17/value-abi* .
for unit in value-abi-main value-abi-lib; do
    if ! "$tcpp" -std=c++17 -c "$unit.cpp" -o "$unit.o"; then
        nl -ba "$unit.cpp"
        exit 1
    fi
    g++ -std=c++17 -pedantic-errors -fno-exceptions -c "$unit.cpp" -o "gcc-$unit.o"
    clang++ -std=c++17 -pedantic-errors -fno-exceptions -c "$unit.cpp" -o "clang-$unit.o"
done
for main in value-abi-main.o gcc-value-abi-main.o clang-value-abi-main.o; do
    for lib in value-abi-lib.o gcc-value-abi-lib.o clang-value-abi-lib.o; do
        echo "Checking by-value C++ ABI $main $lib"
        g++ "$main" "$lib" -o value-abi
        timeout 5 ./value-abi || { status=$?; echo "by-value ABI returned $status"; exit "$status"; }
    done
done
"$tcpp" value-abi-main.o value-abi-lib.o -o value-abi
timeout 5 ./value-abi
for code in 'struct A { A(const A &) = delete; }; void f(A); void g(A &a){f(a);}' \
    'class A { A(const A &); }; void f(A); void g(A &a){f(a);}' \
    'struct A { ~A() = delete; }; void f(A); void g(A &a){f(a);}' \
    'struct A { A(int); ~A(); }; void f(A&); void g(){f(A(1));}' \
    'struct A { A(int); ~A(); }; void f(const A a){a = A(1);}' \
    'struct A { A(int); ~A(); }; void f(A); void (*p)(A&)=f;'; do
    echo "$code" >bad.cpp
    reject_source "$code"
done
echo 'C++ invisible references, caller-owned destruction, copy elision and ABI interoperability OK'

cp "$root/tests/cxx17/range-lifetime.cpp" .
for compiler in "$tcpp" g++ clang++; do
    if ! "$compiler" -std=c++17 range-lifetime.cpp -o range-lifetime; then
        nl -ba range-lifetime.cpp
        exit 1
    fi
    timeout 5 ./range-lifetime || { status=$?; echo "$compiler range-lifetime returned $status"; exit "$status"; }
done
for code in 'void f(){int a[2]{}; auto bad=[a]{++a[0];};}' \
    'void f(){int a[2][2]{}; auto bad=[a]{++a[1][0];};}' \
    'struct X{int n; X(const X &)=delete;}; void f(X &x){auto [n]=x;}' \
    'struct X{int n; X(const X &)=delete;}; void f(X (&a)[2]){auto get=[a]{};}' \
    'struct X{int n; X(int); ~X();}; void f(){auto &[n]=X(1);}' \
    'struct X{int n; X(int); ~X();}; void f(){const auto &[n]=X(1); ++n;}'; do
    echo "$code" >bad.cpp
    reject_source "$code"
done
echo 'Per-iteration copy lifetime, temporary ranges, array captures and structured object copies OK'

cp "$root"/tests/cxx17/result-abi* .
# GCC 13 rejects a static call through a temporary receiver (PR 110441).
# Use the runner's newer G++ for the mixed links. The external survey
# separately records the default compiler's decision on the original case.
result_cxx=g++
if command -v g++-14 >/dev/null; then result_cxx=g++-14; fi
"$result_cxx" --version
for unit in result-abi-main result-abi-lib; do
    if ! "$tcpp" -std=c++17 -c "$unit.cpp" -o "$unit.o"; then
        nl -ba result-abi.h
        nl -ba "$unit.cpp"
        exit 1
    fi
    "$result_cxx" -std=c++17 -pedantic-errors -fno-exceptions -fno-elide-constructors -c "$unit.cpp" -o "gcc-$unit.o"
    clang++ -std=c++17 -pedantic-errors -fno-exceptions -fno-elide-constructors -c "$unit.cpp" -o "clang-$unit.o"
done
for main in result-abi-main.o gcc-result-abi-main.o clang-result-abi-main.o; do
    for lib in result-abi-lib.o gcc-result-abi-lib.o clang-result-abi-lib.o; do
        echo "Checking class return ABI $main $lib"
        g++ "$main" "$lib" -o result-abi
        timeout 5 ./result-abi || { status=$?; echo "class result returned $status"; exit "$status"; }
    done
done
"$tcpp" result-abi-main.o result-abi-lib.o -o result-abi
timeout 5 ./result-abi
for code in 'struct A { A(int); A(const A&)=delete; }; A f(const A &x){return x;}' \
    'struct A { A(int); A(A&&)=delete; }; A f(A x){return x;}' \
    'struct A { explicit A(int); }; A f(){return 1;}' \
    'struct A { explicit A(int); }; A f(){return {1};}' \
    'struct A { A(int); ~A()=delete; }; A f(){return A(1);}' \
    'class A { ~A(); public: A(int); }; A f(){return A(1);}' \
    'struct A { A(int); ~A(); }; A f(); void g(){A &x=f();}' \
    'struct A { A(int); ~A(); }; A f(); void g(){int (*p)()=f;}' \
    'struct A { A(int); ~A(); }; auto f(bool test){if(test)return A(1); return 2;}'; do
    echo "$code" >bad.cpp
    reject_source "$code"
done
echo 'Class return ABI, destination identity, deleted transfers and implicit move OK'
