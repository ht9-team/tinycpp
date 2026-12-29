#include <utility>
#include <cassert>

template<typename... T> constexpr auto sum(T... xs) { return (0 + ... + xs); }
template<typename... T> constexpr auto left(T... xs) { return (... - xs); }
template<typename... T> constexpr auto right(T... xs) { return (xs - ...); }
template<class T, class... U> constexpr auto seeded(T init, U... xs) {
    return (xs - ... - init);
}
template<class... T> constexpr int squares(T... xs) { return ((xs * xs) + ... + 0); }
template<class... T> constexpr bool all(T... xs) { return (... && xs); }
template<class... T> constexpr bool any(T... xs) { return (xs || ...); }
template<class... T> constexpr auto widths() { return (0 + ... + sizeof(T)); }
template<class... T> constexpr auto count(T... xs) {
    static_assert(sizeof...(T) == sizeof...(xs));
    return sizeof...(xs);
}
template<int... N> constexpr int total() { return (N + ... + 0); }
template<auto... V> inline constexpr auto product = (1 * ... * V);
template<bool... B> constexpr bool flags() { return ((B && true) || ...); }
template<class... T> void increase(T &... xs) { (++xs, ...); }
template<class... T> int reduce(T... xs) { return sum(xs...); }
template<class... T> int add_to(int &dest, T... xs) { return (dest += ... += xs); }
int digits;
bool record(int value) {
    digits = digits * 10 + value;
    return value != 2;
}
template<class... T> bool visit(T... xs) { return (record(xs) && ...); }
template<class... T> void each(T... xs) { (..., record(xs)); }
int dispatch(int &n, int &&m) { n += m; return n; }
template<class... T> int relay(T &&... xs) { return dispatch(std::forward<T>(xs)...); }
template<class... T> auto subtract(T... xs) { return left((xs + 1)...); }
static_assert(count() == 0 && count(1, 2L, true) == 3);
static_assert(sum() == 0 && sum(1, 2, 3, 4) == 10);
static_assert(sum<long>(1, 2) == 3 && sizeof(sum<long>(1, 2)) == 8);
static_assert(left(8, 3, 2) == 3 && right(8, 3, 2) == 7);
static_assert(seeded(4) == 4 && seeded(4, 10, 3) == 11);
static_assert(squares(1, 2, 3) == 14 && squares() == 0);
static_assert(all() && !any() && any(0, 1, 0) && !all(true, 0));
static_assert(widths<int, long, char>() == 13 && widths<>() == 0);
static_assert(total<>() == 0 && total<8, -2, 36>() == 42 && total<9, 0, 2>() == 11);
static_assert(product<2, 3, 7L> == 42 && sizeof(product<2, 3, 7L>) == 8);
static_assert(flags<false, true>() && !flags<false, false>());
int main() {
    int a = 1, b = 2, c = 3;
    increase();
    increase(a, b, c);
    assert(a == 2 && b == 3 && c == 4);
    if (reduce() || reduce(1,2,3,4,5,6,7,8,6) != 42) return 1;
    if (visit(1, 2, 3) || digits != 12) return 2;
    digits = 0;
    each(4, 5, 6);
    if (digits != 456) return 3;
    if (relay(a, 40) != 42 || a != 42) return 4;
    if (add_to(b, 10, 20, 9) != 42 || b != 42) return 5;
    if (subtract(8, 3, 2) != 2) return 6;
    return 0;
}
