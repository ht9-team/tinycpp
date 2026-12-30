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
template<class... T> constexpr auto read_all(T... ps) { return (... + *ps); }
constexpr void increment(int &x) { ++x; }
constexpr void pass_on(int &x) { return increment(x); }
constexpr int alias_test(int *p, int &same) {
    pass_on(*p);
    same += 2;
    return *p;
}
constexpr int local_alias() {
    int x = 39;
    int n = alias_test(&x, x);
    return n == x ? x : 0;
}
constexpr int read_ref(const int &n) { return n; }
const int first = 20, second = 22;
static_assert(read_all(&first, &second) == 42);
static_assert(local_alias() == 42);
static_assert(read_ref(42) == 42);
template<class... T> int captured(T... xs) {
    auto by_value = [xs...] { return (0 + ... + xs); };
    auto by_reference = [&xs...] { (++xs, ...); };
    auto implicit = [&] { return sum(xs...); };
    by_reference();
    return by_value() + implicit();
}
template<class... Ts> constexpr int bytes = (0 + ... + sizeof(Ts));
template<class... Prefix> int nested_sizes() {
    return [](auto... args) {
        return [] {
            static_assert(sizeof...(args) == 2);
            return bytes<Prefix..., decltype(args)...> + 10 * sizeof...(Prefix);
        }();
    }('x', 4L);
}
int visits;
void ignore(...) { ++visits; }
struct Blank {};
Blank mark() { ++visits; return {}; }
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
    if (captured(10, 10) != 42 || captured() != 0) return 7;
    auto fold = [](auto... values) { return (0 + ... + values); };
    if (fold() != 0 || fold(20, 22L) != 42 || fold(1, 2, 3) != 6 || fold(5, 6L) != 11) return 8;
    auto add = [](int start, auto... more) { return start + sum(more...) + sizeof...(more); };
    if (add(42) != 42 || add(30, 4, 6) != 42) return 9;
    auto change = [](auto &... refs) { (++refs, ...); };
    change(a, b);
    if (a != 43 || b != 43) return 10;
    auto forward = [](auto &&... v) { return dispatch(static_cast<decltype(v)>(v)...); };
    if (forward(c, 38) != 42 || c != 42) return 11;
    if (read_all(&first, &second) != 42 || local_alias() != 42 || read_ref(42) != 42) return 12;
    if (nested_sizes<>() != 9 || nested_sizes<int>() != 23 || nested_sizes<int, long>() != 41) return 13;
    auto inspect = [](auto... args) {
        ignore([] { static_assert(sizeof(args) > 0); }...);
    };
    inspect();
    inspect(1, 'b', 3L);
    ignore(mark(), mark());
    if (visits != 5) return 14;
    return 0;
}
