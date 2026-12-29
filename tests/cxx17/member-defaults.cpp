#include <type_traits>
struct Settings {
    int count = 20;
    int delta{22};
    bool enabled = true;
    double scale{1.5};
    int *ptr = nullptr;
};
struct Cache {
    int base = 40;
    mutable int hits{0};
    int read() const { return base + ++hits; }
};
struct Link {
    int n = 40;
    const int extra{2};
    int &ref = n;
    const int &limit = extra;
};
struct Table { int tag = 21; Link rows[2]; };
struct Override {
    int n{13}, k = 14;
    int &value = n;
    Override(int x) : k(x) {}
};
struct Derived : Settings { int extra = 42; };
struct DerivedCtor : Settings {
    int sum = 99;
    DerivedCtor() : sum(count + delta) {}
};
template<int N> struct Number { int x = N * 2; };

Settings shared;
Table table;
Link links[2] = {{5}};
constexpr Settings constant{21};
static_assert(constant.count == 21 && constant.delta == 22 && constant.scale == 1.5);
static_assert(Settings().count == 20 && Settings{}.enabled);
static_assert(Number<21>{}.x == 42);
static_assert(!std::is_trivial_v<Settings> && !std::is_trivial_v<Number<1>>);
int main() {
    if (shared.ptr != nullptr || shared.count + shared.delta != 42 || !shared.enabled) return 1;
    if (table.tag != 21 || table.rows[1].ref != 40 || &table.rows[1].ref != &table.rows[1].n) return 2;
    if (links[0].ref != 5 || links[1].ref != 40 || &links[0].limit != &links[0].extra) return 3;
    Settings s;
    if (s.count + s.delta != 42 || s.scale != 1.5 || s.ptr) return 4;
    Settings list[3] = {{7, 8}, {9}};
    if (list[0].delta != 8 || list[1].delta != 22 || list[2].count != 20) return 5;
    const Cache cache{};
    if (cache.read() != 41) return 6;
    auto &[base, hits] = cache;
    ++hits;
    if (base + cache.hits != 42) return 7;
    Link value{};
    Link copied = value;
    copied.ref += 2;
    if (value.n != 42 || copied.n != 40 || &copied.ref != &value.n) return 8;
    int external = 7;
    Link other{1, 2, external};
    if (&other.ref != &external || &other.limit != &other.extra) return 9;
    Override o(29);
    if (o.value + o.k != 42 || &o.value != &o.n) return 10;
    Derived d{};
    DerivedCtor derived;
    if (d.count + d.delta != 42 || d.extra != 42 || derived.sum != 42) return 11;
    constexpr Settings local{11, 31};
    static_assert(local.count + local.delta == 42 && local.enabled);
    return 0;
}
