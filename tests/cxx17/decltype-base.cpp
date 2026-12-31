// None of the three factories is defined. Looking up a class name must
// never evaluate the operand, including during constructor replay.
int inputs, builds;
int input() { ++inputs; return 40; }
struct Root {
    int value;
    explicit Root(int n) : value(n) { ++builds; }
    static int twice(int n) { return 2 * n; }
    using Number = int;
};
Root origin(int);
const Root snapshot();
struct Branch : decltype(origin(input())) {
    Branch(int n) : decltype(origin(input())){n}, extra(value + 2) {}
    int extra;
};
struct CopyName : decltype(snapshot()) {
    CopyName() : decltype(snapshot())(40) {}
    void update() { value += 2; }
};
struct Top : virtual decltype(origin(0)) {
    Top() : decltype(origin(0))(1) {}
};
struct Final : Top {
    Final(int n) : decltype(origin(n))(n), Top() {}
};
struct Wrapper;
Wrapper self();
struct Wrapper {
    int n;
    explicit Wrapper(int x) : n(x) {}
    Wrapper() : decltype(self())(42) {}
};
template<class T> struct Layer : decltype(T{40}) {
    Layer(int x) : decltype(T{40})(x) {}
};
int main() {
    Branch b(input());
    if (b.extra != 42 || builds != 1 || inputs != 1) return 1;
    CopyName copy;
    copy.update();
    if (copy.value != 42 || builds != 2) return 2;
    Final d(42);
    if (builds != 3 || d.value != 42) return 3;
    Wrapper w;
    Layer<Root> layer(42);
    if (w.n != 42 || layer.value != 42 || builds != 4 || inputs != 1) return 4;
    decltype(origin(0))::Number n = decltype(snapshot())::twice(21);
    return n != 42;
}
