#include "weight.h"
int main() {
    if (add_sample(10, 9L) != 20) return 1;
    if (weight<1, int, long>(10, 11L) != 42) return 2;
    if (weight<2>(10, 9L) != 21 || weight<1>(10L, 9) != 20) return 3;
    return add_sample(1, 1L) != 45;
}
