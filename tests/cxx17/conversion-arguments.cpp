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

struct Input;
struct Output {
    int n;
    Output(const Input &) : n(1) {}
    Output(int value) : n(value) {}
};
struct Input {
    operator Output() { return Output(42); }
};
int inspect_output(Output o) { return o.n; }
int inspect_output(...) { return -1; }

struct CounterSource {
    int n;
    operator Count() const { return Count(n); }
};
Count make_count(CounterSource s) { return s; }

struct Locked {
    int *p;
    explicit operator int &() const { return *p; }
};
template<class T> struct Packet {
    T n;
    Packet(T value) : n(value) {}
    Packet(Packet &&other) noexcept : n(other.n) { other.n = 0; }
};
template<class T> struct Transfer {
    Packet<T> *p;
    operator Packet<T> &&() { return static_cast<Packet<T> &&>(*p); }
};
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
    Locked locked{&n};
    int &key(locked);
    if (&key != &n || &static_cast<int &>(locked) != &n) return 13;
    Packet<int> original(42);
    Transfer<int> transfer{&original};
    Packet<int> moved(transfer);
    if (moved.n != 42 || original.n != 0) return 14;
    if (made != 6 || destroyed != 6) return 15;
    CounterSource source{40};
    {
        Count c = source;
        if (c.n != 42 || made != 7 || destroyed != 6) return 16;
        const Count &r = source;
        if (r.n != 42 || made != 8 || destroyed != 6) return 17;
    }
    if (destroyed != 8 || make_count(source).n != 42) return 18;
    if (made != 9 || destroyed != 9 || choose(source) != 42) return 19;
    if (made != 10 || destroyed != 10) return 20;
    Input mutable_source{};
    const Input &readonly_source = mutable_source;
    Output first = mutable_source;
    Output second = readonly_source;
    if (first.n != 42 || second.n != 1) return 21;
    if (inspect_output(mutable_source) != 42 || inspect_output(readonly_source) != 1) return 22;
    return 0;
}
