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
