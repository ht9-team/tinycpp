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
alignas(256) int DataPage::number = 19;
alignas(64) unsigned char DataPage::bytes[3] = {0, 1, 23};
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

// The hidden result pointer shifts both of the last two arguments onto
// the caller's stack. Keep a separate page-aligned object across a call.
Row build_aligned(int a, int b, int c, int d, int e, long f, int g) {
    alignas(4096) int data[2] = {a + b + c + d + e, g};
    alignas(64) auto [x, y] = data;
    if (f < 6000000000L || reinterpret_cast<unsigned long>(data) % 4096 ||
        reinterpret_cast<unsigned long>(&x) % 64) return Row{};
    x += aligned_recursion(3, 1);
    return Row{7, x + data[1], y + (int)f};
}

int aligned_recursion(int depth, int seed) {
    alignas(32) alignas(256) int kept = seed;
    if (reinterpret_cast<unsigned long>(&kept) % 256) return -500;
    if (!depth) return kept;
    int tail = aligned_recursion(depth - 1, seed + 1);
    return kept + tail;
}
