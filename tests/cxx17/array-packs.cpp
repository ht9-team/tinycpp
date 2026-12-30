#include <array>
#include <utility>

struct Cell { int row; int column; };

template<class T, T... I>
constexpr std::array<Cell, sizeof...(I)> grid(std::integer_sequence<T, I...>) {
    return {{Cell{I, 2 * I}...}};
}

constexpr auto cells = grid(std::make_integer_sequence<int, 3>{});
static_assert(cells.size() == 3 && cells.max_size() == 3 && !cells.empty());
static_assert(cells[1].row == 1 && cells[2].column == 4);
static_assert(cells.front().row == 0 && cells.back().column == 4);
static_assert(&cells[1] == cells.cbegin() + 1);

template<int... I> int padded() {
    Cell a[] = {{-1, -1}, {I, I + 1}..., {9, 9}};
    if (sizeof(a) != (sizeof...(I) + 2) * sizeof(Cell)) return -1;
    if (a[0].row != -1 || a[sizeof...(I) + 1].column != 9) return -2;
    int sum = 0;
    for (Cell &c : a) sum += c.row;
    return sum;
}

template<int... I> int indirect(int *p) {
    int *slots[] = {nullptr, (p + I)..., nullptr};
    if (sizeof(slots) != (sizeof...(I) + 2) * sizeof(int *)) return -1;
    int sum = 0;
    for (int *slot : slots) if (slot) sum += *slot;
    return sum;
}

int order;
int step(int n) { order = 10 * order + n; return n; }
template<int... I> int ordered() {
    Cell a[4] = {Cell{step(I), I}...};
    return a[0].row + a[1].column + a[2].row + a[3].column;
}

int main() {
    if (cells.front().row != 0 || cells.back().column != 4) return 1;
    if (cells.cbegin() != cells.data() || cells.cend() - cells.cbegin() != 3) return 2;
    if (padded<>() != 8 || padded<14, 20>() != 42) return 3;
    int values[] = {19, -1, 23};
    if (indirect<>(values) || indirect<2, 0>(values) != 42) return 4;
    if (ordered<3, 1, 2>() != 6 || order != 312) return 5;
    std::array<int, 2> pair = {{0, 0}};
    pair.front() = 19;
    pair.back() = 23;
    return pair.data() != pair.begin() || pair.begin()[0] + pair.end()[-1] != 42;
}
