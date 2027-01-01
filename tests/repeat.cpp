#include "tcpp.h"
#include <stdio.h>
#include <string.h>

// Both sources share the specialization. Only the selected constructor
// differs, so a stale diagnostic or instantiation affects the next pass.
#define MEMBER_CASE "struct P { int n; };" \
    "template<class T> struct Holder { T item = T(42);" \
    " Holder(){} Holder(T v): item(v){} };"
static const char supplied[] = MEMBER_CASE
    "int main(){ Holder<P> h{P{21}}; return h.item.n != 21; }";
static const char missing[] = MEMBER_CASE
    "int main(){ Holder<P> h; return h.item.n; }";
#undef MEMBER_CASE

// Both variants share a byte offset. A failed inactive read must not
// affect the next translation unit, even when it declares the same names.
#define UNION_CASE "struct Packet { char tag; union { unsigned code : 6; int data; };" \
    "constexpr Packet(int n):tag(1),code(n){} }; constexpr Packet p(37);"
static const char active[] = UNION_CASE
    "static_assert(p.code==37); int main(){return p.code!=37;}";
static const char inactive[] = UNION_CASE
    "static_assert(p.data==37); int main(){return 0;}";
#undef UNION_CASE

// The union marker and the selected object's first int have the same
// address. A static reference must retain the enclosing branch identity.
#define RECORD_CASE "struct Item {int n; constexpr Item(int x):n(x){} };" \
    "union Slot {Item a; Item b; constexpr Slot():b(42){} }; constexpr Slot slot;" \
    "struct Alias {static constexpr const int &r=slot."
#define RECORD_CHECK ".n;}; static_assert(Alias::r==42); int main(){return Alias::r!=42;}"
static const char selected[] = RECORD_CASE "b" RECORD_CHECK;
static const char unselected[] = RECORD_CASE "a" RECORD_CHECK;
#undef RECORD_CHECK
#undef RECORD_CASE

// Fail after instantiating a generic closure and borrowing a local.
#define CLOSURE_CASE "constexpr int apply(int n) {" \
    "auto add=[&n](auto x){n+=x;}; add(2); return n;}" \
    "constexpr int answer=apply(40);"
static const char borrowed[] = CLOSURE_CASE
    "static_assert(answer==42); int main(){return answer!=42;}";
static const char wrong_result[] = CLOSURE_CASE
    "static_assert(answer==41); int main(){return 0;}";
#undef CLOSURE_CASE

#define ENUM_CASE "enum class Code:unsigned char; constexpr Code c{42};"
static const char enum_ok[] = ENUM_CASE
    "enum class Code:unsigned char { answer=42 }; int main(){return c!=Code::answer;}";
static const char enum_error[] = ENUM_CASE
    "enum class Code:short { answer=42 }; int main(){return 0;}";
#undef ENUM_CASE

#define BLOCK_CASE "int f(int x, ...){__builtin_va_list ap; __builtin_va_start(ap,x);" \
    "enum class E:short{value=42}; E item=__builtin_va_arg(ap,E); __builtin_va_end(ap);"
static const char block_ok[] = BLOCK_CASE
    "{enum class E{value};} return item!=E::value;}";
static const char block_error[] = BLOCK_CASE
    "{enum class E{value}; item=E::value;} return 0;}";
#undef BLOCK_CASE

#define ARRAY_CASE "constexpr int pick(int i){constexpr int a[]={19,23};" \
    "return [&]{return a[i];}();}"
static const char indexed[] = ARRAY_CASE
    "static_assert(pick(0)+pick(1)==42); int main(){return pick(1)!=23;}";
static const char past_end[] = ARRAY_CASE
    "static_assert(pick(2)==0); int main(){return 0;}";
#undef ARRAY_CASE

#define WRITE_CASE "struct Cells{int values[2];}; constexpr int place(int i){" \
    "Cells cells{}; auto put=[&]{cells.values[i]+=42;}; put(); return cells.values[1];}"
static const char write_ok[] = WRITE_CASE
    "static_assert(place(1)==42); int main(){return place(1)!=42;}";
static const char write_error[] = WRITE_CASE
    "static_assert(place(2)==0); int main(){return 0;}";
#undef WRITE_CASE

#define ROW_CASE "constexpr int a[2][2]={{5,7},{19,23}};" \
    "constexpr const int *row(int i){return a[i];}" \
    "constexpr const int *last=row(1)+1;"
static const char matrix_ok[] = ROW_CASE
    "static_assert(last[-1]+*last==42); int main(){return *last!=23;}";
static const char matrix_error[] = ROW_CASE
    "static_assert(row(0)[2]==19); int main(){return 0;}";
#undef ROW_CASE

// A failed cycle must not leave an edge in the next unit's overload set.
#define DELEGATE_CASE "struct A {int value; constexpr A():A(42){} constexpr A(int n):"
static const char delegate_ok[] = DELEGATE_CASE
    "value(n){} }; constexpr A a{}; static_assert(a.value==42); int main(){return a.value!=42;}";
static const char delegate_error[] = DELEGATE_CASE "A(){} };";
#undef DELEGATE_CASE

#define NESTED_CASE "struct Table{struct Row{int v[2];} data[2];};" \
    "constexpr Table a={{{{1,2}},{{19,23}}}}; constexpr auto p=a.data[1].v+1;"
static const char nested_ok[] = NESTED_CASE
    "static_assert(p[-1]+*p==42); int main(){return *p!=23;}";
static const char nested_error[] = NESTED_CASE "static_assert(p[-2]==2);";
#undef NESTED_CASE

#define POINTER_CASE "constexpr int grid[][2]={{1,2},{19,23}};" \
    "struct View{const int *p;}; constexpr View v{grid[1]+1};" \
    "constexpr const int *a[]={v.p,nullptr};"
static const char pointers_ok[] = POINTER_CASE
    "static_assert(!a[1] && a[0][-1]+*a[0]==42); int main(){return *v.p!=23;}";
static const char pointers_error[] = POINTER_CASE "static_assert(*a[1]==0);";
#undef POINTER_CASE

#define ALIGN_CASE "int f(int n){alignas(4096) int page[2]={n,1};"
static const char aligned_ok[] = ALIGN_CASE
    "return page[0]+page[1];} int main(){return f(41)!=42;}";
static const char aligned_error[] = ALIGN_CASE "alignas(3) int invalid; return 0;}";
#undef ALIGN_CASE

#define PLACEMENT_CASE "struct X{int n; void *operator new(unsigned long,void *p){return p;}" \
    "X(int x):n(x){} }; int f(void *p){ X *x=new(p) X(42);"
static const char placed_ok[] = PLACEMENT_CASE "return x->n;}";
static const char placed_error[] = PLACEMENT_CASE "X *y=new X(1); return y->n;}";
#undef PLACEMENT_CASE

#define CHAIN_CASE "struct Link {int n; const Link *p;}; constexpr Link a{42,nullptr};" \
    "constexpr Link b{0,&a}; constexpr const Link *head=&b;"
static const char chain_ok[] = CHAIN_CASE "static_assert(head->p->n==42); int f(){return head->p->n;}";
static const char chain_error[] = CHAIN_CASE "static_assert(head->p->p->n==0);";
#undef CHAIN_CASE

// Reuse the same states after a failed universal name and raw delimiter.
static const char unicode_ok[] =
    "constexpr char16_t a[]=u\"\\U0001f642\";"
    "static_assert(a[0]==0xd83d && a[1]==0xde42);"
    "int read(){return a[1];}";
static const char unicode_error[] =
    "constexpr char16_t a[]=u\"\\U0001f642\\ud800\";";
static const char raw_ok[] =
    "constexpr char s[]=R\"tag(a\\\nb)tag\";"
    "static_assert(sizeof(s)==5); int read(){return s[2];}";
static const char raw_error[] =
    "constexpr char s[]=R\"tag(a\\\nb)wrong\";";

static const char suffix_ok[] =
    "constexpr unsigned long operator\"\" _n(const char16_t *, unsigned long n){return n;}"
    "static_assert(u\"ab\"_n==2); int read(){return u\"abc\"_n;}";
static const char suffix_error[] =
    "int operator\"\" _n(const char16_t *, unsigned long); int read(){return u\"a\"_n \"b\"_m;}";

static const char reference_ok[] =
    "constexpr int one(int n) noexcept{return n+1;}"
    "template<int (&F)(int) noexcept> constexpr int apply(int n){return F(n);}"
    "static_assert(apply<one>(41)==42); int f(){return apply<one>(2);}";
static const char reference_error[] =
    "int one(int n){return n+1;}"
    "template<int (&F)(int) noexcept> int apply(int n){return F(n);}"
    "int f(){return apply<one>(2);}";

static const char specialized_ok[] =
    "template<char... C> constexpr int operator\"\" _n(){return sizeof...(C);}"
    "template<> constexpr int operator\"\" _n<'1'>(){return 42;}"
    "static_assert(1_n==42 && 12_n==2); int f(){return 1_n;}";
static const char specialized_error[] =
    "template<class T> int add(T n){return n+1;}"
    "int f(){return add(41);} template<> int add<int>(int n){return n;}";

// The failed expression has already installed static relocations. A retry
// must rebuild each element's row view without reusing old evaluator storage.
#define RECEIVER_CASE "struct Item{int n=42; Item *p=this;};" \
    "struct Row{int prefix=7; Item cells[2][3];};" \
    "struct Record:Row{constexpr Record():Row(){}}; constexpr Record r;"
static const char receiver_ok[] = RECEIVER_CASE
    "static_assert(r.cells[1][2].p==&r.cells[1][2]); int f(){return r.cells[1][2].p->n;}";
static const char receiver_error[] = RECEIVER_CASE
    "static_assert(r.cells[0][2].p[1].n==42);";
#undef RECEIVER_CASE

// Trigger a diagnostic after materializing the allocation helpers and
// several stores. No stale helper or partial expression may survive.
static const char allocation_ok[] =
    "int f(int n){int *p=new int[n]{19,23}; if(!p)return 0;"
    "int v=p[0]+p[1]; delete[] p; return v;}";
static const char allocation_error[] =
    "int f(int n){int *p=new int[n]{19,23,0.5}; delete[] p; return 0;}";

static const char method_ok[] =
    "struct C{int n; int f(int x)const{return n+x;}};"
    "int test(const C &c){int (C::*p)(int)const=&C::f; return (c.*p)(22);}";
static const char method_error[] =
    "struct C{int n; int f(int x){return n+x;}};"
    "int test(const C &c){int (C::*p)(int)=&C::f; return (c.*p)(22);}";

// Materialize the secondary entry and RTTI before the bad declaration.
// A subsequent compile must rebuild all relocation targets from scratch.
#define MULTIPLE_CASE "struct A{virtual int f(){return 1;}};" \
    "struct B{virtual int g(){return 2;}};" \
    "struct C:A,B{int g()override{return 42;}};" \
    "int read(){C c; B *p=&c; return dynamic_cast<A*>(p)?p->g():0;}"
static const char multiple_ok[] = MULTIPLE_CASE;
static const char multiple_error[] = MULTIPLE_CASE
    "struct D:A,B{long g()override;};";
#undef MULTIPLE_CASE

// Leave both construction tables and return adjustments in the failed unit.
#define SHARED_CASE "struct A{virtual A *f(){return this;}};" \
    "struct B:virtual A{B(){} B *f()override{return this;}};" \
    "struct C:virtual A{C *f()override{return this;}};" \
    "struct D:B,C{D *f()override{return this;}};" \
    "int read(){D d; A *p=&d; return p->f()==p;}"
static const char shared_ok[] = SHARED_CASE;
static const char shared_error[] = SHARED_CASE "struct Conflict:B,C{};";
#undef SHARED_CASE

#define DESTROY_CASE "struct A{~A(){}}; struct B{A first; A second;};" \
    "void clear(B *p){p->~B();"
static const char destroy_ok[] = DESTROY_CASE "}";
static const char destroy_error[] = DESTROY_CASE "p->~A();}";
#undef DESTROY_CASE

#define EXCEPTION_CASE "struct G{~G(){}}; int read(int n){try{G g; if(n) throw n; return 0;}" \
    "catch(int &e){if(e<0) throw; return e;} catch(...){return -1;}"
static const char exception_ok[] = EXCEPTION_CASE "}";
static const char exception_error[] = EXCEPTION_CASE "catch(double){return 1;}}";
#undef EXCEPTION_CASE

#define THROWN_CASE "struct E{int n; E(int v):n(v){} E(const E&)=delete; ~E(){}};" \
    "int f() try {throw E(42);} catch(const E& e){return e.n;}"
static const char thrown_ok[] = THROWN_CASE;
static const char thrown_error[] = THROWN_CASE "void bad(){try{}catch(E e){}}";
#undef THROWN_CASE

#define RTTI_THROW_CASE "struct A{virtual int f(){return 1;}}; struct B:A{};" \
    "int test(A &a){try{return dynamic_cast<B&>(a).f();} catch(...){return 2;}"
static const char rtti_throw_ok[] = RTTI_THROW_CASE "}";
static const char rtti_throw_error[] = RTTI_THROW_CASE "catch(int){return 3;}}";
#undef RTTI_THROW_CASE

#define ALLOCATION_THROW_CASE "struct E{E(){throw 42;} ~E(){}};" \
    "int test(int n){try{auto p=new E[n][2]; delete[] p;} catch(int k){return k;} return 0;}"
static const char new_throw_ok[] = ALLOCATION_THROW_CASE;
static const char new_throw_error[] = ALLOCATION_THROW_CASE "void bad(){new E[-2];}";
#undef ALLOCATION_THROW_CASE

#define CONVERSION_CASE "struct A{operator long()const{return 42;}};int f(long n){return n;}int f(double){return 0;}"
static const char conversion_ok[] = CONVERSION_CASE "int test(){return f(A{});}";
static const char conversion_error[] = CONVERSION_CASE
    "struct B{operator long();operator double();};int test(){return f(B{});}";
#undef CONVERSION_CASE

#define REF_CASE "struct A{int n;operator int&() &{return n;}operator const int&()const &{return n;}};"
static const char ref_cast_ok[] = REF_CASE "int test(A &a){int &n=a;return ++n;}";
static const char ref_cast_error[] = REF_CASE "int test(const A &a){int &n=a;return ++n;}";
#undef REF_CASE

#define CAST_TEMPLATE_CASE "struct S{int n;template<class T> operator T()const{return n;}};"
static const char cast_template_ok[] = CAST_TEMPLATE_CASE
    "long f(S a){long n=a;return n+a.operator int();}";
static const char cast_template_error[] = CAST_TEMPLATE_CASE
    "int f(int);int f(long);int test(S a){return f(a);}";
#undef CAST_TEMPLATE_CASE

#define QUALIFIED_CASE "template<class A,class B,class C=B>struct X{C n;operator C()const{return n;}int f();};" \
    "template<class T,class U,class V>int X<T,U,V>::f(){int(X<T,U,V>::*p)()const=&X<T,U,V>::operator int;return (this->*p)();}"
static const char qualified_ok[] = QUALIFIED_CASE "int test(){X<long,int> x{42};return x.f();}";
static const char qualified_error[] = QUALIFIED_CASE "int test(){X<long,int,short> x{42};return x.f();}";
#undef QUALIFIED_CASE

#define ADDRESS_CASE "struct C{template<class T>int get(T v)const{return T::unused;}" \
    "template<class T>int get(T *p)const{return *p;}};"
static const char address_ok[] = ADDRESS_CASE
    "int test(C c,int *p){int(C::*f)(int*)const=&C::get;return (c.*f)(p);}";
static const char address_error[] = ADDRESS_CASE
    "int test(C c,int *p){int(C::*f)(int)const=&C::get;return (c.*f)(*p);}";
#undef ADDRESS_CASE

#define MOVE_RETURN_CASE "struct I{int n;};struct R{int n;R(I&& v):n(v.n){} R(I&)=delete;};"
static const char move_return_ok[] = MOVE_RETURN_CASE "R test(I v){return (v);}";
static const char move_return_error[] = MOVE_RETURN_CASE "R test(I &v){return (v);}";
#undef MOVE_RETURN_CASE

#define METHOD_PACK_CASE "template<class C,class R,class...A>int arity(R(C::*)(A...)const &){return sizeof...(A);}"
static const char method_pack_ok[] = METHOD_PACK_CASE
    "struct C{int f(int)const &;};int test(){return arity(&C::f);}";
static const char method_pack_error[] = METHOD_PACK_CASE
    "struct C{int f(int)const &&;};int test(){return arity(&C::f);}";
#undef METHOD_PACK_CASE

#define CV_CASE "struct V{int n;int get()const volatile{return n;}};"
static const char cv_ok[] = CV_CASE
    "int test(volatile V &v){volatile int &n=v.n; n=42;return v.get();}";
static const char cv_error[] = CV_CASE
    "int test(volatile V &v){const int &n=v.n;return n;}";
#undef CV_CASE

#define CALLBACK_CASE "template<class T> struct C{static T (*f)(T);};" \
    "template<class T> T (*C<T>::f)(T)=[](T n){return "
static const char callback_ok[] = CALLBACK_CASE "n;};int test(){return C<int>::f(42);}";
static const char callback_error[] = CALLBACK_CASE "n+1L;};int test(){return C<int>::f(42);}";
#undef CALLBACK_CASE

#define REPLACEMENT_CASE "int read(){int *p=new int(42);int n=*p;delete p;return n;}" \
    "alignas(16) char buf[16];void *operator new(unsigned long){return buf;}"
static const char replacement_ok[] = REPLACEMENT_CASE "void operator delete(void*)noexcept{}";
static const char replacement_error[] = REPLACEMENT_CASE "void operator delete(int*)noexcept{}";
#undef REPLACEMENT_CASE

#define ARRAY_PACK_CASE "struct P{int n;};template<int... I>int read(){P a[2]={P{I}...};" \
    "return a[0].n+a[1].n;}int test(){return read<"
static const char array_pack_ok[] = ARRAY_PACK_CASE "19,23>();}";
static const char array_pack_error[] = ARRAY_PACK_CASE "19,23,1>();}";
#undef ARRAY_PACK_CASE

#define USING_OP_CASE "template<class T>struct B{operator T(){return 42;}};" \
    "template<class... T>struct D:private B<T>...{using B<T>::operator "
static const char using_op_ok[] = USING_OP_CASE "T...;};int test(){D<int,long> d;return d;}";
static const char using_op_error[] = USING_OP_CASE "int...;};int test(){D<int,long> d;return d;}";
#undef USING_OP_CASE

#define DEDUCTION_CASE "template<int> struct A{};template<int> struct B{};" \
    "template<template<int>class F> int select(F<3>,F<4>){return 42;}" \
    "int test(){A<3> a;"
static const char deduction_ok[] = DEDUCTION_CASE "A<4> b;return select(a,b);}";
static const char deduction_error[] = DEDUCTION_CASE "B<4> b;return select(a,b);}";
#undef DEDUCTION_CASE

#define FORWARD_CASE "struct X; X create(); using F=X(*)();"
static const char forward_ok[] = FORWARD_CASE
    "struct X{double d;long n;};long test(F f){X x=f();return x.n;}";
static const char forward_error[] = FORWARD_CASE "void test(F f){f();}";
#undef FORWARD_CASE

#define QUERY_CASE "struct R; R read(); using T=decltype("
static const char query_ok[] = QUERY_CASE "read()); struct R{int value;};int test(){T a{42};return a.value;}";
static const char query_error[] = QUERY_CASE "(read(),0));";
#undef QUERY_CASE
#define DEPENDENT_CASES "struct A{using type=int;};struct B{};template<class T>int f(T,typename T::type x){return x;}"
static const char dependent_ok[] = DEPENDENT_CASES "int test(){return f(A{},42);}";
static const char dependent_error[] = DEPENDENT_CASES "int test(){return f(B{},42);}";
#define VALUE_CASES "template<int N>struct V{static constexpr int n=N;};"
static const char expression_ok[] = VALUE_CASES "int f(){return V<4==4?42:0>::n;}";
static const char expression_error[] = VALUE_CASES "int i;int f(){return V<i==4?42:0>::n;}";
#define CAPTURED_CASES "template<class... T>int f(T... x){return [&](auto... y){return ((x+y)+...);}(10,20);}"
static const char captured_ok[] = CAPTURED_CASES "int test(){return f(5,7);}";
static const char captured_error[] = CAPTURED_CASES "int test(){return f(5);}";
#define FOLD_CASES "template<int>struct A{};template<int... I>int f(A<(I+...)>){return (I+...);}"
static const char fold_ok[] = FOLD_CASES "int test(){return f<20,22>({});}";
static const char fold_error[] = FOLD_CASES "int test(){return f<>({});}";
#define MIXED_CASES "template<int...>struct S{};template<int... I,class... T>int f(S<I...>,T... x){return (0+...+(I*x));}"
static const char mixed_pack_ok[] = MIXED_CASES "int test(){return f(S<2,3>{},6,10);}";
static const char mixed_pack_error[] = MIXED_CASES "int test(){return f(S<2,3>{},6);}";
#define REPEATED_CASES "template<class...>struct L{};template<class... A,class... B>int f(L<A...>,L<A...>,B...){return sizeof...(A);}"
static const char repeated_pack_ok[] = REPEATED_CASES "int test(){return f(L<int>{},L<int>{},1,2);}";
static const char repeated_pack_error[] = REPEATED_CASES "int test(){return f(L<int>{},L<long>{},1,2);}";
#define DEDUCED_ADDRESS "template<class T>struct A{auto f(){return 42;}auto f(int x){return "
#define SELECT_DEDUCED ";}};int run(){int(A<int>::*p)()=&A<int>::f;A<int>a;return (a.*p)();}"
static const char deduced_address_ok[] = DEDUCED_ADDRESS "x+1" SELECT_DEDUCED;
static const char deduced_address_error[] = DEDUCED_ADDRESS "T::missing" SELECT_DEDUCED;
#define VALUE_PREFIX "template<int A,auto B,unsigned char C,auto... R>struct V{static constexpr int n=A+B+C+sizeof...(R);};"
static const char value_prefix_ok[] = VALUE_PREFIX "int f(){return V<1,2,38,5>::n;}";
static const char value_prefix_error[] = VALUE_PREFIX "int f(){return V<1,2,256,5>::n;}";
#define VALUE_PATTERN "template<auto...>struct V;template<int A,auto B,auto... R>struct V<A,B,R...>{static constexpr int n=A+B+sizeof...(R);};"
static const char value_pattern_ok[] = VALUE_PATTERN "int f(){return V<20,21,5>::n;}";
static const char value_pattern_error[] = VALUE_PATTERN "int f(){return V<20L,21,5>::n;}";
#define VALUE_FUNCTION "template<auto A,auto B,int... R>int f(){return A+B+(0+...+R);}"
static const char value_function_ok[] = VALUE_FUNCTION "int g(){return f<20,21,1>();}";
static const char value_function_error[] = VALUE_FUNCTION "int g(){return f<20>();}";
#define QUERY_BASE "struct A{int n;A(int x):n(x){}};A origin();struct D:decltype(origin()){D():decltype(origin())(42)"
static const char query_base_ok[] = QUERY_BASE "{} };int f(){D d;return d.n;}";
static const char query_base_error[] = QUERY_BASE ",A(40){} };int f(){D d;return d.n;}";
#undef QUERY_BASE
#define QUERY_FIELD "struct A{int n;};A probe();int f(){A a{42};int decltype(probe())::*p=&decltype(a)::"
static const char query_field_ok[] = QUERY_FIELD "n;return a.*p;}";
static const char query_field_error[] = QUERY_FIELD "missing;return a.*p;}";
#undef QUERY_FIELD
#define TRAILING_CASE "struct A{int n;};template<class T>auto f(T &x)->decltype((x.n));" \
    "template<class U>auto f(U &y)->decltype((y.n)){return y.n;}"
static const char trailing_ok[] = TRAILING_CASE "int g(){A a{42};return f(a);}";
static const char trailing_error[] = TRAILING_CASE "int g(){int a=42;return f(a);}";
#undef TRAILING_CASE
#define GLOBAL_CASE "struct A{int n;};A a=A{42};"
static const char global_value_ok[] = GLOBAL_CASE "int g(){return a.n;}";
static const char global_value_error[] = GLOBAL_CASE "static_assert(a.n==42);";
#undef GLOBAL_CASE
#define SHARED_CTOR "struct A{int n;A(int x):n(x){}};struct L:virtual A{using A::A;};" \
    "struct R:virtual A{using A::A;};struct D:L,R{using L::L,R::R;};"
static const char diamond_ok[] = SHARED_CTOR "int g(){D d(42);return d.n;}";
static const char diamond_error[] = SHARED_CTOR "int g(){D d(42);D e;return e.n;}";
#undef SHARED_CTOR
#define SHARED_MODEL "struct A{template<class T>A(T*p):n(*p){}int n;};" \
    "struct L:virtual A{using A::A;};struct R:virtual A{using A::A;};struct D:L,R{using L::L,R::R;};"
static const char diamond_model_ok[] = SHARED_MODEL "int g(int*p){D d(p);D e(p);return e.n;}";
static const char diamond_model_error[] = SHARED_MODEL "int g(int*p){D d(p);D e(2);return e.n;}";
#undef SHARED_MODEL
#define INHERITED_CTOR "struct A{A(int n):x(n){}int x;};struct B:A{using A::A;int y=x+2;};"
static const char inherited_ok[] = INHERITED_CTOR "int g(){B b(40);return b.y;}";
static const char inherited_error[] = INHERITED_CTOR "int g(){B b;return b.y;}";
#undef INHERITED_CTOR
#define INHERITED_MODEL "struct A{template<class T>A(T*p):x(*p){}int x;};struct B:A{using A::A;};"
static const char inherited_model_ok[] = INHERITED_MODEL "int g(int*p){B b(p);return b.x;}";
static const char inherited_model_error[] = INHERITED_MODEL "int g(int n){B b(n);return b.x;}";
#undef INHERITED_MODEL
#define IMPORT_TEMPLATE "struct A{template<class T>static int f(T n){return n*2;}" \
    "template<class T>int f(T*p)const{return *p;}};struct B:A{using A::f;};"
static const char template_call_ok[] = IMPORT_TEMPLATE "int g(B& b,int*p){return b.f(p);}";
static const char template_call_error[] = IMPORT_TEMPLATE "int g(int*p){return B::f(p);}";
static const char template_pointer_ok[] = IMPORT_TEMPLATE
    "int g(A& a,int*n){int(A::*p)(int*)const=&B::f<int>;return (a.*p)(n);}";
static const char template_pointer_error[] = IMPORT_TEMPLATE
    "int g(){int(A::*p)(long*)const=&B::f<int>;return 0;}";
#undef IMPORT_TEMPLATE
#define GENERIC_VISIT "template<class... F>struct V:F...{using F::operator()...;};" \
    "int g(){auto a=[](auto *p){return *p;};auto b=[](int n){return n;};" \
    "V<decltype(a),decltype(b)> v{a,b};int n=42;"
static const char visit_ok[] = GENERIC_VISIT "return v(&n);}";
static const char visit_error[] = GENERIC_VISIT "return v();}";
#undef GENERIC_VISIT
#define GENERIC_TARGET "int run(int(*f)(int)){return f(40);}" \
    "int run(long(*f)(long)){return f(2);}"
static const char target_ok[] = GENERIC_TARGET "int g(){return run([](auto x)->int{return x+2;});}";
static const char target_error[] = GENERIC_TARGET "int g(){return run([](auto x){return x;});}";
#undef GENERIC_TARGET
#define IMPORT_CALL "struct A{int f(int)const{return 42;}static int f(long){return 1;}};struct B:A{using A::f;};"
static const char import_call_ok[] = IMPORT_CALL "int g(B &b){return b.f(1);}";
static const char import_call_error[] = IMPORT_CALL "int g(){return B::f(1);}";
static const char import_pointer_ok[] = IMPORT_CALL "int g(){int(*p)(long)=&B::f;return p(1);}";
static const char import_pointer_error[] = IMPORT_CALL "int g(){int(*p)(int)=&B::f;return p(1);}";
#define CALLBACK_FIELD "struct A{int(*p)(int);A():p("
static const char callback_field_ok[] = CALLBACK_FIELD "[](auto x){return x+1;}){}};int f(){A a;return a.p(41);}";
static const char callback_field_error[] = CALLBACK_FIELD "[](auto x){return x+1L;}){}};int f(){A a;return a.p(41);}";
#define CALLBACK_SELECT "int f(int(*)(int));int f(long(*)(long));int g(int n){return f("
static const char callback_select_ok[] = CALLBACK_SELECT "[](int i){return i+1;});}";
static const char callback_select_error[] = CALLBACK_SELECT "[n](int i){return i+n;});}";
#define SINGLETON_CASE "template<class...T>struct A{};template<class T>struct A<T>{using type=T;};template<class...T,class R=typename A<T...>::type>R f(T...){return 42;}"
static const char singleton_ok[] = SINGLETON_CASE "int g(){return f(1);}";
static const char singleton_error[] = SINGLETON_CASE "int g(){return f(1,2);}";
#define OUTSIDE_CTOR "template<class T>struct A{T n;A(T);~A();};template<class U>A<U>::~A(){} template<class V>A<V>::A(V x):"
static const char outside_ctor_ok[] = OUTSIDE_CTOR "n(x){} int f(){A<int> a(42);return a.n;}";
static const char outside_ctor_error[] = OUTSIDE_CTOR "n(V::missing){} int f(){A<int> a(42);return a.n;}";
#define OUTSIDE_RESULT "template<class T>struct A{T n;auto operator()(int)const;};template<class U>auto A<U>::operator()(int x)const{return "
static const char outside_result_ok[] = OUTSIDE_RESULT "n+x;} int f(){A<int>a{40};return a(2);}";
static const char outside_result_error[] = OUTSIDE_RESULT "U::missing;} int f(){A<int>a{40};return a(2);}";
#define CLASS_EXTERN "template<class T>struct A{static T n;T get(){return n;}};extern template struct A<int>;template<class U>U A<U>::n=42;"
static const char class_extern_ok[] = CLASS_EXTERN "template struct A<int>;";
static const char class_extern_error[] = CLASS_EXTERN "template long A<int>::n;";
#define SPECIAL_EXTERN "template<class T>struct A{A(T){} operator T()const{return 42;}};extern template A<int>::A(int);"
static const char special_extern_ok[] = SPECIAL_EXTERN "template A<int>::A(int);template A<int>::operator int()const;";
static const char special_extern_error[] = SPECIAL_EXTERN "template A<int>::operator long()const;";
#define FORCE_MEMBER "template<class T>struct A{int ok(){return 42;}int bad(){return T::missing;}};"
static const char force_member_ok[] = FORCE_MEMBER "extern template int A<int>::ok();template int A<int>::ok();";
static const char force_member_error[] = FORCE_MEMBER "template int A<int>::bad();";
#define EXTRA_TYPES "template<class A,class B,class C> C f(A a,B b,C c,C d){return a+b+c+d;}"
static const char extra_types_ok[] = EXTRA_TYPES "long g(){return f(1,2,3L,36L);}";
static const char extra_types_error[] = EXTRA_TYPES "long g(){return f(1,2,3L,36);}";
#define MODEL_TYPES "template<class T>struct A{T n;};template<class T>struct B{T n;};"
#define MODEL_CALL MODEL_TYPES "template<class T,template<class>class F>int read(F<T>a,F<T>b){return a.n+b.n;}"
static const char model_call_ok[] = MODEL_CALL "int get(){return read(A<int>{40},A<int>{2});}";
static const char model_call_error[] = MODEL_CALL "int get(){return read(A<int>{40},B<int>{2});}";
#define MODEL_ALIAS MODEL_TYPES "template<template<class>class F>using Field=F<int>;"
static const char model_alias_ok[] = MODEL_ALIAS "int get(Field<A> a){return a.n;}";
static const char model_alias_error[] = MODEL_ALIAS "int get(Field<int> a){return a.n;}";
#define NESTED_METHOD "template<class T>struct A{template<class U>T f(U)const;};A<int>a;template<class X>template<class Y>X A<X>::f(Y y)"
static const char nested_method_ok[] = NESTED_METHOD "const{return y;}int read(){return a.f(42L);}";
static const char nested_method_error[] = NESTED_METHOD "{return y;}";
#define FRIEND_FAMILY "template<class>struct F;class A{template<class>friend struct F;int n;};"
static const char friend_family_ok[] = FRIEND_FAMILY "template<class T>struct F{static int get(A&a){return a.n;}};int read(A&a){return F<int>::get(a);}";
static const char friend_family_error[] = FRIEND_FAMILY "template<class T>struct G{static int get(A&a){return a.n;}};int read(A&a){return G<int>::get(a);}";
#define POLY_CONSTANT "struct A{int n;constexpr A(int v):n(v){} virtual int get()const{return n;}};constexpr A a(42);"
static const char poly_constant_ok[] = POLY_CONSTANT "static_assert(a.n==42);int read(const A& r){return r.get();}";
static const char poly_constant_error[] = POLY_CONSTANT "static_assert(a.get()==42);";
#define LAMBDA_SCOPE "struct T{static constexpr int x[2]={4,42};int n;static constexpr int y=[]"
static const char scope_ok[] = LAMBDA_SCOPE "{return x[1];}();};static_assert(T::y==42);";
static const char scope_error[] = LAMBDA_SCOPE "{return n;}();};";
#define RECEIVER "struct A{int n;constexpr int add(){return ++n;}};"
static const char mutable_receiver_ok[] = RECEIVER "static_assert(A{41}.add()==42);";
static const char mutable_receiver_error[] = RECEIVER "constexpr A a{41};constexpr int n=a.add();";
#define LAZY_MEMBER "template<class T>struct A{int f(){return T::missing;} int get(){return 42;}};"
static const char lazy_method_ok[] = LAZY_MEMBER "int read(){A<int> a;return a.get();}";
static const char lazy_method_error[] = LAZY_MEMBER "int read(){A<int> a;return a.f();}";
static const char direct_variable_ok[] = "template<int N>auto n(N);int f(){return n<42>;}";
static const char direct_variable_error[] = "template<int N>auto n(N,1);int f(){return n<42>;}";

#define METHOD_VALUE "struct G{int read() const{return 42;} int read(int){return 0;}};" \
    "template<class C,int(C::*M)() const=nullptr>struct Getter{static int get(C& c){return M?(c.*M)():0;}};"
static const char method_value_ok[] = METHOD_VALUE "int f(){G g;return Getter<G,&G::read>::get(g);}";
static const char method_value_error[] = METHOD_VALUE "Getter<int> wrong;";
#define TYPED_METHOD "struct G{int read(){return 42;}};template<class C,class R,R(C::*M)()>struct Bind{};"
static const char typed_method_ok[] = TYPED_METHOD "Bind<G,int,&G::read> good;";
static const char typed_method_error[] = TYPED_METHOD "Bind<G,long,&G::read> wrong;";

#define WRAPPER_CASES "template<class,class>struct P{};template<class>struct F{};" \
    "template<class T>struct F<P<T,int>>{static constexpr int value=42;};" \
    "template<class T>struct F<P<long,T>>{};"
static const char wrapper_ok[] = WRAPPER_CASES "int f(){return F<P<char,int>>::value;}";
static const char wrapper_error[] = WRAPPER_CASES "F<P<long,int>> f;";
#define ZIP_CASES "template<class,class>struct P{};template<class...>struct L{};" \
    "template<class... A>struct X{template<class... B>struct Y{using type=L<P<A,B>...>;};};"
static const char zip_ok[] = ZIP_CASES "int f(){return sizeof(X<int>::Y<long>::type);}";
static const char zip_error[] = ZIP_CASES "X<int>::Y<long,char>::type t;";
static const char weak_ok[] = "extern \"C\" int choose(){return 42;}";
static const char weak_error[] = "#pragma weak choose\nextern \"C\" int choose(){return ;}";

#define OP_CASE "struct A{int n;};template<class T> int operator+(A a,T x){return a.n+x.value;}"
static const char op_ok[] = OP_CASE
    "struct B{int value;};int test(){A a{20};B b{22};return a+b;}";
static const char op_error[] = OP_CASE
    "struct B{int other;};int test(){A a{20};B b{22};return a+b;}";
#undef OP_CASE

#define METHOD_ROW "struct A{int f(){return 42;}};using P=int(A::*)();struct R{P p;};"
static const char row_ok[] = METHOD_ROW
    "struct S{static constexpr R r{&A::f};};int test(){A a;return (a.*S::r.p)();}";
static const char row_error[] = METHOD_ROW
    "struct S{static constexpr R r{&A::f};};constexpr R S::r{nullptr};";
#undef METHOD_ROW

#define RETURN_CASE "template<class T> typename T::value f(T*){return 42;}"
static const char result_ok[] = RETURN_CASE
    "struct A{using value=int;};int test(){A a;return f(&a);}";
static const char result_error[] = RETURN_CASE
    "struct A{};int test(){A a;return f(&a);}";
#undef RETURN_CASE

static const char null_ok[] =
    "using N=decltype(nullptr); int pick(int*){return 1;} int pick(N){return 42;}"
    "int test(){auto n=nullptr; return pick(n);}";
static const char null_error[] =
    "using N=decltype(nullptr); int pick(int*); int pick(N); int test(){return pick(0);}";

static int recovery(TCPPState &plain, TCPPState &enabled, ObjectImage &a, ObjectImage &b,
                    Source valid, Source invalid, int code) {
    if (!tcpp_compile(&plain, valid, &b) || !b.size || plain.error.message) return code;
    for (int i = 0; i < 1000; ++i) {
        if (tcpp_compile(&enabled, invalid, &a) || a.size || !enabled.error.message ||
            !enabled.error.at.line || enabled.stats.functions)
            return code + 1;
        if (!tcpp_compile(&enabled, valid, &a) || enabled.error.message || !enabled.stats.functions ||
            a.size != b.size || memcmp(a.data, b.data, a.size))
            return code + 2;
    }
    return 0;
}

int main() {
    const char good[] = "int main(){return 42;}";
    const char bad[] = "int main(){return 42}";
    TCPPState enabled = {}, plain = {};
    enabled.pass = &stats_pass;
    ObjectImage a = {}, b = {};
    for (int i = 0; i < 100000; ++i) {
        if (!tcpp_compile(&enabled, {good, sizeof(good)-1}, &a) ||
            !tcpp_compile(&plain, {good, sizeof(good)-1}, &b) ||
            !a.size || a.size != b.size || memcmp(a.data, b.data, a.size) ||
            enabled.error.message || enabled.stats.functions != 1 ||
            enabled.stats.text_bytes != 6 || plain.stats.functions != 0)
            return 1;
        if (tcpp_compile(&enabled, {bad, sizeof(bad)-1}, &a) ||
            a.size || !enabled.error.message || enabled.stats.functions)
            return 2;
    }
    puts("100000 iterations, 300000 compilations, independent states OK");
    int status = recovery(plain, enabled, a, b, {supplied, sizeof(supplied)-1}, {missing, sizeof(missing)-1}, 3);
    if (status) return status;
    puts("1000 deferred constructor failure/recovery cycles, identical ELF objects OK");
    status = recovery(plain, enabled, a, b, {active, sizeof(active)-1}, {inactive, sizeof(inactive)-1}, 6);
    if (status) return status;
    puts("1000 inactive union failure/recovery cycles, identical ELF objects OK");
    status = recovery(plain, enabled, a, b, {selected, sizeof(selected)-1}, {unselected, sizeof(unselected)-1}, 9);
    if (status) return status;
    puts("1000 class variant reference failure/recovery cycles, identical ELF objects OK");
    status = recovery(plain, enabled, a, b, {borrowed, sizeof(borrowed)-1}, {wrong_result, sizeof(wrong_result)-1}, 12);
    if (status) return status;
    puts("1000 constexpr closure failure/recovery cycles, identical ELF objects OK");
    status = recovery(plain, enabled, a, b, {enum_ok, sizeof(enum_ok)-1}, {enum_error, sizeof(enum_error)-1}, 15);
    if (status) return status;
    puts("1000 opaque enum failure/recovery cycles, identical ELF objects OK");
    status = recovery(plain, enabled, a, b, {block_ok, sizeof(block_ok)-1}, {block_error, sizeof(block_error)-1}, 18);
    if (status) return status;
    puts("1000 local enum and va_list failure/recovery cycles, identical ELF objects OK");
    status = recovery(plain, enabled, a, b, {indexed, sizeof(indexed)-1}, {past_end, sizeof(past_end)-1}, 21);
    if (status) return status;
    puts("1000 constexpr array failure/recovery cycles, identical ELF objects OK");
    status = recovery(plain, enabled, a, b, {matrix_ok, sizeof(matrix_ok)-1}, {matrix_error, sizeof(matrix_error)-1}, 24);
    if (status) return status;
    puts("1000 constexpr matrix failure/recovery cycles, identical ELF objects OK");
    status = recovery(plain, enabled, a, b, {delegate_ok, sizeof(delegate_ok)-1}, {delegate_error, sizeof(delegate_error)-1}, 27);
    if (status) return status;
    puts("1000 delegation cycle failure/recovery cycles, identical ELF objects OK");
    status = recovery(plain, enabled, a, b, {nested_ok, sizeof(nested_ok)-1}, {nested_error, sizeof(nested_error)-1}, 30);
    if (status) return status;
    puts("1000 nested array failure/recovery cycles, identical ELF objects OK");
    status = recovery(plain, enabled, a, b, {pointers_ok, sizeof(pointers_ok)-1}, {pointers_error, sizeof(pointers_error)-1}, 33);
    if (status) return status;
    puts("1000 pointer relocation failure/recovery cycles, identical ELF objects OK");
    status = recovery(plain, enabled, a, b, {aligned_ok, sizeof(aligned_ok)-1}, {aligned_error, sizeof(aligned_error)-1}, 36);
    if (status) return status;
    puts("1000 frame alignment failure/recovery cycles, identical ELF objects OK");
    status = recovery(plain, enabled, a, b, {placed_ok, sizeof(placed_ok)-1}, {placed_error, sizeof(placed_error)-1}, 39);
    if (status) return status;
    puts("1000 placement allocation failure/recovery cycles, identical ELF objects OK");
    status = recovery(plain, enabled, a, b, {chain_ok, sizeof(chain_ok)-1}, {chain_error, sizeof(chain_error)-1}, 42);
    if (status) return status;
    puts("1000 record pointer failure/recovery cycles, identical ELF objects OK");
    status = recovery(plain, enabled, a, b, {write_ok, sizeof(write_ok)-1}, {write_error, sizeof(write_error)-1}, 45);
    if (status) return status;
    puts("1000 borrowed array write failure/recovery cycles, identical ELF objects OK");
    status = recovery(plain, enabled, a, b, {unicode_ok, sizeof(unicode_ok)-1}, {unicode_error, sizeof(unicode_error)-1}, 48);
    if (status) return status;
    puts("1000 UTF-16 failure/recovery cycles, identical ELF objects OK");
    status = recovery(plain, enabled, a, b, {raw_ok, sizeof(raw_ok)-1}, {raw_error, sizeof(raw_error)-1}, 51);
    if (status) return status;
    puts("1000 raw literal failure/recovery cycles, identical ELF objects OK");
    status = recovery(plain, enabled, a, b, {suffix_ok, sizeof(suffix_ok)-1}, {suffix_error, sizeof(suffix_error)-1}, 54);
    if (status) return status;
    puts("1000 literal suffix failure/recovery cycles, identical ELF objects OK");
    status = recovery(plain, enabled, a, b, {specialized_ok, sizeof(specialized_ok)-1}, {specialized_error, sizeof(specialized_error)-1}, 57);
    if (status) return status;
    puts("1000 function specialization failure/recovery cycles, identical ELF objects OK");
    status = recovery(plain, enabled, a, b, {reference_ok, sizeof(reference_ok)-1}, {reference_error, sizeof(reference_error)-1}, 60);
    if (status) return status;
    puts("1000 function reference failure/recovery cycles, identical ELF objects OK");
    status = recovery(plain, enabled, a, b, {receiver_ok, sizeof(receiver_ok)-1}, {receiver_error, sizeof(receiver_error)-1}, 63);
    if (status) return status;
    puts("1000 receiver relocation failure/recovery cycles, identical ELF objects OK");
    status = recovery(plain, enabled, a, b, {allocation_ok, sizeof(allocation_ok)-1}, {allocation_error, sizeof(allocation_error)-1}, 66);
    if (status) return status;
    puts("1000 array allocation failure/recovery cycles, identical ELF objects OK");
    status = recovery(plain, enabled, a, b, {null_ok, sizeof(null_ok)-1}, {null_error, sizeof(null_error)-1}, 69);
    if (status) return status;
    puts("1000 nullptr overload failure/recovery cycles, identical ELF objects OK");
    status = recovery(plain, enabled, a, b, {method_ok, sizeof(method_ok)-1}, {method_error, sizeof(method_error)-1}, 72);
    if (status) return status;
    puts("1000 member function pointer failure/recovery cycles, identical ELF objects OK");
    status = recovery(plain, enabled, a, b, {multiple_ok, sizeof(multiple_ok)-1}, {multiple_error, sizeof(multiple_error)-1}, 75);
    if (status) return status;
    puts("1000 secondary dispatch and RTTI failure/recovery cycles, identical ELF objects OK");
    status = recovery(plain, enabled, a, b, {shared_ok, sizeof(shared_ok)-1}, {shared_error, sizeof(shared_error)-1}, 78);
    if (status) return status;
    puts("1000 virtual base construction failure/recovery cycles, identical ELF objects OK");
    status = recovery(plain, enabled, a, b, {destroy_ok, sizeof(destroy_ok)-1}, {destroy_error, sizeof(destroy_error)-1}, 81);
    if (status) return status;
    puts("1000 explicit destructor failure/recovery cycles, identical ELF objects OK");
    status = recovery(plain, enabled, a, b, {exception_ok, sizeof(exception_ok)-1}, {exception_error, sizeof(exception_error)-1}, 84);
    if (status) return status;
    puts("1000 exception handler failure/recovery cycles, identical ELF objects OK");
    status = recovery(plain, enabled, a, b, {thrown_ok, sizeof(thrown_ok)-1}, {thrown_error, sizeof(thrown_error)-1}, 87);
    if (status) return status;
    puts("1000 exception object failure/recovery cycles, identical ELF objects OK");
    status = recovery(plain, enabled, a, b, {rtti_throw_ok, sizeof(rtti_throw_ok)-1},
                      {rtti_throw_error, sizeof(rtti_throw_error)-1}, 90);
    if (status) return status;
    puts("1000 RTTI exception failure/recovery cycles, identical ELF objects OK");
    status = recovery(plain, enabled, a, b, {new_throw_ok, sizeof(new_throw_ok)-1},
                      {new_throw_error, sizeof(new_throw_error)-1}, 93);
    if (status) return status;
    puts("1000 array construction failure/recovery cycles, identical ELF objects OK");
    status = recovery(plain, enabled, a, b, {result_ok, sizeof(result_ok)-1},
                      {result_error, sizeof(result_error)-1}, 96);
    if (status) return status;
    puts("1000 dependent return failure/recovery cycles, identical ELF objects OK");
    status = recovery(plain, enabled, a, b, {row_ok, sizeof(row_ok)-1},
                      {row_error, sizeof(row_error)-1}, 99);
    if (status) return status;
    puts("1000 constexpr member table failure/recovery cycles, identical ELF objects OK");
    status = recovery(plain, enabled, a, b, {op_ok, sizeof(op_ok)-1},
                      {op_error, sizeof(op_error)-1}, 102);
    if (status) return status;
    puts("1000 operator template failure/recovery cycles, identical ELF objects OK");
    status = recovery(plain, enabled, a, b, {conversion_ok, sizeof(conversion_ok)-1},
                      {conversion_error, sizeof(conversion_error)-1}, 105);
    if (status) return status;
    puts("1000 user conversion failure/recovery cycles, identical ELF objects OK");
    status = recovery(plain, enabled, a, b, {ref_cast_ok, sizeof(ref_cast_ok)-1},
                      {ref_cast_error, sizeof(ref_cast_error)-1}, 108);
    if (status) return status;
    puts("1000 reference conversion failure/recovery cycles, identical ELF objects OK");
    status = recovery(plain, enabled, a, b, {cast_template_ok, sizeof(cast_template_ok)-1},
                      {cast_template_error, sizeof(cast_template_error)-1}, 111);
    if (status) return status;
    puts("1000 conversion template failure/recovery cycles, identical ELF objects OK");
    status = recovery(plain, enabled, a, b, {qualified_ok, sizeof(qualified_ok)-1},
                      {qualified_error, sizeof(qualified_error)-1}, 114);
    if (status) return status;
    puts("1000 qualified conversion failure/recovery cycles, identical ELF objects OK");
    status = recovery(plain, enabled, a, b, {address_ok, sizeof(address_ok)-1},
                      {address_error, sizeof(address_error)-1}, 117);
    if (status) return status;
    puts("1000 overloaded address failure/recovery cycles, identical ELF objects OK");
    status = recovery(plain, enabled, a, b, {move_return_ok, sizeof(move_return_ok)-1},
                      {move_return_error, sizeof(move_return_error)-1}, 120);
    if (status) return status;
    puts("1000 implicit move failure/recovery cycles, identical ELF objects OK");
    status = recovery(plain, enabled, a, b, {method_pack_ok, sizeof(method_pack_ok)-1},
                      {method_pack_error, sizeof(method_pack_error)-1}, 123);
    if (status) return status;
    puts("1000 member pointer pack failure/recovery cycles, identical ELF objects OK");
    status = recovery(plain, enabled, a, b, {cv_ok, sizeof(cv_ok)-1},
                      {cv_error, sizeof(cv_error)-1}, 126);
    if (status) return status;
    puts("1000 volatile qualifier failure/recovery cycles, identical ELF objects OK");
    status = recovery(plain, enabled, a, b, {callback_ok, sizeof(callback_ok)-1},
                      {callback_error, sizeof(callback_error)-1}, 129);
    if (status) return status;
    puts("1000 template callback failure/recovery cycles, identical ELF objects OK");
    status = recovery(plain, enabled, a, b, {replacement_ok, sizeof(replacement_ok)-1},
                      {replacement_error, sizeof(replacement_error)-1}, 132);
    if (status) return status;
    puts("1000 replacement allocation failure/recovery cycles, identical ELF objects OK");
    status = recovery(plain, enabled, a, b, {array_pack_ok, sizeof(array_pack_ok)-1},
                      {array_pack_error, sizeof(array_pack_error)-1}, 135);
    if (status) return status;
    puts("1000 array pack failure/recovery cycles, identical ELF objects OK");
    status = recovery(plain, enabled, a, b, {using_op_ok, sizeof(using_op_ok)-1},
                      {using_op_error, sizeof(using_op_error)-1}, 138);
    if (status) return status;
    puts("1000 using operator failure/recovery cycles, identical ELF objects OK");
    status = recovery(plain, enabled, a, b, {deduction_ok, sizeof(deduction_ok)-1},
                      {deduction_error, sizeof(deduction_error)-1}, 141);
    if (status) return status;
    puts("1000 template identity failure/recovery cycles, identical ELF objects OK");
    status = recovery(plain, enabled, a, b, {forward_ok, sizeof(forward_ok)-1},
                      {forward_error, sizeof(forward_error)-1}, 144);
    if (status) return status;
    puts("1000 forward declaration failure/recovery cycles, identical ELF objects OK");
    status = recovery(plain, enabled, a, b, {query_ok, sizeof(query_ok)-1},
                      {query_error, sizeof(query_error)-1}, 147);
    if (status) return status;
    puts("1000 incomplete decltype failure/recovery cycles, identical ELF objects OK");
    status = recovery(plain, enabled, a, b, {weak_ok, sizeof(weak_ok)-1},
                      {weak_error, sizeof(weak_error)-1}, 150);
    if (status) return status;
    puts("1000 weak pragma failure/recovery cycles, identical ELF objects OK");
    status = recovery(plain, enabled, a, b, {wrapper_ok, sizeof(wrapper_ok)-1},
                      {wrapper_error, sizeof(wrapper_error)-1}, 153);
    if (status) return status;
    puts("1000 nested specialization failure/recovery cycles, identical ELF objects OK");
    status = recovery(plain, enabled, a, b, {zip_ok, sizeof(zip_ok)-1},
                      {zip_error, sizeof(zip_error)-1}, 156);
    if (status) return status;
    puts("1000 paired expansion failure/recovery cycles, identical ELF objects OK");
    status = recovery(plain, enabled, a, b, {dependent_ok, sizeof(dependent_ok)-1},
                      {dependent_error, sizeof(dependent_error)-1}, 159);
    if (status) return status;
    puts("1000 dependent parameter failure/recovery cycles, identical ELF objects OK");
    status = recovery(plain, enabled, a, b, {expression_ok, sizeof(expression_ok)-1},
                      {expression_error, sizeof(expression_error)-1}, 162);
    if (status) return status;
    puts("1000 template expression failure/recovery cycles, identical ELF objects OK");
    status = recovery(plain, enabled, a, b, {captured_ok, sizeof(captured_ok)-1},
                      {captured_error, sizeof(captured_error)-1}, 165);
    if (status) return status;
    puts("1000 captured pack failure/recovery cycles, identical ELF objects OK");
    status = recovery(plain, enabled, a, b, {fold_ok, sizeof(fold_ok)-1},
                      {fold_error, sizeof(fold_error)-1}, 168);
    if (status) return status;
    puts("1000 fold substitution failure/recovery cycles, identical ELF objects OK");
    status = recovery(plain, enabled, a, b, {mixed_pack_ok, sizeof(mixed_pack_ok)-1},
                      {mixed_pack_error, sizeof(mixed_pack_error)-1}, 171);
    if (status) return status;
    puts("1000 mixed pack failure/recovery cycles, identical ELF objects OK");
    status = recovery(plain, enabled, a, b, {repeated_pack_ok, sizeof(repeated_pack_ok)-1},
                      {repeated_pack_error, sizeof(repeated_pack_error)-1}, 174);
    if (status) return status;
    puts("1000 repeated pack failure/recovery cycles, identical ELF objects OK");
    status = recovery(plain, enabled, a, b, {method_value_ok, sizeof(method_value_ok)-1},
                      {method_value_error, sizeof(method_value_error)-1}, 177);
    if (status) return status;
    puts("1000 member pointer owner failure/recovery cycles, identical ELF objects OK");
    status = recovery(plain, enabled, a, b, {typed_method_ok, sizeof(typed_method_ok)-1},
                      {typed_method_error, sizeof(typed_method_error)-1}, 180);
    if (status) return status;
    puts("1000 member pointer result failure/recovery cycles, identical ELF objects OK");
    status = recovery(plain, enabled, a, b, {lazy_method_ok, sizeof(lazy_method_ok)-1},
                      {lazy_method_error, sizeof(lazy_method_error)-1}, 183);
    if (status) return status;
    puts("1000 delayed method failure/recovery cycles, identical ELF objects OK");
    status = recovery(plain, enabled, a, b, {direct_variable_ok, sizeof(direct_variable_ok)-1},
                      {direct_variable_error, sizeof(direct_variable_error)-1}, 186);
    if (status) return status;
    puts("1000 direct variable failure/recovery cycles, identical ELF objects OK");
    status = recovery(plain, enabled, a, b, {scope_ok, sizeof(scope_ok)-1},
                      {scope_error, sizeof(scope_error)-1}, 189);
    if (status) return status;
    puts("1000 lambda class scope failure/recovery cycles, identical ELF objects OK");
    status = recovery(plain, enabled, a, b, {mutable_receiver_ok, sizeof(mutable_receiver_ok)-1},
                      {mutable_receiver_error, sizeof(mutable_receiver_error)-1}, 192);
    if (status) return status;
    puts("1000 constexpr receiver failure/recovery cycles, identical ELF objects OK");
    status = recovery(plain, enabled, a, b, {poly_constant_ok, sizeof(poly_constant_ok)-1},
                      {poly_constant_error, sizeof(poly_constant_error)-1}, 195);
    if (status) return status;
    puts("1000 constant dispatch failure/recovery cycles, identical ELF objects OK");
    status = recovery(plain, enabled, a, b, {nested_method_ok, sizeof(nested_method_ok)-1},
                      {nested_method_error, sizeof(nested_method_error)-1}, 198);
    if (status) return status;
    puts("1000 nested template definition failure/recovery cycles, identical ELF objects OK");
    status = recovery(plain, enabled, a, b, {friend_family_ok, sizeof(friend_family_ok)-1},
                      {friend_family_error, sizeof(friend_family_error)-1}, 201);
    if (status) return status;
    puts("1000 friend template failure/recovery cycles, identical ELF objects OK");
    status = recovery(plain, enabled, a, b, {model_call_ok, sizeof(model_call_ok)-1},
                      {model_call_error, sizeof(model_call_error)-1}, 204);
    if (status) return status;
    puts("1000 template model deduction failure/recovery cycles, identical ELF objects OK");
    status = recovery(plain, enabled, a, b, {model_alias_ok, sizeof(model_alias_ok)-1},
                      {model_alias_error, sizeof(model_alias_error)-1}, 207);
    if (status) return status;
    puts("1000 template model alias failure/recovery cycles, identical ELF objects OK");
    status = recovery(plain, enabled, a, b, {extra_types_ok, sizeof(extra_types_ok)-1},
                      {extra_types_error, sizeof(extra_types_error)-1}, 210);
    if (status) return status;
    puts("1000 extended function type failure/recovery cycles, identical ELF objects OK");
    status = recovery(plain, enabled, a, b, {force_member_ok, sizeof(force_member_ok)-1},
                      {force_member_error, sizeof(force_member_error)-1}, 213);
    if (status) return status;
    puts("1000 explicit member body failure/recovery cycles, identical ELF objects OK");
    status = recovery(plain, enabled, a, b, {class_extern_ok, sizeof(class_extern_ok)-1},
                      {class_extern_error, sizeof(class_extern_error)-1}, 216);
    if (status) return status;
    puts("1000 class instantiation failure/recovery cycles, identical ELF objects OK");
    status = recovery(plain, enabled, a, b, {special_extern_ok, sizeof(special_extern_ok)-1},
                      {special_extern_error, sizeof(special_extern_error)-1}, 219);
    if (status) return status;
    puts("1000 special member instantiation failure/recovery cycles, identical ELF objects OK");
    status = recovery(plain, enabled, a, b, {outside_ctor_ok, sizeof(outside_ctor_ok)-1},
                      {outside_ctor_error, sizeof(outside_ctor_error)-1}, 222);
    if (status) return status;
    puts("1000 out-of-class construction failure/recovery cycles, identical ELF objects OK");
    status = recovery(plain, enabled, a, b, {outside_result_ok, sizeof(outside_result_ok)-1},
                      {outside_result_error, sizeof(outside_result_error)-1}, 225);
    if (status) return status;
    puts("1000 out-of-class return deduction failure/recovery cycles, identical ELF objects OK");
    status = recovery(plain, enabled, a, b, {deduced_address_ok, sizeof(deduced_address_ok)-1},
                      {deduced_address_error, sizeof(deduced_address_error)-1}, 228);
    if (status) return status;
    puts("1000 overload result failure/recovery cycles, identical ELF objects OK");
    status = recovery(plain, enabled, a, b, {callback_field_ok, sizeof(callback_field_ok)-1},
                      {callback_field_error, sizeof(callback_field_error)-1}, 231);
    if (status) return status;
    puts("1000 callback field failure/recovery cycles, identical ELF objects OK");
    status = recovery(plain, enabled, a, b, {callback_select_ok, sizeof(callback_select_ok)-1},
                      {callback_select_error, sizeof(callback_select_error)-1}, 234);
    if (status) return status;
    puts("1000 callback select failure/recovery cycles, identical ELF objects OK");
    status = recovery(plain, enabled, a, b, {singleton_ok, sizeof(singleton_ok)-1},
                      {singleton_error, sizeof(singleton_error)-1}, 237);
    if (status) return status;
    puts("1000 singleton failure/recovery cycles, identical ELF objects OK");
    status = recovery(plain, enabled, a, b, {value_prefix_ok, sizeof(value_prefix_ok)-1},
                      {value_prefix_error, sizeof(value_prefix_error)-1}, 240);
    if (status) return status;
    puts("1000 value prefix failure/recovery cycles, identical ELF objects OK");
    status = recovery(plain, enabled, a, b, {value_pattern_ok, sizeof(value_pattern_ok)-1},
                      {value_pattern_error, sizeof(value_pattern_error)-1}, 243);
    if (status) return status;
    puts("1000 value pattern failure/recovery cycles, identical ELF objects OK");
    status = recovery(plain, enabled, a, b, {value_function_ok, sizeof(value_function_ok)-1},
                      {value_function_error, sizeof(value_function_error)-1}, 246);
    if (status) return status;
    puts("1000 value function failure/recovery cycles, identical ELF objects OK");
    status = recovery(plain, enabled, a, b, {import_call_ok, sizeof(import_call_ok)-1},
                      {import_call_error, sizeof(import_call_error)-1}, 249);
    if (status) return status;
    puts("1000 imported call failure/recovery cycles, identical ELF objects OK");
    status = recovery(plain, enabled, a, b, {import_pointer_ok, sizeof(import_pointer_ok)-1},
                      {import_pointer_error, sizeof(import_pointer_error)-1}, 252);
    if (status) return status;
    puts("1000 imported address failure/recovery cycles, identical ELF objects OK");
    // Exit codes are only eight bits. Log the full case number before
    // returning a fixed failure status for groups beyond that range.
    status = recovery(plain, enabled, a, b, {visit_ok, sizeof(visit_ok)-1},
                      {visit_error, sizeof(visit_error)-1}, 255);
    if (status) { printf("generic visitor failure %d\n", status); return 1; }
    puts("1000 generic visitor failure/recovery cycles, identical ELF objects OK");
    status = recovery(plain, enabled, a, b, {target_ok, sizeof(target_ok)-1},
                      {target_error, sizeof(target_error)-1}, 258);
    if (status) { printf("generic target failure %d\n", status); return 1; }
    puts("1000 generic target failure/recovery cycles, identical ELF objects OK");
    status = recovery(plain, enabled, a, b, {template_call_ok, sizeof(template_call_ok)-1},
                      {template_call_error, sizeof(template_call_error)-1}, 261);
    if (status) { printf("imported template call failure %d\n", status); return 1; }
    puts("1000 imported template call failure/recovery cycles, identical ELF objects OK");
    status = recovery(plain, enabled, a, b, {template_pointer_ok, sizeof(template_pointer_ok)-1},
                      {template_pointer_error, sizeof(template_pointer_error)-1}, 264);
    if (status) { printf("imported template pointer failure %d\n", status); return 1; }
    puts("1000 imported template pointer failure/recovery cycles, identical ELF objects OK");
    status = recovery(plain, enabled, a, b, {inherited_ok, sizeof(inherited_ok)-1},
                      {inherited_error, sizeof(inherited_error)-1}, 267);
    if (status) { printf("inherited constructor failure %d\n", status); return 1; }
    puts("1000 inherited constructor failure/recovery cycles, identical ELF objects OK");
    status = recovery(plain, enabled, a, b, {inherited_model_ok, sizeof(inherited_model_ok)-1},
                      {inherited_model_error, sizeof(inherited_model_error)-1}, 270);
    if (status) { printf("inherited constructor template failure %d\n", status); return 1; }
    puts("1000 inherited constructor template failure/recovery cycles, identical ELF objects OK");
    status = recovery(plain, enabled, a, b, {diamond_ok, sizeof(diamond_ok)-1},
                      {diamond_error, sizeof(diamond_error)-1}, 273);
    if (status) { printf("diamond constructor failure %d\n", status); return 1; }
    puts("1000 diamond constructor failure/recovery cycles, identical ELF objects OK");
    status = recovery(plain, enabled, a, b, {diamond_model_ok, sizeof(diamond_model_ok)-1},
                      {diamond_model_error, sizeof(diamond_model_error)-1}, 276);
    if (status) { printf("diamond template failure %d\n", status); return 1; }
    puts("1000 diamond template failure/recovery cycles, identical ELF objects OK");
    status = recovery(plain, enabled, a, b, {query_base_ok, sizeof(query_base_ok)-1},
                      {query_base_error, sizeof(query_base_error)-1}, 279);
    if (status) { printf("decltype base failure %d\n", status); return 1; }
    puts("1000 decltype base failure/recovery cycles, identical ELF objects OK");
    status = recovery(plain, enabled, a, b, {query_field_ok, sizeof(query_field_ok)-1},
                      {query_field_error, sizeof(query_field_error)-1}, 282);
    if (status) { printf("decltype member pointer failure %d\n", status); return 1; }
    puts("1000 decltype member pointer failure/recovery cycles, identical ELF objects OK");
    status = recovery(plain, enabled, a, b, {trailing_ok, sizeof(trailing_ok)-1},
                      {trailing_error, sizeof(trailing_error)-1}, 285);
    if (status) { printf("trailing result failure %d\n", status); return 1; }
    puts("1000 trailing result failure/recovery cycles, identical ELF objects OK");
    status = recovery(plain, enabled, a, b, {global_value_ok, sizeof(global_value_ok)-1},
                      {global_value_error, sizeof(global_value_error)-1}, 288);
    if (status) { printf("global prvalue failure %d\n", status); return 1; }
    puts("1000 global prvalue failure/recovery cycles, identical ELF objects OK");
    const char prefix_ok[] =
        "template<class R,class...A>int size(R(*)(int,A...)){return sizeof...(A);}"
        "int f(int,long); int run(){return size(f);}";
    const char prefix_error[] =
        "template<class R,class...A>int size(R(*)(int,A...)){return sizeof...(A);}"
        "int f(long,int); int run(){return size(f);}";
    status = recovery(plain, enabled, a, b, {prefix_ok, sizeof(prefix_ok)-1},
                      {prefix_error, sizeof(prefix_error)-1}, 291);
    if (status) { printf("callback prefix failure %d\n", status); return 1; }
    puts("1000 callback prefix failure/recovery cycles, identical ELF objects OK");
    const char split_ok[] =
        "template<class>struct S;template<class R,class H,class...A>struct S<R(H,A...)>{using T=H;};"
        "S<int(long,int)>::T f(){return 42;}";
    const char split_error[] =
        "template<class>struct S;template<class R,class H,class...A>struct S<R(H,A...)>{using T=H;};"
        "S<int()>::T f(){return 42;}";
    status = recovery(plain, enabled, a, b, {split_ok, sizeof(split_ok)-1},
                      {split_error, sizeof(split_error)-1}, 294);
    if (status) { printf("function signature prefix failure %d\n", status); return 1; }
    puts("1000 function signature prefix failure/recovery cycles, identical ELF objects OK");
    const char sized_ok[] =
        "void f(void *p){::operator delete(p,42UL);}";
    const char sized_error[] =
        "void *operator new(unsigned long,unsigned long);struct X{X();};"
        "void f(void *p){::operator delete(p,42UL);new(42) X;}";
    status = recovery(plain, enabled, a, b, {sized_ok, sizeof(sized_ok)-1},
                      {sized_error, sizeof(sized_error)-1}, 297);
    if (status) { printf("implicit sized release failure %d\n", status); return 1; }
    puts("1000 implicit sized release failure/recovery cycles, identical ELF objects OK");
    const char aligned_ok[] =
        "struct alignas(64) S{int n;};int f(S last,...){__builtin_va_list a;"
        "__builtin_va_start(a,last);S s=__builtin_va_arg(a,S);__builtin_va_end(a);return s.n;}";
    const char aligned_error[] =
        "struct alignas(64) S{int n;};int f(S first,S last,...){__builtin_va_list a;"
        "__builtin_va_start(a,first);return 0;}";
    status = recovery(plain, enabled, a, b, {aligned_ok, sizeof(aligned_ok)-1},
                      {aligned_error, sizeof(aligned_error)-1}, 300);
    if (status) { printf("aligned varargs failure %d\n", status); return 1; }
    puts("1000 aligned varargs failure/recovery cycles, identical ELF objects OK");
    const char dtor_ok[] =
        "struct A{~A() noexcept(false);};"
        "struct B{A a;~B() try {}catch(...){return;}};void f(){B b;}";
    const char dtor_error[] =
        "struct A{~A() noexcept(false);};"
        "struct B{A a;~B() try {}catch(...){return;}catch(int){}};void f(){B b;}";
    status = recovery(plain, enabled, a, b, {dtor_ok, sizeof(dtor_ok)-1},
                      {dtor_error, sizeof(dtor_error)-1}, 303);
    if (status) { printf("destructor handler failure %d\n", status); return 1; }
    puts("1000 destructor handler failure/recovery cycles, identical ELF objects OK");
    const char spec_ok[] =
        "struct P{~P() noexcept(false);};struct X{~X();P p;};X::~X(){}"
        "void f(){X x;static_assert(!noexcept(x.~X()));}";
    const char spec_error[] =
        "struct P{~P() noexcept(false);};struct X{~X();P p;};X::~X() noexcept{}";
    status = recovery(plain, enabled, a, b, {spec_ok, sizeof(spec_ok)-1},
                      {spec_error, sizeof(spec_error)-1}, 306);
    if (status) { printf("destructor exception specification failure %d\n", status); return 1; }
    puts("1000 destructor exception specification failure/recovery cycles, identical ELF objects OK");
    const char override_ok[] =
        "struct P{~P() noexcept(false);};struct B{virtual ~B() noexcept{}};"
        "struct D:B{~D() noexcept{} P p;};void f(){D d;}";
    const char override_error[] =
        "struct P{~P() noexcept(false);};struct B{virtual ~B() noexcept{}};"
        "struct D:B{~D(){} P p;};void f(){D d;}";
    status = recovery(plain, enabled, a, b, {override_ok, sizeof(override_ok)-1},
                      {override_error, sizeof(override_error)-1}, 309);
    if (status) { printf("destructor override failure %d\n", status); return 1; }
    puts("1000 destructor override failure/recovery cycles, identical ELF objects OK");
    const char ctor_spec_ok[] =
        "struct M{M() noexcept;};struct X{X()=default;M m;};"
        "static_assert(noexcept(X()));void f(){X x;}";
    const char ctor_spec_error[] =
        "struct M{M();};struct X{X()=default;M m;};static_assert(noexcept(X()));";
    status = recovery(plain, enabled, a, b, {ctor_spec_ok, sizeof(ctor_spec_ok)-1},
                      {ctor_spec_error, sizeof(ctor_spec_error)-1}, 312);
    if (status) { printf("constructor specification failure %d\n", status); return 1; }
    puts("1000 constructor specification failure/recovery cycles, identical ELF objects OK");
    const char array_prefix_ok[] =
        "struct M{M();~M();};void f(){try{M a[4];}catch(...){}}";
    const char array_prefix_error[] =
        "struct M{M();~M();};void f(){try{M a[4];}catch(...){}}void g(){M b[2];bad();}";
    status = recovery(plain, enabled, a, b, {array_prefix_ok, sizeof(array_prefix_ok)-1},
                      {array_prefix_error, sizeof(array_prefix_error)-1}, 315);
    if (status) { printf("array prefix cleanup failure %d\n", status); return 1; }
    puts("1000 array prefix cleanup failure/recovery cycles, identical ELF objects OK");
    const char static_exit_ok[] =
        "struct T{T();~T();};T g;T& f(){static T t;return t;}";
    const char static_exit_error[] =
        "struct T{T();~T();};T g;T& f(){static T t;return t;}void h(){bad();}";
    status = recovery(plain, enabled, a, b, {static_exit_ok, sizeof(static_exit_ok)-1},
                      {static_exit_error, sizeof(static_exit_error)-1}, 318);
    if (status) { printf("static exit failure %d\n", status); return 1; }
    puts("1000 static exit failure/recovery cycles, identical ELF objects OK");
    const char static_array_ok[] =
        "struct T{T(int);~T();};void f(){static T a[2]={{1},{2}};}";
    const char static_array_error[] =
        "struct T{T(int);~T();};void f(){static T a[2]={{1},{2}};static T b[2]={{1}};}";
    status = recovery(plain, enabled, a, b, {static_array_ok, sizeof(static_array_ok)-1},
                      {static_array_error, sizeof(static_array_error)-1}, 321);
    if (status) { printf("static array failure %d\n", status); return 1; }
    puts("1000 static array failure/recovery cycles, identical ELF objects OK");
    const char static_function_ok[] =
        "template<class T>static int f(T);int g(){return f(1);}"
        "template<class U>int f(U n){static int x=n;return ++x;}";
    const char static_function_error[] =
        "template<class T>static int f(T);int g(){return f(1);}";
    status = recovery(plain, enabled, a, b, {static_function_ok, sizeof(static_function_ok)-1},
                      {static_function_error, sizeof(static_function_error)-1}, 324);
    if (status) { printf("static function template failure %d\n", status); return 1; }
    puts("1000 static function template failure/recovery cycles, identical ELF objects OK");
    const char open_array_ok[] =
        "template<class>struct A;template<class T>struct A<T[]>{T value;};A<int[]> a;int f(){return a.value;}";
    const char open_array_error[] =
        "template<class>struct A;template<class T>struct A<T[]>{T value;};A<int[3]> a;int f(){return a.value;}";
    status = recovery(plain, enabled, a, b, {open_array_ok, sizeof(open_array_ok)-1},
                      {open_array_error, sizeof(open_array_error)-1}, 327);
    if (status) { printf("unknown-bound specialization failure %d\n", status); return 1; }
    puts("1000 unknown-bound specialization failure/recovery cycles, identical ELF objects OK");
    const char scalar_pack_ok[] =
        "template<class... A>int f(A...a){return int(a...);}int g(){return f()+f(42);}";
    const char scalar_pack_error[] =
        "template<class... A>int f(A...a){return int(a...);}int g(){return f(1,2);}";
    status = recovery(plain, enabled, a, b, {scalar_pack_ok, sizeof(scalar_pack_ok)-1},
                      {scalar_pack_error, sizeof(scalar_pack_error)-1}, 330);
    if (status) { printf("scalar expansion failure %d\n", status); return 1; }
    puts("1000 scalar expansion failure/recovery cycles, identical ELF objects OK");
#define RECORD_LIST "namespace std{template<class T>struct initializer_list{const T*p;unsigned long n;};}" \
    "struct S{S(int);S(const S&)=delete;~S();};using L=std::initializer_list<S>;"
    const char list_temp_ok[] = RECORD_LIST "int use(L,L);int f(){return use({1,2},{3,4});}";
    const char list_temp_error[] = RECORD_LIST "int use(L,L);int f(){S s(1);return use({1,2},{3,s});}";
    status = recovery(plain, enabled, a, b, {list_temp_ok, sizeof(list_temp_ok)-1},
                      {list_temp_error, sizeof(list_temp_error)-1}, 333);
    if (status) { printf("temporary list failure %d\n", status); return 1; }
    puts("1000 temporary list failure/recovery cycles, identical ELF objects OK");
    const char list_local_ok[] = RECORD_LIST "int f(){const L &a={1,2};return a.n;}";
    const char list_local_error[] = RECORD_LIST "int f(){const L &a={1,2};return missing(a);}";
    status = recovery(plain, enabled, a, b, {list_local_ok, sizeof(list_local_ok)-1},
                      {list_local_error, sizeof(list_local_error)-1}, 336);
    if (status) { printf("local list failure %d\n", status); return 1; }
    puts("1000 local list failure/recovery cycles, identical ELF objects OK");
#undef RECORD_LIST
    const char byte_end_ok[] =
        "int f(bool b,unsigned char c){return b?c:-1;}static_assert((false?(unsigned char)0:-1)==-1);";
    const char byte_end_error[] =
        "int f(bool b,unsigned char c){return b?c:-1;}static_assert((false?(unsigned char)0:-1)==255);";
    status = recovery(plain, enabled, a, b, {byte_end_ok, sizeof(byte_end_ok)-1},
                      {byte_end_error, sizeof(byte_end_error)-1}, 339);
    if (status) { printf("conditional promotion failure %d\n", status); return 1; }
    puts("1000 conditional promotion failure/recovery cycles, identical ELF objects OK");
    const char braced_record_ok[] =
        "struct A{int n;~A();};int pick(const A&);int pick(A&&);"
        "int test(){return pick({42});}";
    const char braced_record_error[] =
        "struct A{int n;~A();};int pick(const A&);int pick(A&&)=delete;"
        "int test(){return pick({42});}";
    status = recovery(plain, enabled, a, b, {braced_record_ok, sizeof(braced_record_ok)-1},
                      {braced_record_error, sizeof(braced_record_error)-1}, 342);
    if (status) { printf("braced record overload failure %d\n", status); return 1; }
    puts("1000 braced record overload failure/recovery cycles, identical ELF objects OK");
    const char braced_scalar_ok[] =
        "int pick(short);int pick(int);int test(short n){return pick({n})+pick({42});}";
    const char braced_scalar_error[] =
        "int pick(short);int pick(int);int test(short n){return pick({n})+pick({});}";
    status = recovery(plain, enabled, a, b, {braced_scalar_ok, sizeof(braced_scalar_ok)-1},
                      {braced_scalar_error, sizeof(braced_scalar_error)-1}, 345);
    if (status) { printf("braced scalar overload failure %d\n", status); return 1; }
    puts("1000 braced scalar overload failure/recovery cycles, identical ELF objects OK");
    const char valid[] = "static_assert(__LINE__==1);\nint main(){return __LINE__;}";
    const char mapped[] = "#line 38 \"sensor.schema\"\n#define VALUE 42\nint f(){return VALUE\n  }\n";
    const char directive[] = "#line 25 \"table.schema\"\n#line 2147483648\n";
    if (!tcpp_compile(&plain, {valid, sizeof(valid)-1}, &b) || !b.size) return 1;
    for (int category = 0; category < 2; ++category) {
        const char *source = category ? directive : mapped;
        for (int i = 0; i < 1000; ++i) {
            if (tcpp_compile(&enabled, {source, strlen(source)}, &a) || a.size ||
                enabled.stats.functions || !enabled.error.message ||
                strcmp(enabled.error_file, category ? "table.schema" : "sensor.schema") ||
                enabled.error.at.line != (category ? 25u : 40u) ||
                (!category && enabled.error.at.column != 3)) {
                printf("wrong source position %s:%zu:%zu\n", enabled.error_file,
                       enabled.error.at.line, enabled.error.at.column);
                return 1;
            }
            if (!tcpp_compile(&enabled, {valid, sizeof(valid)-1}, &a) ||
                enabled.error_file[0] || enabled.error.message || !enabled.stats.functions ||
                a.size != b.size || memcmp(a.data, b.data, a.size)) return 1;
        }
        printf("1000 %s failure/recovery cycles, identical ELF objects OK\n",
               category ? "line directive" : "source mapping");
    }
    return 0;
}
