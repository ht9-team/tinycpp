#include "return-record.h"
auto inferred(long n) { return Large{n, n+1, n+2}; }
auto trailing() -> Pair { return split(12); }
long sum(const Large &x) { return x.a + x.b + x.c; }
Pair original = {1, 2};
struct Reset { ~Reset() { original.a = 42; } };
Pair before_cleanup() {
    Reset guard;
    return original;
}
struct Range {
    int data[3];
    int *begin() { return data; }
    int *end() { return data + 3; }
};
Range values() { return {{10, 11, 21}}; }
int main() {
    Small text = letters();
    if (text.a != 'A' || text.b != 'B' || text.c != 'C') return 1;
    auto [a, b] (split(10));
    if (a != 10 || b != 32 || trailing().b != 30) return 2;
    auto [x, y, z] {triple(14)};
    if (x != 13 || y != 14 || z != 15) return 3;
    Wide words = {0x100000001L, 0x200000002L};
    auto swapped = reverse_words(words);
    if (swapped.a != words.b || swapped.b != words.a) return 4;
    Large big = combine(1, 2, 3, 4, 5, 6, 7);
    if (big.a != 3 || big.b != 7 || big.c != 18) return 5;
    if (relay(big, 3).c != 21 || sum(from_method(big)) != 31) return 6;
    const Large &ref = big.shifted(2);
    if (ref.a != 5 || ref.b != 9 || ref.c != 20) return 7;
    if (sum(inferred(13)) != 42 || before_cleanup().a != 1 || original.a != 42) return 8;
    int total = 0;
    for (int item : values()) total += item;
    return total != 42;
}
