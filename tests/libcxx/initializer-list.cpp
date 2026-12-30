#include <initializer_list>
#include <type_traits>

using List = std::initializer_list<int>;
static_assert(sizeof(List) == 16);
static_assert(std::is_same_v<typename List::iterator, const int *>);
constexpr int edges(List l) { return l.size() ? l.begin()[0] + l.end()[-1] : 0; }
constexpr int from_parameter(int n) { return edges({n, 1, n + 2}); }
static_assert(edges({}) == 0 && edges({20, 2, 22}) == 42);
static_assert(from_parameter(20) == 42);
constexpr int sum(List values) {
    int total = 0;
    for (int n : values) total += n;
    return total;
}
constexpr int reverse_sum(List values) {
    auto p = values.end();
    int total = 0;
    while (p != values.begin()) total += *--p;
    return total;
}
constexpr int literal_range(int seed) {
    int total = 0;
    for (const int &value : {seed, seed + 1, seed + 2}) total += value;
    return total;
}
constexpr const int *next_item(List values) { return values.begin() + 1; }
constexpr const int *forward_item(const int *p) { return p; }
constexpr int local_list(int seed) {
    List empty{};
    List values{seed, 2, seed};
    auto copy = values;
    const int *p = next_item(copy);
    if (empty.size() || empty.begin() != empty.end()) return -1;
    if (values.begin() != copy.begin() || *p != 2) return -2;
    return sum(copy);
}
constexpr int local_loop(int seed) {
    int total = 0;
    for (int i = 0; i != 3; ++i) {
        auto values = {seed + i, 1};
        total += reverse_sum(values);
    }
    return total;
}
static_assert(local_list(20) == 42 && local_loop(12) == 42);
static_assert(*forward_item(next_item({12, 42})) == 42);
static_assert(sum({}) == 0 && sum({19, 20, 3}) == 42);
static_assert(reverse_sum({}) == 0 && reverse_sum({1, 39, 2}) == 42);
static_assert(literal_range(13) == 42);
static_assert(*next_item({20, 42, 7}) == 42);
int order;
int item(int n) { order = 10 * order + n; return n; }
template<class... T> int packed(T... xs) {
    List values = {xs...};
    return sum(values);
}
struct Point { int x, y; };
int main() {
    if (local_list(20) != 42 || local_loop(12) != 42) return 12;
    if (*forward_item(next_item({12, 42})) != 42) return 13;
    if (reverse_sum({1, 39, 2}) != 42 || literal_range(13) != 42) return 10;
    if (*next_item({20, 42, 7}) != 42) return 11;
    constexpr int value = edges({21, 21});
    static_assert(value == 42);
    if (from_parameter(20) != 42) return 9;
    List empty;
    if (empty.size() || empty.begin() != empty.end() || sum({}) != 0) return 1;
    List values = {item(1), item(2), item(3),};
    if (order != 123 || values.size() != 3 || sum(values) != 6) return 2;
    auto copy = values;
    if (copy.begin() != values.begin() || copy.begin()[2] != 3) return 3;
    auto inferred = {20, 22};
    static_assert(std::is_same_v<decltype(inferred), List>);
    if (sum(inferred) != 42 || sum({1, 41}) != 42) return 4;
    int n = 0;
    for (auto v : {10, 12, 20}) n += v;
    if (n != 42 || packed(20, 22) != 42 || packed() != 0) return 5;
    const std::initializer_list<double> reals{20.5, 21.5};
    if (reals.begin()[0] + reals.begin()[1] != 42.0) return 6;
    auto points = {Point{10, 11}, Point{20, 1}};
    int total = 0;
    for (const auto &p : points) total += p.x + p.y;
    if (total != 42) return 7;
    return [xs = {10, 12, 20}] { return sum(xs); }() != 42;
}
