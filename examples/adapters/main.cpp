#include "adapter.h"
int reading(int channel, long value) { return channel + value; }
int main() {
    if (on_channel(reading, 40L) != 42) return 5;
    Counter c{0};
    if (adjusted_capacity(6) != 42) return 4;
    int (*apply)(Counter &, int) = &adjust<Counter>;
    if (apply(c, 10) != 10 || adjust(c, 11) != 21) return 1;
    if (available<16, 32>({6}) != 42) return 2;
    if (apply_member<Counter, &Counter::add>(c, 1) != 22) return 3;
    return relay(c, 10) != 42;
}
