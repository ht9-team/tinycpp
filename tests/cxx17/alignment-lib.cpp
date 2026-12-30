// The small prefix forces the following object to need section padding.
char prefix = 7;
alignas(64) extern int counter;
alignas(64) int counter = 19;
alignas(4096) unsigned char block[3] = {1, 2, 3};
alignas(128) auto detected = 23;
alignas(long) char one = 4, two = 5;

int *cached(int value) {
    alignas(256) static int result = value;
    return &result;
}

struct Parts { int x, y; };
Parts parts{20, 22};
alignas(32) auto [first, second] = parts;
int *binding_address() { return &first; }
int sum() { return first + second; }

#include "alignment.h"
ShortRow shift(ShortRow r, int delta) {
    return ShortRow{r.value + delta};
}
RealRow scale(RealRow r, int factor) {
    return RealRow{r.value * factor};
}
long stack_row(int a, int b, int c, int d, int e, int f, int g, WideRow r, int last) {
    if (reinterpret_cast<unsigned long>(&r) % 16) return -1;
    return a + b + c + d + e + f + g + r.x + r.y + last;
}
int check_row(Row arg, int expected) {
    return arg.x + arg.y == expected && arg.tag == 7 &&
           reinterpret_cast<unsigned long>(&arg.x) % 16 == 0;
}

EmptyRow make_empty(int &calls) { ++calls; return EmptyRow{}; }
int empty_args(Tag, int x, EmptyRow e, int y, Flag f, int z) {
    if (reinterpret_cast<unsigned long>(&e) % 8 || reinterpret_cast<unsigned long>(&f) % 16)
        return -1;
    return x + 2 * y + 3 * z;
}
int empty_stack(int a, int b, int c, int d, int e, int f, Tag, int g, Flag, int h) {
    return a + b + c + d + e + f + g + h;
}
