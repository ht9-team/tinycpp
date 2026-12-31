int trace;
int step(int n) { trace = trace * 10 + n; return n; }
struct First {
    long padding;
    First() : padding(step(2)) {}
    ~First() { step(8); }
};
struct Value {
    int value;
    Value(int n) : value(n + step(3)) {}
    ~Value() { step(7); }
};
struct Last {
    Last() { step(4); }
    ~Last() { step(6); }
};
struct Sequence : First, Value {
    using Value::Value;
    Last last;
    int result = value + step(5);
};
struct Fails {
    Fails() { throw 42; }
};
struct Aborted : First, Value {
    using Value::Value;
    Last last;
    Fails failure;
};
struct Wide {
    int sum;
    Wide(int a, int b, int c, int d, int e, int f, int g, double h, int &ref)
        : sum(a + b + c + d + e + f + g + int(h)) { ref = sum; }
};
struct Call : Wide { using Wide::Wide; };
struct Dynamic {
    int n;
    Dynamic(int x) : n(x) {}
    virtual int value() const { return n; }
};
struct Dispatch : Dynamic {
    using Dynamic::Dynamic;
    int value() const override { return n + 2; }
};
int main() {
    {
        Sequence s(step(1));
        if (trace != 12345 || s.padding != 2 || s.result != 9) return 1;
    }
    if (trace != 12345678) return 2;
    trace = 0;
    try {
        Aborted a(step(1));
        return 3;
    } catch (int code) {
        if (code != 42 || trace != 1234678) return 4;
    }
    int n = 0;
    Call call(1, 2, 3, 4, 5, 6, 7, 14.0, n);
    if (call.sum != 42 || n != 42) return 5;
    Dispatch d(40);
    Dynamic &base = d;
    return base.value() != 42;
}
