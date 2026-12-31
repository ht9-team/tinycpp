// A member initializer must store the pointer, without invoking it.
using Callback = int (*)(int);
int visits;
int adjust(int n) { ++visits; return n + 2; }
long adjust(long n) { return n - 2; }
auto make_callback() {
    ++visits;
    return [](int x) { return x * 2; };
}
struct Handler {
    Callback f;
    Handler() : f() {}
    Handler(int) : f(adjust) {}
    Handler(long) : f{[](auto n) { return n + 1; }} {}
    Handler(char) : f(make_callback()) {}
    int run(int x) const { return f(x); }
};
template<class F> struct Tag {
    static int invoke(int x) { return x + sizeof(F); }
};
struct Dispatch {
    template<class F> Dispatch(F&&) : f(Tag<F>::invoke) {}
    int (*f)(int);
};
struct Offset {
    explicit operator int() const { ++visits; return 42; }
};
struct Value {
    int n;
    Value(Offset x) : n(x) {}
};
int main() {
    Handler empty;
    if (empty.f != nullptr) return 1;
    Handler direct(1);
    if (visits || direct.run(40) != 42 || visits != 1) return 2;
    Handler generic(1L);
    if (generic.run(41) != 42) return 3;
    Handler factory('x');
    if (visits != 2 || factory.run(21) != 42 || factory.run(3) != 6 || visits != 2) return 4;
    Dispatch d([](int) {});
    if (d.f(41) != 42) return 5;
    Value v(Offset{});
    return v.n != 42 || visits != 3;
}
