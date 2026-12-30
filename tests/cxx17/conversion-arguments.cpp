int made, destroyed;
struct Count {
    int n;
    Count(long value, int extra = 2) : n(value + extra) { ++made; }
    Count(const Count &) = delete;
    ~Count() { ++destroyed; }
};
struct Pointer {
    int *p;
    Pointer(int *ptr) : p(ptr) {}
};
struct Number {
    int n;
    constexpr Number(int value) : n(value) {}
};
struct GenericBox {
    int n;
    template<class T> GenericBox(T value) : n(value) {}
};
struct Explicit {
    explicit Explicit(int) {}
};
struct Width { operator short() const { return 42; } };
struct Base { operator long() const { return 40; } };
struct Derived : Base { operator long() const { return 42; } };
int choose(Count c) { return c.n; }
int choose(Pointer wrapper) { return *wrapper.p; }
int inspect(const Count &c) { return c.n; }
int consume(Count &&c) { return c.n; }
int exact(int n) { return n; }
int exact(Count) { return -1; }
int fallback(Explicit) { return -1; }
int fallback(...) { return 42; }
int generic(GenericBox b) { return b.n; }
int generic(...) { return -1; }
int promoted(int v) { return v; }
int promoted(long) { return -1; }
constexpr int unwrap(Number v) { return v.n; }
Number from_int(int n) { return n; }
Count tracked(int n) { return n; }

int main() {
    if (choose(false) != 2) return 1;
    if (made != 1 || destroyed != 1) return 2;
    int n = 42;
    if (choose(&n) != 42 || exact(42) != 42 || made != 1) return 3;
    if (inspect(40) != 42 || consume(40) != 42) return 4;
    if (made != 3 || destroyed != 3) return 5;
    {
        const Count &c = 40;
        if (made != 4 || destroyed != 3 || c.n != 42) return 6;
    }
    if (destroyed != 4 || tracked(40).n != 42) return 7;
    if (made != 5 || destroyed != 5) return 8;
    if (fallback(1) != 42 || generic(42) != 42) return 9;
    if (promoted(Width{}) != 42 || unwrap(42) != 42 || from_int(42).n != 42) return 10;
    long v = Derived{};
    if (v != 42) return 11;
    int (*f)(const Count &) = inspect;
    if (f(40) != 42) return 12;
    return made != 6 || destroyed != 6;
}
