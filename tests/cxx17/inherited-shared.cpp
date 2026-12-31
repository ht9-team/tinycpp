int visits;
struct Root {
    int value;
    template<class T> Root(T *p) : value(*p + 2) { ++visits; }
    template<class T> Root(T n) : value(n + 1) { ++visits; }
    virtual int read() const { return value; }
};
struct Left : virtual Root {
    using Root::Root;
    int left = value + 1;
};
struct Right : virtual Root {
    using Root::Root;
    int right = value + 2;
};
template<class... Bases> struct Visit : Bases... {
    using Bases::Bases...;
    int read() const override { return 42; }
};
struct Nested : virtual Left, virtual Root {
    using Left::Left;
    int extra = value + 3;
};
struct Item {
    int n;
    Item() : n(0) {}
    Item(int x) : n(x) {}
};
struct A : Item { using Item::Item; };
struct B : Item {};
struct Pair : A, B { using A::A, B::B; };
int main() {
    int n = 38;
    using Both = Visit<Left, Right>;
    Both a(&n);
    Both b(39L);
    Both c(&n);
    const Root &ref = a;
    if (visits != 3 || a.value != 40 || b.value != 40 || c.value != 40) return 1;
    if (a.left != 41 || b.right != 42 || ref.read() != 42) return 2;
    Nested d(&n);
    if (d.value != 40 || d.left != 41 || d.extra != 43 || visits != 4) return 3;
    Pair pair(42);
    A &first = pair;
    B &second = pair;
    return first.n != 42 || second.n != 0;
}
