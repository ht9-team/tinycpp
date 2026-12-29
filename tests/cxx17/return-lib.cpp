#include "return-record.h"
Small letters() { return {'A', 'B', 'C'}; }
Pair split(int x) { return {x, 42 - x}; }
Triple triple(int x) {
    Triple local = {x - 1, x, x + 1};
    return local;
}
Wide reverse_words(Wide x) { return Wide{x.b, x.a}; }
Large combine(int a, int b, int c, int d, int e, int f, int g) {
    return {a + b, c + d, e + f + g};
}
Large relay(Large x, int n) {
    if (!n) return x;
    ++x.c;
    return relay(x, n - 1);
}
Large Large::shifted(int delta) const {
    return {a + delta, b + delta, c + delta};
}
Large from_method(const Large &x) { return x.shifted(1); }
