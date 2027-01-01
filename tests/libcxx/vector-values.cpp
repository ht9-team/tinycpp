#include <vector>
#include <utility>
#include <stdint.h>

int moves, copies, live, fail_copy;
int extra_argument() { throw 29; }
struct Entry {
    int value;
    explicit Entry(int n) : value(n) {}
    Entry(Entry &other) : value(-1) { other.value = -2; }
    Entry(const Entry &other) : value(other.value) {}
    Entry(Entry &&other, int n = extra_argument()) noexcept : value(n) { other.value = -3; }
};
struct alignas(64) Cell {
    int value;
    Cell(int a, int b) : value(a + b) { ++live; }
    Cell(const Cell &c) : value(c.value) {
        if (++copies == fail_copy) throw 17;
        ++live;
    }
    Cell &operator=(const Cell &c) {
        value = c.value;
        return *this;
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
    std::vector<Entry> source;
    source.emplace_back(42);
    source.reserve(source.capacity() + 1);
    std::vector<Entry> snapshot(source);
    if (snapshot[0].value != 42 || source[0].value != 42) return 8;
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
        std::vector<Cell> target;
        target.emplace_back(3, 4);
        copies = 0;
        fail_copy = 2;
        try { target = v; return 9; }
        catch (int code) { if (code != 17) return 10; }
        if (target.size() != 1 || target.front().value != 7 || v.back().value != 43 ||
            live != (int)v.size() + 1) return 11;
    }
    return live ? 7 : 0;
}
