#include <vector>
#include <utility>
#include <stdint.h>

int moves, copies, live, fail_copy;
struct alignas(64) Cell {
    int value;
    Cell(int a, int b) : value(a + b) { ++live; }
    Cell(const Cell &c) : value(c.value) {
        if (++copies == fail_copy) throw 17;
        ++live;
    }
    Cell(Cell &&c) : value(c.value) { ++moves; throw 18; }
    ~Cell() { --live; }
};

int main() {
    std::vector<int> a{19, 2, 21};
    std::vector<int> b(a);
    std::vector<int> c;
    c = b;
    b[0] = 0;
    c.emplace_back();
    if (a.front() != 19 || c.front() != 19 || c.back() || c.size() != 4) return 1;
    {
        std::vector<Cell> v;
        v.reserve(2);
        v.emplace_back(19, 23);
        while (v.size() < v.capacity()) v.emplace_back(3, 4);
        auto n = v.size();
        Cell *old = v.data();
        if ((uintptr_t)old % alignof(Cell)) return 2;
        copies = 0;
        fail_copy = 2;
        try { v.emplace_back(v.front().value, 1); return 3; }
        catch (int e) { if (e != 17 || moves) return 4; }
        if (v.data() != old || v.size() != n || v.front().value != 42 || live != (int)n) return 5;
        fail_copy = 0;
        v.emplace_back(v.front().value, 1);
        if (moves || v.back().value != 43 || (uintptr_t)v.data() % alignof(Cell)) return 6;
    }
    return live ? 7 : 0;
}
