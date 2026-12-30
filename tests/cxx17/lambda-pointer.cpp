#include <type_traits>

using Callback = int (*)(int);
using Safe = int (*)(int) noexcept;
using Ref = int &(*)(int &);

extern "C" int apply(Callback cb, int n);
Safe plus_one = [](auto x) noexcept { return x + 1; };
int effects;
auto factory() {
    ++effects;
    return [](int n) { return n + 2; };
}
Callback pick(bool first) {
    return first ? [](auto n) noexcept { return n + 2; } : [](int n) { return n + 3; };
}
int main() {
    auto identity = [](auto v) noexcept { return v; };
    Safe number = identity;
    long (*wide)(long) = identity;
    if (number(42) != 42 || wide(4294967301L) != 4294967301L) return 1;
    if (apply(plus_one, 41) != 42 || apply([](int n) {return n * 2;}, 21) != 42) return 2;
    auto twice = +[](int n) noexcept {return n + n;};
    static_assert(std::is_same_v<decltype(twice), Safe>);
    static_assert(noexcept(twice(1)));
    if (twice(21) != 42 || pick(true)(40) != 42 || pick(false)(39) != 42) return 3;
    Ref alias = [](auto &v) -> decltype(auto) { return (v); };
    int n = 41;
    if (&alias(n) != &n || ++alias(n) != 42) return 4;
    auto counter = [](int add) { static int sum; return sum += add; };
    Callback add = counter;
    if (counter(10) != 10 || add(12) != 22 || counter(20) != 42) return 5;
    Callback converted = factory();
    if (effects != 1 || converted(40) != 42) return 6;
    converted = [](int v) { return v - 1; };
    if (converted(43) != 42) return 7;
    auto increment = [](int x) { return x + 1; };
    static_assert(noexcept((int (*)(int))(increment)));
    Callback cast = (int (*)(int))increment;
    if (cast(41) != 42 || (*factory())(40) != 42 || effects != 2) return 8;
    Safe exact = static_cast<int (*)(int) noexcept>(identity);
    if (exact(42) != 42 || static_cast<int (*)(int)>(increment)(41) != 42) return 9;
    int *ptr = &n;
    if ((int(*ptr)) != 42) return 10;
    auto ignore = [](int i, ...) { return i + 1; };
    if (ignore(41, 3.5, ++effects) != 42 || effects != 3) return 11;
#ifdef VARIADIC_CALLBACK
    // Some hosts lack code generation for variadic lambda conversions.
    int (*var)(int, ...) = ignore;
    int (*any)(...) = [](...) { return 42; };
    int (*generic)(int, ...) = [](auto first, ...) { return first; };
    if (var(41, 2.5, 7) != 42 || any(1, 2) != 42 || generic(42, 1) != 42) return 12;
#endif
    return 0;
}
