#pragma once
template<class R, class... T> struct Signature {
    typedef R type(T...);
    typedef R refs(const T &... args);
    using safe = R(T...) noexcept;
    using varargs = R(T......);
};
typedef int Unary(int);
using Safe = Signature<int, int>::safe;
using Adjust = int(int &, const int &);
using Mix = Signature<double, int, double>::type;
using Variadic = Signature<int, int>::varargs;

int apply(Unary *fn, int n);
int apply(Safe *fn, int n);
int twice(Unary *a, Unary *b, int n);
int adjust(Adjust *fn, int &n);
double mix(Mix fn, double x);
int vararg(Variadic *fn);

int plus_one(int);
int plus_two(int) noexcept;
extern int (*operations[2])(int);
int indirect(int (*)(int), int);
int by_ref(int (&)(int), int);
int by_name(int fn(int), int);
void notify(void (*)(int), int);
Unary *select_step(int index);
