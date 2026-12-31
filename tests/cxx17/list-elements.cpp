#include <initializer_list>

int order;
struct Row {
    int total;
    Row(std::initializer_list<Row> children) : total(1) {
        order = order * 10 + children.size();
        for (const Row &r : children) total += r.total;
    }
};

struct Entry {
    int n;
    Entry(int a, int b) : n(a + b) {}
};
int sum(std::initializer_list<Entry> items) {
    int n = 0;
    for (const Entry &x : items) n += x.n;
    return n;
}

int main() {
    order = 1;
    Row root = {{}, {}};
    if (order != 1002 || root.total != 3) return 1;
    std::initializer_list<Entry> items{{10, 11}, {20, 1}};
    if (items.size() != 2 || items.begin()[1].n != 21 || sum(items) != 42) return 2;
    return sum({{1, 2}, {3, 36}}) != 42;
}
