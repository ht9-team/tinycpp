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

int nested_va(int tag, ...) {
    va_list ap;
    va_start(ap, tag);
    // The first memory argument leaves both register banks available.
    VaEntry entry = va_arg(ap, VaEntry);
    int key = va_arg(ap, int);
    double value = va_arg(ap, double);
    va_end(ap);
    return entry.index == tag && entry.pair.key == key && entry.pair.value == value ? tag : -1;
}

static bool page_matches(const VaPage &page) {
    return reinterpret_cast<unsigned long>(&page) % 4096 == 0 &&
           page.first == 71 && page.middle == 72;
}

static int aligned_tail(va_list ap) {
    // The named stack argument ends at offset 8. Each scalar below
    // forces a new padding gap before the next memory argument.
    VaPair pair = va_arg(ap, VaPair);
    if (pair.key != 31 || pair.value != 3.25 || va_arg(ap, double) != 9.25) return 30;
    if (va_arg(ap, VaEdge).value != 41 || va_arg(ap, int) != 42) return 31;
    VaGroup group = va_arg(ap, VaGroup);
    if (group.count != 51 || group.entry.index != 52 || group.entry.pair.key != 53 ||
        group.entry.pair.value != 5.25 || va_arg(ap, long) != 7000000000L) return 32;
    // Bind the va_arg result directly. No named local needs page alignment.
    if (!page_matches(va_arg(ap, VaPage)) || va_arg(ap, int) != 73) return 33;
    VaEntry last = va_arg(ap, VaEntry);
    if (last.index != 81 || last.pair.key != 82 || last.pair.value != 8.5 ||
        va_arg(ap, double) != 10.25) return 34;
    return 0;
}

int aligned_va(int a, int b, int c, int d, int e, int f, int last, ...) {
    if (a + b + c + d + e + f != 21 || last != 7) return 28;
    va_list ap;
    va_start(ap, last);
    for (int i = 1; i <= 8; ++i)
        if (va_arg(ap, double) != i + 0.25) { va_end(ap); return 29; }
    va_list copy;
    va_copy(copy, ap);
    int status = aligned_tail(copy);
    va_end(copy);
    if (!status) status = aligned_tail(ap);
    va_end(ap);
    return status;
}

Large named_registers(IntReal first, Words words, Reals reals, RealInt last, ...) {
    // Hidden result pointer plus four named GP words and four named
    // vector words leave exactly one GP register for the first pair.
    va_list ap;
    va_start(ap, last);
    IntReal next = va_arg(ap, IntReal);
    RealInt spilled = va_arg(ap, RealInt);
    double tail = va_arg(ap, double);
    va_end(ap);
    if (first.n != 11 || first.x != 1.25 || words.a != 21 || words.b != 22 ||
        reals.x != 3.25 || reals.y != 3.5 || last.x != 4.25 || last.n != 41 ||
        next.x != 5.25 || spilled.x != 6.25 || tail != 7.25) return Large{};
    return Large{last.n, next.n, spilled.n};
}

int named_records(Words first, Words second, int tag, Words spilled, VaEntry last, ...) {
    // The named two-word argument cannot fit in the remaining GP
    // register. The aligned entry follows it on the stack at offset 64.
    va_list ap;
    va_start(ap, last);
    IntReal next = va_arg(ap, IntReal);
    Large after = va_arg(ap, Large);
    VaGroup group = va_arg(ap, VaGroup);
    int tail = va_arg(ap, int);
    va_end(ap);
    if (first.a != 11 || first.b != 12 || second.a != 21 || second.b != 22 ||
        tag != 30 || spilled.a != 41 || spilled.b != 42 || last.index != 51 ||
        last.pair.key != 52 || last.pair.value != 5.25 ||
        reinterpret_cast<unsigned long>(&last) % 64) return 36;
    if (next.n != 61 || next.x != 6.25 || after.a != 71 || after.b != 72 || after.c != 73)
        return 37;
    if (group.count != 81 || group.entry.index != 82 || group.entry.pair.key != 83 ||
        group.entry.pair.value != 8.25 || tail != 90) return 38;
    return 0;
}

int named_indirect(VaIndirect last, ...) {
    va_list ap;
    va_start(ap, last);
    Words words = va_arg(ap, Words);
    va_end(ap);
    return last.value == 42 && words.a == 19 && words.b == 23 ? 0 : 39;
}
