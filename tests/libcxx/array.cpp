#include <array>
#include <utility>
#include <cstdint>
constexpr std::array<int, 4> fixed = {{19, 23}};
constexpr const int *middle = fixed.data() + 1;
static_assert(fixed.size() == 4 && fixed[0] + fixed[1] == 42);
static_assert(fixed[2] == 0 && fixed.end()[-1] == 0);
static_assert(fixed.end() - fixed.begin() == 4 && *middle == 23);
static_assert(&fixed[1] == middle && middle[1] == 0 && middle[-1] == 19);
constexpr int total_fixed() {
    int result = 0;
    for (int value : fixed) result += value;
    return result;
}
static_assert(total_fixed() == 42);
constexpr int local_total() {
    constexpr std::array<int, 3> values = {{4, 12, 26}};
    static_assert(values[1] == 12);
    int result = 0;
    for (const int &v : values) result += v;
    return result;
}
static_assert(local_total() == 42);
struct Layout {
    int first;
    int rows[2][3];
    int last;
};
constexpr Layout layout{7, {{19}, {23, 42}}, 9};
constexpr int copy_value(Layout copy) { return copy.rows[1][1]; }
constexpr const int *borrow(const Layout &source) { return source.rows[1]; }
static_assert(copy_value(layout) == 42 && borrow(layout)[1] == 42);
constexpr auto position = &layout.rows[1][1];
static_assert(*position == 42 && position[-1] == 23 && position[1] == 0);
static_assert(layout.rows[0][0] + layout.rows[1][0] == 42);
struct Clear {
    unsigned long words[256];
    constexpr Clear() : words() {}
};
constexpr Clear cleared{};
static_assert(cleared.words[0] == 0 && cleared.words[255] == 0);
int main() {
    if (local_total() != 42 || copy_value(layout) != 42 || borrow(layout) != layout.rows[1]) return 6;
    if (total_fixed() != 42 || fixed[1] != 23 || middle != &fixed[1]) return 3;
    if (layout.first != 7 || layout.last != 9 || position != &layout.rows[1][1] || *position != 42) return 4;
    Clear local;
    if (cleared.words[255] || local.words[0] || local.words[255]) return 5;
    std::array<int, 3> a = {{1, 3, 5}};
    std::array<int, 2> b = {{7, 11}};
    std::pair<int, long> pair = {13, 2};
    std::pair<int, std::array<int, 2>> nested = {4, {{11, 12}}};
    if (a.size() != 3 || b.size() != 2 || sizeof(pair) != 16) return 1;
    a[1] = 3 + nested.second[1];
    uint32_t total = a.data()[1] + b[1] + pair.first + pair.second + a[0];
    return total != 42;
}
