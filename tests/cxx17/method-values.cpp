#include <type_traits>

struct Gauge {
    int n;
    constexpr int change(int x) const { return n + x; }
    int change() { return ++n; }
    constexpr int lower(int x) const { return n - x; }
    int read() const & noexcept { return n; }
};

template<class C, int(C::*F)(int) const = nullptr>
struct Step {
    static constexpr bool empty = F == nullptr;
    static constexpr int call(const C &c, int n) { return F ? (c.*F)(n) : n; }
};
static_assert(Step<Gauge>::empty);
static_assert(std::is_same_v<Step<Gauge>, Step<Gauge, nullptr>>);
static_assert(!std::is_same_v<Step<Gauge, &Gauge::change>, Step<Gauge, &Gauge::lower>>);
static_assert(Step<Gauge, &Gauge::change>::call(Gauge{40}, 2) == 42);

template<class C, class R, R(C::*F)() const & noexcept = nullptr> struct Getter;
template<class X, class Y, Y(X::*M)() const & noexcept> struct Getter {
    static Y call(const X &x) { return M ? (x.*M)() : 0; }
};

template<class C, class R, R(C::*M)(int) const = nullptr>
R invoke(const C &c, int n) { return M ? (c.*M)(n) : n; }
template<class C, class T, T N> struct Limit { static constexpr T count = N; };
static_assert(Limit<Gauge, int, 42>::count == 42);

int main() {
    Gauge g{40};
    if (Step<Gauge, &Gauge::lower>::call(g, 2) != 38) return 1;
    if (Getter<Gauge, int>::call(g) != 0) return 2;
    if (Getter<Gauge, int, &Gauge::read>::call(g) != 40) return 3;
    if (invoke<Gauge, int, &Gauge::change>(g, 2) != 42) return 4;
    return invoke<Gauge, int>(g, 2) != 2;
}
