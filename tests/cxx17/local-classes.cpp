int destroyed;
template<class T> int apply(T op) { return op(20); }

int first() {
    using Number = int;
    constexpr int bias = 2;
    static int hits;
    struct Item {
        explicit Item(Number n) : amount(n) {}
        ~Item() { ++destroyed; }
        int operator()(int x) const { return add(x) + bias; }
        int add(int x) const { ++hits; return x + amount; }
        static int count() { return hits; }
        Number amount;
    };
    Item obj(20);
    if (obj(20) != 42 || Item::count() != 1) return 1;
    return destroyed;
}
int second() {
    struct Item { int operator()(int x) const { return x + 22; } };
    return apply(Item{});
}
struct Outer {
    int a() const { return 19; }
    int b() const {
        int result = 20;
        struct Nested {
            int run() { return 3; }
        };
        Nested obj;
        return result + obj.run();
    }
};
int main() {
    if (first() || destroyed != 1 || second() != 42) return 1;
    Outer o;
    if (o.a() + o.b() != 42) return 2;
    {
        struct Op { int operator()(int n) const { return n + 1; } };
        if (apply(Op{}) != 21) return 3;
    }
    {
        struct Op { int operator()(int n) const { return n - 1; } };
        if (apply(Op{}) != 19) return 4;
    }
    return 0;
}
