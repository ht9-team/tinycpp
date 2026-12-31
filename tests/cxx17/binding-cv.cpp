#include <type_traits>

struct Counters { int value; mutable int updates; };
Counters meter{19, 0};
volatile auto &[live, changes] = meter;
const volatile auto &[reading, hits] = meter;
static_assert(std::is_same_v<decltype(live), volatile int>);
static_assert(std::is_same_v<decltype(reading), const volatile int>);
static_assert(std::is_same_v<decltype(hits), volatile int>);
static_assert(std::is_same_v<decltype((changes)), volatile int &>);

struct View { int &ref; const int limit; };
struct Flags { unsigned bits : 5; int value; };
int main() {
    live += 3;
    hits = 20;
    if (reading + changes != 42 || &live != &meter.value) return 1;
    volatile auto [copy, old] = meter;
    static_assert(std::is_same_v<decltype(copy), volatile int>);
    copy = 9;
    if (live != 22 || copy + old != 29) return 2;

    int n = 0;
    View item{n, 42};
    volatile auto &[alias, cap] = item;
    static_assert(std::is_same_v<decltype(alias), int &>);
    static_assert(std::is_same_v<decltype(cap), const volatile int>);
    alias = cap;
    if (n != 42) return 3;

    volatile int numbers[] = {7, 15};
    auto &[x, y] = numbers;
    auto [before, after] = numbers;
    static_assert(std::is_same_v<decltype(x), volatile int>);
    static_assert(std::is_same_v<decltype(before), volatile int>);
    const int limits[] = {5, 17};
    auto [low, high] = limits;
    static_assert(std::is_same_v<decltype(low), const int>);
    volatile int table[2][2] = {{5, 17}, {9, 11}};
    const auto [top, bottom] = table;
    static_assert(std::is_same_v<decltype(top), const volatile int[2]>);
    table[0][1] = 0;
    if (low + high != 22 || top[1] + bottom[0] != 26) return 6;
    x += 20;
    if (x + y != 42 || before + after != 22) return 4;

    Flags flags{1, 17};
    volatile auto &[bits, base] = flags;
    bits = 25;
    if (flags.bits + base != 42) return 5;
    Counters rows[] = {{10, 2}, {27, 3}};
    int sum = 0;
    for (volatile auto &[v, count] : rows) {
        v += count;
        sum += v;
    }
    return sum != 42 || rows[0].value != 12;
}
