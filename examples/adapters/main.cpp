#include "adapter.h"
int main() {
    Counter c{0};
    int (*apply)(Counter &, int) = &adjust<Counter>;
    if (apply(c, 10) != 10 || adjust(c, 12) != 22) return 1;
    if (available<16, 32>({6}) != 42) return 2;
    return relay(c, 10) != 42;
}
