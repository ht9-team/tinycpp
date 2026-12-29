int trace, reads, steps, comparisons;
struct Row { int key; int value; };
struct Rows {
    Row data[3];
    struct Iterator {
        Row *p;
        Row &operator*() const { ++reads; return *p; }
        Iterator &operator++() { ++steps; ++p; return *this; }
    };
    struct End {
        Row *last;
        friend bool operator!=(Iterator it, End e) {
            ++comparisons;
            return it.p != e.last;
        }
    };
    Iterator begin() { trace = trace * 10 + 2; return {data}; }
    End end() { trace = trace * 10 + 3; return {data + 3}; }
};
Rows &get(Rows &rows) { trace = trace * 10 + 1; return rows; }
struct Other {
    struct End { long id; int another; };
};
struct FreeRange {
    int data[2];
    friend int *begin(FreeRange &r) { return r.data; }
    friend int *end(FreeRange &r) { return r.data + 2; }
};
namespace sample {
    struct Range { int items[2]; };
    const int *begin(const Range &r) { return r.items; }
    const int *end(const Range &r) { return r.items + 2; }
}
class Secret {
    int value;
public:
    Secret(int n) : value(n) {}
    friend int read(const Secret &s) { return s.value; }
    friend int plus(const Secret &s);
};
int plus(const Secret &s) { return s.value + 1; }

int main() {
    Rows rows{{{1, 10}, {2, 11}, {3, 15}}};
    int sum = 0;
    for (auto &[k, v] : get(rows)) { v += k; sum += v; }
    if (trace != 123 || sum != 42 || rows.data[2].value != 18) return 1;
    if (reads != 3 || steps != 3 || comparisons != 4) return 2;
    for (auto &&row : rows) {
        if (row.key == 1) continue;
        if (row.key == 2) break;
    }
    if (reads != 5 || steps != 4 || comparisons != 6) return 3;
    Rows::End stop{rows.data};
    Other::End other{9, 11};
    if (stop.last != rows.data || other.id != 9 || sizeof(other) == sizeof(stop)) return 4;
    FreeRange values{{20, 22}};
    sum = 0;
    for (int &v : values) sum += ++v;
    if (sum != 44 || values.data[1] != 23) return 5;
    const sample::Range r{{10, 12}};
    for (auto v : r) sum -= v;
    if (sum != 22) return 6;
    Secret secret(41);
    return read(secret) != 41 || plus(secret) != 42;
}
