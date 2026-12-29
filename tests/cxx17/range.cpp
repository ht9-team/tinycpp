struct Pair { int left; long right; };
struct Group { Pair rows[3]; };
int called, destroyed;
Group table = {{{1, 10}, {2, 20}, {3, 30}}};
Group *next_group() {
    ++called;
    return &table;
}
struct Trace { ~Trace() { ++destroyed; } };
struct Coords { int a, b; };
struct Pinned {
    Pinned *self;
    Pinned() : self(this) {}
    Pinned(const Pinned &) = delete;
    ~Pinned() { ++destroyed; }
};
using Address = unsigned long;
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
    if (count != 5) return 7;
    constexpr int unit = 8;
    alignas(unit * 2) char pad = 1, other = 2;
    alignas(long) char bytes[3] = {};
    alignas(0) alignas(8) alignas(16) auto value16 = 42;
    if (reinterpret_cast<Address>(&pad) % 16 || reinterpret_cast<Address>(&other) % 16 ||
        reinterpret_cast<Address>(&bytes[0]) % alignof(long) || reinterpret_cast<Address>(&value16) % 16)
        return 8;
    alignas(16) auto [left, right] = Coords{19, 23};
    alignas(Pair) auto [first, second, third] = data;
    if (reinterpret_cast<Address>(&left) % 16 || reinterpret_cast<Address>(&first) % alignof(Pair))
        return 9;
    if (left + right != value16 || second != 18 || third != 8 || pad + other != 3) return 10;
    {
        alignas(16) auto fixed = Pinned();
        alignas(16) auto [here] = Pinned();
        if (fixed.self != &fixed || reinterpret_cast<Address>(&fixed) % 16 ||
            &here != &here->self || reinterpret_cast<Address>(&here) % 16) return 11;
    }
    if (destroyed != 5) return 12;
    return 0;
}
