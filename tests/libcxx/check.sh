#!/bin/sh
set -eu
root=$PWD
bin=${TCPP_PLAIN:-$root/build/plain/tcpp}
tmp=$(mktemp -d)
trap 'rm -rf "$tmp"' EXIT
cd "$tmp"
suite_failed=0
for suite in streams ordered ownership; do
    sh "$root/tests/libcxx/$suite.sh" "$bin" "$root" || suite_failed=1
done
src="$root/tests/libcxx/placement.cpp"
for compiler in g++ clang++; do
    "$compiler" -std=c++17 -pedantic-errors "$src" -o placement
    timeout 5 ./placement
done
if ! "$bin" -std=c++17 -I "$root/include" -I "$root/libcxx/include" -c "$src" -o placement.o; then
    "$bin" -I "$root/include" -I "$root/libcxx/include" -E "$src" | nl -ba
    exit 1
fi
nm -u placement.o >imports
if grep -E ' (calloc|free|malloc)$' imports; then exit 1; fi
"$bin" placement.o -o placement
timeout 5 ./placement
cc -fsanitize=address -no-pie placement.o -o placement-host
ASAN_OPTIONS=detect_leaks=1:halt_on_error=1 timeout 5 ./placement-host
echo 'Placement new preserves caller storage, overload selection and null handling OK'
for example in lifetime nested array string main; do
    src="$root/tests/libcxx/$example.cpp"
    if ! "$bin" -I "$root/include" -I "$root/libcxx/include" -c "$src" -o demo.o; then
        "$bin" -I "$root/include" -I "$root/libcxx/include" -E "$src" | nl -ba
        exit 1
    fi
    cc demo.o -o demo
    timeout 10 ./demo >host
    "$bin" -I "$root/include" -I "$root/libcxx/include" -DTCPP_FREESTANDING "$root/libc/linux.cpp" -run "$src" >native
    cmp host native
done
grep -Fx TinyCPP native
echo 'Dynamic array lifetime, vector<string>, copy, move and allocation failure OK'
for compiler in g++ clang++; do
    "$compiler" -std=c++17 -pedantic-errors "$root/tests/libcxx/array.cpp" -o array-reference
    timeout 5 ./array-reference
    "$compiler" -std=c++17 -pedantic-errors "$root/tests/libcxx/string.cpp" -o reference
    timeout 5 ./reference
    "$compiler" -std=c++17 -pedantic-errors "$root/tests/libcxx/nested.cpp" -o nested
    timeout 5 ./nested
done
echo 'String find, aliased replace, chained calls, copy, move and nested object ownership OK'
src="$root/tests/libcxx/algorithm.cpp"
for compiler in g++ clang++; do
    "$compiler" -std=c++17 -pedantic-errors "$src" -o reference
    timeout 5 ./reference
done
"$bin" -I "$root/libcxx/include" "$src" -o algorithms
timeout 5 ./algorithms
echo 'Minimal algorithm, numeric and utility headers match standard library cases OK'
src="$root/tests/libcxx/ranges.cpp"
for compiler in g++ clang++; do
    "$compiler" -std=c++17 -pedantic-errors "$src" -o reference
    timeout 5 ./reference
done
"$bin" -I "$root/include" -I "$root/libcxx/include" -DTCPP_FREESTANDING "$root/libc/linux.cpp" "$src" -o ranges
timeout 5 ./ranges
echo 'Array, vector<int>, string ranges, aliasing across growth and algorithm interop OK'
src="$root/tests/libcxx/traits.cpp"
for compiler in g++ clang++; do
    "$compiler" -std=c++17 -pedantic-errors "$src" -o reference
    timeout 5 ./reference
done
"$bin" -I "$root/libcxx/include" "$src" -o traits
timeout 5 ./traits
echo 'Type identity, class and triviality traits and make_pair OK'
src="$root/tests/libcxx/initializer-list.cpp"
for compiler in g++ clang++; do
    "$compiler" -std=c++17 -pedantic-errors "$src" -o reference
    timeout 5 ./reference
done
"$bin" -std=c++17 -I "$root/libcxx/include" "$src" -o lists
timeout 5 ./lists
for body in 'auto x = {};' 'auto x = {1, 2L};' \
    'std::initializer_list<int> x{1.5};' 'std::initializer_list<unsigned char> x{256};' \
    'auto x = {1, 2}; *x.begin()=3;' 'auto x = {1, 2}; x.length=3;' \
    'for (int &v : {1,2}) ++v;' \
    'constexpr int n = std::initializer_list<int>{1,2}.begin()[2];' \
    'constexpr int n = std::initializer_list<int>{1,2}.end()[-3];'
do
    printf '#include <initializer_list>\nint main(){%s}\n' "$body" >bad-list.cpp
    for compiler in "$bin" g++ clang++; do
        status=0
        set -- -std=c++17 -fsyntax-only bad-list.cpp
        if test "$compiler" = "$bin"; then set -- -I "$root/libcxx/include" "$@"
        else set -- -pedantic-errors "$@"; fi
        timeout 10 "$compiler" "$@" >out 2>err || status=$?
        if test "$status" -ne 1; then cat err; echo "unexpected $compiler result $status for $body"; exit 1; fi
        if test "$compiler" = "$bin"; then grep -Fq '[ERROR]' err; fi
    done
done
echo 'initializer_list deduction, backing arrays, pack expansion and ranges OK'
src="$root/tests/libcxx/static-list.cpp"
for compiler in g++ clang++; do
    "$compiler" -std=c++17 -pedantic-errors "$src" -o reference
    timeout 5 ./reference
done
"$bin" -std=c++17 -I "$root/libcxx/include" -c "$src" -o static-list.o
for linker in "$bin" g++; do
    "$linker" static-list.o -o static-list
    timeout 5 ./static-list
done
for body in 'auto v = {};' 'auto v = {1,2L};' \
    'template<class T> void f(int i){constexpr int a[] = {1, i, 2};}' \
    'template<class T> void f(long i){constexpr long n = i;}' \
    'int n; constexpr auto v = {n, 42};' \
    'std::initializer_list<int> v = {2.5};' \
    'void f(){static std::initializer_list<unsigned char> v{300};}' \
    'void f(int n){static constexpr auto v = {n, 2};}' \
    'constexpr auto v = {1,2}; static_assert(v.begin()[-1] == 0);' \
    'constexpr auto v = {1,2}; static_assert(v.end()[0] == 0);' \
    'constexpr auto v = {1,2}; static_assert(v.end()[-3] == 0);' \
    'constexpr auto v = {1,2}; static_assert(v.size() == 3);'
do
    printf '#include <initializer_list>\n%s\n' "$body" >bad-list.cpp
    for compiler in "$bin" g++ clang++; do
        status=0
        set -- -std=c++17 -fsyntax-only bad-list.cpp
        if test "$compiler" = "$bin"; then set -- -I "$root/libcxx/include" "$@"
        else set -- -pedantic-errors "$@"; fi
        timeout 10 "$compiler" "$@" >out 2>err || status=$?
        if test "$status" -ne 1; then cat err; echo "unexpected $compiler result $status for $body"; exit 1; fi
        if test "$compiler" = "$bin"; then grep -Fq '[ERROR]' err; fi
    done
done
# Keep the direct reads above strict on all compilers. GCC versions
# differ in whether they diagnose use after the backing array expires.
for body in \
    'constexpr int f(){auto p=List{42}.begin(); return *p;}' \
    'constexpr const int *get(List v){return v.begin();} constexpr int f(){auto p=get({42}); return *p;}' \
    'constexpr int f(){List a{1};auto p=a.begin();{List b{42};p=b.begin();}return *p;}' \
    'constexpr int f(){List a{1};auto p=a.begin();for(const int &i:{42}){p=&i;break;}return *p;}'
do
    printf '#include <initializer_list>\nusing List=std::initializer_list<int>;\n%s\nstatic_assert(f()==42);\n' "$body" >bad-list.cpp
    for compiler in "$bin" clang++ g++; do
        status=0
        set -- -std=c++17 -fsyntax-only bad-list.cpp
        if test "$compiler" = "$bin"; then set -- -I "$root/libcxx/include" "$@"
        else set -- -pedantic-errors "$@"; fi
        timeout 10 "$compiler" "$@" >out 2>err || status=$?
        echo "initializer_list lifetime $compiler status=$status for $body"
        if test "$compiler" = g++ && test "$status" = 0; then continue; fi
        if test "$status" -ne 1; then cat err; exit 1; fi
        if test "$compiler" = "$bin"; then grep -Fq '[ERROR]' err; fi
    done
done
echo 'Static initializer_list lifetime, constexpr size, pointer relocations and two linkers OK'
src="$root/tests/libcxx/sfinae.cpp"
for compiler in "$bin" g++ clang++; do
    set -- -std=c++17
    if test "$compiler" = "$bin"; then set -- -I "$root/libcxx/include" "$@"
    else set -- -pedantic-errors "$@"; fi
    if ! "$compiler" "$@" "$src" -o sfinae; then
        if test "$compiler" = "$bin"; then "$compiler" "$@" -E "$src" | nl -ba; fi
        exit 1
    fi
    timeout 5 ./sfinae
    for body in 'using Bad = std::enable_if_t<false>;' \
        'int n; auto bad=std::extent_v<int[2], n>;' \
        'static_assert(std::rank_v<int(&)[2]> == 1);' \
        'static_assert(std::extent_v<int[][2], 0> == 2);' \
        'static_assert(std::is_same_v<std::remove_all_extents_t<const int[2]>, int>);' \
        'template<class T> typename T::type f(T); int g(){return f(1);}' \
        'template<class T> std::enable_if_t<std::is_integral_v<T>,int> f(T); int g(){return f(0.5);}' \
        'template<class T> std::enable_if_t<std::is_integral_v<T>,int> f(T); template<class T> std::enable_if_t<std::is_arithmetic_v<T>,int> f(T); int g(){return f(42);}' \
        'struct A{using type=int;}; template<class T> typename T::type f(T){return T::missing;} int g(){return f(A{});}' \
        'template<class T> typename T::type f(T){return 1;} template<class U> typename U::type f(U){return 2;}' \
        'using Bad = typename std::enable_if<false, int>::type;' \
        'template<int N,class T> struct X{}; template<class T> struct X<1,T>{}; template<class U> struct X<1,U>{};' \
        'template<int N,class T> struct X{}; X<1> x;' \
        'template<class T, std::enable_if_t<std::is_integral_v<T>,int> = 0> int f(T){return 1;} int g(){return f(0.5);}' \
        'template<class T,class=std::void_t<typename T::type>> void f(T){} void g(){f(1);}'
    do
        printf '#include <type_traits>\n%s\n' "$body" >bad-sfinae.cpp
        status=0
        timeout 10 "$compiler" "$@" -fsyntax-only bad-sfinae.cpp >out 2>err || status=$?
        if test "$status" -ne 1; then cat err; echo "unexpected $compiler status $status for $body"; exit 1; fi
        if test "$compiler" = "$bin"; then grep -Fq '[ERROR]' err; fi
    done
done
echo 'Value-first templates, partial specializations, enable_if, void_t and arithmetic traits OK'

src="$root/tests/libcxx/array-bound.cpp"
for compiler in "$bin" g++ clang++; do
    set -- -std=c++17
    if test "$compiler" = "$bin"; then
        set -- "$@" -I "$root/include" -I "$root/libcxx/include"
    else
        set -- "$@" -pedantic-errors
    fi
    "$compiler" "$@" -DREPORT_BOUND_TYPE "$src" -o bound-type
    status=0
    timeout 5 ./bound-type || status=$?
    case "$status" in
        0) bound_type=size_t ;;
        1) bound_type=int ;;
        2) bound_type=long ;;
        3) bound_type=unsigned ;;
        *) echo "Unrecognized array bound result $status" >&2; exit 1 ;;
    esac
    echo "Deduced auto array bound: $compiler $bound_type"
    if test "$compiler" = "$bin"; then
        test "$status" -eq 0
        set -- "$@" -DTCPP_REQUIRE_BOUND_TYPE
    fi
    if ! "$compiler" "$@" "$src" -o array-bound; then
        if test "$compiler" = "$bin"; then "$compiler" "$@" -E "$src" | nl -ba; fi
        exit 1
    fi
    timeout 5 ./array-bound
    for code in \
        '#include <array>
void f(){std::array<int,2> a{}; auto [x] = a;}' \
        '#include <array>
void f(){std::array<int,2> a{}; auto [x,y,z] = a;}' \
        '#include <array>
void f(){std::array<int,2> a{}; const auto &[x,y]=a; ++x;}' \
        '#include <array>
void f(){std::array<int,2> a{}; std::get<2>(a);}' \
        'template<class T,int N> struct A{}; template<class> struct M; template<class T,int N> struct M<A<T,N>>{}; template<class U,int D> struct M<A<U,D>>{};' \
        'template<class T,int N> struct A{}; template<int,class> struct M; template<int I,class T,int N> struct M<I,A<T,N>>{}; template<class T> struct M<0,T>{}; M<0,A<int,2>> m;' \
        'struct A{int a[2];}; constexpr A x{{1,2}}; constexpr const int *f(A y){return y.a;} static_assert(*f(x)==1);' \
        'struct A{int n;}; constexpr A x{42}; constexpr const int *f(A y){return &y.n;} static_assert(*f(x)==42);' \
        'struct A{int a[2];}; constexpr const int *f(){constexpr A y{{1,2}};return y.a;} static_assert(*f()==1);' \
        'struct A{int a[2]; constexpr A(){} }; constexpr A x{};' \
        'struct A{int a[2]; int b;}; constexpr A x{{1,2},3}; static_assert(x.a[2]==3);' \
        'struct A{mutable int a[2];}; constexpr A x{{1,2}}; static_assert(x.a[0]==1);' \
        'constexpr const int &fetch(const int *p,int i){return p[i];} constexpr int a[]={1,2}; static_assert(fetch(a,2)==0);' \
        'template<class T,int N,class F> void f(T (&)[N],F); int a[2]; void g(){f<int,3>(a,0);}' \
        'template<class T,int N,class U> void f(T (&)[N],U,U); int a[2]; void g(){f(a,1,2L);}' \
        'template<class T,int N,class U> void f(T (&)[N]); int a[2]; void g(){f(a);}' \
        'template<class T,int N,class T> void f(T (&)[N]);' \
        'template<class T,int N,class F> void f(T (&)[N],int F);' \
        'template<int N> void f(int (&)[N]); int a[2]; int b[3]; void g(){f<3>(a);}' \
        'template<int N> void f(int (&)[N], int (&)[N]); int a[2]; int b[3]; void g(){f(a,b);}' \
        'template<int N> void f(int (&)[N]); void g(int *p){f(p);}' \
        'template<int N> void f(int (&)[N]); const int a[2]={}; void g(){f(a);}' \
        'template<int N> constexpr int read(int (&a)[N]){return a[0];} int a[2]; static_assert(read(a)==0);'
    do
        echo "$code" >bound-error.cpp
        status=0
        timeout 10 "$compiler" "$@" -fsyntax-only bound-error.cpp >out 2>log || status=$?
        if test "$status" -ne 1; then echo "unexpected status $status for $compiler on $code" >&2; exit 1; fi
        if test "$compiler" = "$bin"; then grep -Fq '[ERROR]' log; fi
    done
done
echo 'Array reference deduction, repeated bounds, constexpr size and iterator access OK'
exit "$suite_failed"
