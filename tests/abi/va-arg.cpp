#include <stdarg.h>

enum class Small : short { low = -301, high = 260 };
enum class Byte : unsigned char { large = 251 };

static_assert(sizeof(va_list) == 24 && alignof(va_list) == 8);

int consume(va_list ap) {
    // One GP and one vector register have already been consumed by
    // named arguments. Read past both banks in interleaved order.
    if (va_arg(ap, Small) != Small::low || va_arg(ap, int) != -7) return 1;
    if (va_arg(ap, double) != 1.25 || va_arg(ap, Byte) != Byte::large) return 2;
    if (va_arg(ap, unsigned) != 4000000000u || *va_arg(ap, int *) != 43) return 3;
    if (va_arg(ap, long long) != -5000000000LL) return 4;
    for (int i = 2; i <= 7; ++i)
        if (va_arg(ap, double) != i + .25) return 5;
    va_list saved;
    va_copy(saved, ap);
    int mismatch = va_arg(ap, double) != 8.25 || va_arg(ap, Small) != Small::high ||
                   va_arg(ap, double) != 9.25 || va_arg(ap, unsigned long) != 6000000000UL;
    if (va_arg(saved, double) != 8.25 || va_arg(saved, Small) != Small::high) mismatch = 1;
    va_end(saved);
    return mismatch ? 6 : 0;
}

int named_stack(int a, int b, int c, int d, int e, int f, int last, ...) {
    alignas(256) va_list ap;
    if (reinterpret_cast<unsigned long>(&ap) % 256) return 9;
    va_start(ap, last);
    int value = va_arg(ap, int);
    double real = va_arg(ap, double);
    va_end(ap);
    return a + b + c + d + e + f + last != 28 || value != 81 || real != 3.5;
}

#include "va-records.h"
int null_arguments(int tag, ...) {
    va_list ap;
    va_start(ap, tag);
    // The named tag leaves five GP registers. Ordinary integer zero
    // and a typed pointer must keep their original argument types.
    bool mismatch = va_arg(ap, void *) != nullptr || *va_arg(ap, int *) != 43 ||
                    va_arg(ap, int) != 0 || va_arg(ap, void *) != nullptr ||
                    va_arg(ap, void *) != nullptr || va_arg(ap, void *) != nullptr ||
                    va_arg(ap, void *) != nullptr || va_arg(ap, int) != 42;
    va_end(ap);
    return mismatch ? 27 : 0;
}

int records(int tag, ...) {
    va_list ap;
    va_start(ap, tag);
    if (va_arg(ap, Single).n != 42) return 11;
    IntReal a = va_arg(ap, IntReal);
    RealInt b = va_arg(ap, RealInt);
    Reals c = va_arg(ap, Reals);
    Words d = va_arg(ap, Words);
    if (a.n != 41 || a.x != 1.25 || b.x != 2.5 || b.n != 4000000000L) return 12;
    if (c.x != 3.75 || c.y != -4.25 || d.a != 21 || d.b != 22) return 13;
    // The GP bank is full. Spilling a mixed record must preserve XMM4.
    va_list saved;
    va_copy(saved, ap);
    IntReal e = va_arg(ap, IntReal);
    if (e.n != 15 || e.x != 9.5 || va_arg(ap, double) != 8.25) return 14;
    if (va_arg(saved, IntReal).x != 9.5 || va_arg(saved, double) != 8.25) return 15;
    va_end(saved);
    Large large = va_arg(ap, Large);
    if (large.a != 31 || large.b != 32 || large.c != 33 || va_arg(ap, int) != 34) return 16;
    va_end(ap);
    return 0;
}

int rollback(int tag, ...) {
    va_list ap;
    va_start(ap, tag);
    for (int i = 0; i < 8; ++i)
        if (va_arg(ap, double) != i + 0.5) return 21;
    // A failed SSE allocation must not consume a GP register either.
    RealInt a = va_arg(ap, RealInt);
    if (a.x != 9.5 || a.n != 30) return 22;
    for (int i = 0; i < 4; ++i)
        if (va_arg(ap, int) != i + 10) return 23;
    Words b = va_arg(ap, Words);
    if (b.a != 31 || b.b != 32 || va_arg(ap, int) != 14) return 24;
    if (va_arg(ap, int) != 15) return 25;
    Aligned c = va_arg(ap, Aligned);
    if (c.first != 41 || c.second != 42 || va_arg(ap, int) != 43) return 26;
    va_end(ap);
    return 0;
}
