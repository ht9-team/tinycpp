struct Base {
protected:
    int n;
    using Count = int;
    constexpr Base(int x) : n(x) {}
    constexpr int value() const { return n; }
    static int twice(int x) { return x + x; }
};
struct Derived : Base {
    constexpr Derived(int x) : Base(x) {}
    constexpr int read() const { return Base::value(); }
    int change(Derived &d) { return ++d.n; }
    int doubled() {
        Base::Count c = n;
        return twice(c);
    }
    int captured() { return [this]() { return n; }(); }
    int by_pointer() {
        int Base::*p = &Derived::n;
        return this->*p;
    }
    friend int inspect(Derived &d) { return d.n; }
};
struct Leaf : Derived {
    Leaf(int x) : Derived(x) {}
    int get() { return n; }
};
constexpr Derived sample{42};
static_assert(sample.read() == 42);

struct Point { int x = 0; };
struct Box { Point p; Box(Point x) : p{x} {} };
int main() {
    Point a{41};
    Box b(a);
    if (b.p.x != 41) return 1;
    Derived d{21};
    Leaf e(41);
    if (d.doubled() != 42 || d.captured() != 21) return 2;
    if (d.change(e) != 42 || e.get() != 42) return 3;
    if (e.read() != 42 || inspect(d) != 21 || d.by_pointer() != 21) return 4;
    return 0;
}
