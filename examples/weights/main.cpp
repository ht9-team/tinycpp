#include "weight.h"
int main() {
    if (add_sample(10, 9L) != 20) return 1;
    if (weight<1, int, long>(10, 11L) != 42) return 2;
    if (weight<2>(10, 9L) != 21 || weight<1>(10L, 9) != 20) return 3;
    if (add_weighted(3, 5L) != 21) return 4;
    if (weighted<2, 3>(Factors<2, 3>{}, 3, 5L) != 42) return 5;
    if (weighted(Factors<3, 2>{}, 3, 5L) != 19) return 6;
    if (weighted(Factors<2, 3>{}, 3L, 5) != 21) return 7;
    return add_sample(1, 1L) != 45;
}
