struct Pair { int left; long right; };
struct Group { Pair rows[3]; };
int called, destroyed;
Group table = {{{1, 10}, {2, 20}, {3, 30}}};
Group *next_group() {
    ++called;
    return &table;
}
struct Trace { ~Trace() { ++destroyed; } };
int main() {
    int data[] = {3, 5, 7};
    int total = 0;
    for (auto &v : data) {
        Trace trace;
        ++v;
        if (v == 6) continue;
        total += v;
        if (v == 8) break;
    }
    if (destroyed != 3 || total != 12) return 1;
    auto [x, y, z] = data;
    x = 40;
    if (data[0] != 4 || y != 6 || z != 8) return 2;
    auto &[a, b, c] = data;
    b += a + c;
    if (data[1] != 18) return 3;
    for (auto &[key, value] : next_group()->rows) {
        value += key;
        ++key;
    }
    if (called != 1 || table.rows[2].right != 33) return 4;
    long result = 0;
    for (const auto &[key, value] : table.rows) result += key + value;
    if (result != 75) return 5;
    for (auto [key, value] : table.rows) {
        value = 0;
        key = 0;
    }
    const auto &[key, value] = next_group()->rows[1];
    if (called != 2 || key != 3 || value != 22) return 6;
    int count = 0;
    for (int v : data) {
        for (const auto &q : data) {
            if (q > v) break;
            ++count;
        }
    }
    return count != 5;
}
