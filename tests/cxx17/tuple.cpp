#include <tuple>
#include <type_traits>
#include <utility>

using Row = std::tuple<int, long, double>;
static_assert(std::tuple_size_v<Row> == 3);
static_assert(std::tuple_size<std::tuple<>>::value == 0);
static_assert(std::is_same_v<std::tuple_element<0, Row>::type, int>);
static_assert(std::is_same_v<std::tuple_element_t<2, Row>, double>);
int calls;
int mark(int value) { return ++calls == value ? value : -1; }

int main() {
    std::tuple row{19, 20L, 3.0};
    static_assert(std::is_same_v<decltype(row), Row>);
    auto [a, b, c] = row;
    a = 1;
    if (a + b + c != 24 || std::get<0>(row) != 19) return 1;
    auto &[x, y, z] = row;
    ++x;
    std::get<1>(row) = 19;
    if (x + y + z != 42) return 2;
    const auto &[i, j, k] = row;
    static_assert(std::is_same_v<decltype(i), const int>);
    if (i + j + k != 42) return 3;
    auto [p, q, r] = std::tuple{mark(1), mark(2), mark(3)};
    if (p != 1 || q != 2 || r != 3 || calls != 3) return 4;
    auto pair = std::make_tuple(20, 22);
    if (std::get<0>(pair) + std::get<1>(pair) != 42) return 5;
    int m = 20;
    int n = 21;
    std::tuple<int &, int &&> refs{m, static_cast<int &&>(n)};
    auto &[l, h] = refs;
    static_assert(std::is_same_v<decltype(l), int &>);
    static_assert(std::is_same_v<decltype(h), int &&>);
    ++l;
    return m + h != 42;
}
