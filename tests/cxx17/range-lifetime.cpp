// The range owns its elements. Each loop variable owns a different copy.
int live, copies, lost, ranges;
struct Element {
    int value;
    Element(int n = 1) : value(n) { ++live; }
    Element(const Element &e) : value(e.value + 10) { ++copies; ++live; }
    ~Element() { ++lost; --live; }
};
struct Range {
    Element data[3];
    Range() { ++ranges; data[1].value = 2; data[2].value = 3; }
    ~Range() { --ranges; }
    Element *begin() { return data; }
    Element *end() { return data + 3; }
};
int early() {
    for (auto [v] : Range()) {
        if (ranges != 1 || live != 4) return -1;
        if (v == 12) return v;
    }
    return -2;
}
int main() {
    if (early() != 12 || ranges || live || copies != 2 || lost != 5) return 1;
    copies = lost = 0;
    {
        Element elements[3] = {{1}, {2}, {3}};
        int sum = 0;
        for (auto item : elements) {
            if (live != 4 || copies != lost + 1) return 2;
            if (item.value == 11) continue;
            sum += item.value;
            if (item.value == 13) break;
        }
        if (sum != 25 || live != 3 || copies != 3 || lost != 3) return 3;
        for (auto [v] : elements) {
            if (live != 4 || copies != lost + 1) return 4;
            ++v;
        }
        if (elements[0].value != 1 || copies != 6 || lost != 6) return 5;
        for (auto &[v] : elements) ++v;
        if (elements[0].value != 2 || copies != 6 || lost != 6) return 6;
        {
            auto [a,b,c] = elements;
            if (live != 6 || a.value != 12 || b.value != 13 || c.value != 14) return 7;
            ++a.value;
        }
        if (elements[0].value != 2 || live != 3 || lost != 9) return 8;
        {
            auto snapshot = [elements] { return elements[1].value; };
            if (snapshot() != 13 || live != 6 || copies != 12) return 9;
            auto again = snapshot;
            if (again() != 23 || live != 9 || copies != 15) return 10;
        }
        if (live != 3 || lost != 15) return 11;
    }
    if (live || lost != 18) return 12;
    {
        auto [answer] = Element(42);
        if (answer != 42 || live != 1 || copies != 15) return 13;
        const auto &[ref] = Element(17);
        if (ref != 17 || live != 2 || copies != 15) return 14;
    }
    if (live || lost != 20) return 15;
    int grid[2][2] = {{1, 2}, {3, 4}};
    auto adjust = [grid]() mutable { return ++grid[1][0]; };
    return adjust() != 4 || adjust() != 5 || grid[1][0] != 3;
}
