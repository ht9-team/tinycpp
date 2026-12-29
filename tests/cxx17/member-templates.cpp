template<class T> struct Box {
    T value;
    template<class U> T add(U x) const { return value + x; }
    template<class U = T> U cast() const { return static_cast<U>(value); }
    template<int N> void bump() { value += N; }
    template<class... Args> auto sum(Args... args) const { return (value + ... + args); }
    template<class U> static constexpr int width() noexcept { return sizeof(U) + sizeof(T); }
    template<class U> T via(U x) const { return add(x); }
    template<class U> U &pick(U &x) const { return x; }
};
template<class B> int read(B &b) { return b.template add<int>(2); }
template<class B> int width_of() { return B::template width<long>(); }
struct Base {
    int n;
    template<int N> int plus() const { return n + N; }
};
struct Prefix { int first; };
struct Derived : Prefix, Base {};
struct Mode {
    template<class T> int get(T) & { return 1; }
    template<class T> int get(T) const & { return 2; }
    template<class T> int get(T) && { return 3; }
};
class Secret {
    template<int V> int hidden() const { return V; }
public:
    int answer() const { return hidden<42>(); }
};
Box<int> global{40};
int visits;
Box<int> &access_box() { ++visits; return global; }
static_assert(Box<int>::width<long>() == 12);
static_assert(Box<long>::width<long>() == 16);
static_assert(noexcept(Box<int>::width<int>()));

int main() {
    Box<int> b{40};
    Box<long> large{4000000000L};
    if (read(b) != 42 || b.via(2L) != 42 || large.add(1) != 4000000001L) return 1;
    if (b.cast() != 40 || sizeof(b.cast<long>()) != 8) return 2;
    Box<int> *p = &b;
    p->bump<2>();
    if (b.sum() != 42 || p->template sum<int, long>(-1, 1L) != 42) return 3;
    if (width_of<Box<int>>() != 12 || access_box().width<short>() != 6 || visits != 1) return 4;
    int n = 41;
    ++b.pick(n);
    if (n != 42) return 5;
    Derived d;
    d.n = 40;
    if (d.plus<2>() != 42) return 6;
    Mode m;
    const Mode c{};
    if (m.get(0) != 1 || c.get(0) != 2 || Mode{}.get(0) != 3) return 7;
    Secret s;
    return s.answer() != 42;
}
