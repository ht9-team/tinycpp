// Both declaration orders, one mixed base and multiple independent bases.
struct Padding { long pad; };
struct Engine {
protected:
    int bias;
    static int apply(int n) { return n + 2; }
    int apply(long n) const { return bias + n; }
    int reverse(long n) const { return bias - n; }
    static int reverse(int n) { return 2 * n; }
};
struct Public : Padding, private Engine {
    using Engine::apply, Engine::reverse;
    void set(int n) { bias = n; }
    int inside() const { return apply(1L) + reverse(1); }
    int captured() const {
        auto f = [this]() { return apply(3L); };
        return f();
    }
    static int outside() { return reverse(21); }
};
struct Extra : Public {
    using Public::apply;
    static int apply(double x) { return (int)x + 3; }
    int apply(long n) const { return Public::apply(n) + 1; }
};
struct Final : Extra {
    using Extra::apply;
    int qualified() const { return Final::apply(2L); }
};
struct One { static int f(int n) { return n + 4; } };
struct Two { int x; int f(long n) const & { return x + n; } };
struct Both : One, Two {
    using One::f, Two::f;
    static int f(double n) { return (int)n + 2; }
};
struct Reverse : One, Two {
    int f(double n) const { return (int)n + 2; }
    using Two::f, One::f;
};
struct Dispatch {
    virtual int call(int n) const { return n; }
    static int call(long n) { return n + 2; }
};
struct Middle : Dispatch {
    using Dispatch::call;
    int qualified() const { return Middle::call(42); }
    int dynamic() const { return call(41); }
};
struct End : Middle { int call(int n) const override { return n + 1; } };

int count;
Public &get(Public &x) { ++count; return x; }
int main() {
    Public p{};
    p.set(39);
    if (Public::apply(40) != 42 || Public::outside() != 42 || p.inside() != 42) return 1;
    if (get(p).apply(40) != 42 || count != 1 || get(p).apply(3L) != 42 || count != 2) return 2;
    if (get(p).reverse(21) != 42 || count != 3 || get(p).reverse(-3L) != 42 || count != 4) return 3;
    if (p.captured() != 42) return 4;
    Final v{};
    v.set(39);
    if (v.apply(2L) != 42 || v.qualified() != 42 || v.apply(39.0) != 42 || Final::apply(40) != 42) return 5;
    Both a{};
    a.x = 40;
    if (a.f(2L) != 42 || a.f(40.0) != 42 || Both::f(38) != 42) return 6;
    Reverse b{};
    b.x = 41;
    if (b.f(1L) != 42 || b.f(40.0) != 42 || Reverse::f(38) != 42) return 7;
    End e;
    const Middle &m = e;
    if (m.dynamic() != 42 || m.qualified() != 42 || m.call(41) != 42 || Middle::call(40L) != 42) return 8;
    return 0;
}
