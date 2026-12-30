#include "methods-cv.h"

int Gauge::mode() & { return 1; }
int Gauge::mode() const & { return 2; }
int Gauge::mode() volatile & { return 3; }
int Gauge::mode() volatile const & { return 4; }
int Gauge::add(int n) volatile & noexcept {
    value += n;
    return value;
}
int Gauge::peek() const volatile { return value; }
int update(volatile Gauge &g, Update p, int n) { return (g.*p)(n); }
int read_pair(const volatile int *a, const volatile int *b) { return *a + *b; }
int route(int &) { return 1; }
int route(const int &) { return 2; }
int route(volatile int &) { return 3; }
int route(const volatile int &) { return 4; }
int increment(volatile int n) { ++n; return n; }
