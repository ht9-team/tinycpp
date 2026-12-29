#include "function-types.h"
int apply(Unary *fn, int n) { return fn(n); }
int apply(Safe *fn, int n) { return fn(n) + 1; }
int twice(Unary *a, Unary *b, int n) { return b(a(n)); }
int adjust(Adjust *fn, int &n) { int m = 20; return fn(n, m); }
double mix(Mix fn, double x) { return fn(4, x); }
int vararg(Variadic *fn) { return fn(42, 7, 8); }
