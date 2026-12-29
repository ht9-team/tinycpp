#include "result-abi.h"
auto inferred_anchor(int n) { return relay(2, n); }
struct Callback { Anchor (*run)(int); };
int steps;
struct Carrier {
    static Anchor make() { return build(40 + steps); }
};
Carrier carrier;
Carrier *get_carrier() { ++steps; return &carrier; }
Anchor sequenced() { return (++steps, Carrier().make()); }
int main() {
    {
        Anchor one = build(40);
        Anchor two(one.shifted(2));
        Anchor three{one + 2};
        if (one.home != &one || two.home != &two || three.home != &three) return 1;
        if (two.n != 42 || three.n != 42 || alive != 3 || lost) return 2;
        auto four = inferred_anchor(40);
        if (four.read() != 42 || made != 4) return 3;
        const Anchor &five = stacked_result(1, 2, 3, 4, 5, 6, 21);
        if (five.read() != 42 || alive != 5) return 4;
        const int &field = build(42).n;
        if (field != 42 || alive != 6 || lost) return 5;
    }
    if (alive || bad_address || lost != 6 || made != 6) return 6;
    {
        Anchor (*f)(int) = build;
        Callback cb = {build};
        auto x = f(42);
        Anchor y = cb.run(42);
        if (x.read() != 42 || y.read() != 42 || alive != 2) return 7;
        Box b = boxed(12);
        if (b.left + b.item.read() + b.right != 42 || alive != 3) return 8;
        Anchor z = []() -> Anchor { return build(42); }();
        if (z.read() != 42 || alive != 4) return 9;
    }
    if (alive || bad_address || lost != 10 || made != 10) return 10;
    if (consume_result(select_one(true, 42)) != 42) return 11;
    if (select_one(false, 41).read() != 42) return 12;
    int n = relay(2, 40).n;
    if (n != 42 || alive || made != 13 || lost != 13 || bad_address) return 13;
    {
        Packet p(40);
        Packet q = from_reference(p);
        if (q.n != 41 || copied != 1 || moved) return 14;
        auto r = from_parameter(Packet(40));
        if (r.n != 42 || copied != 1 || moved != 1) return 15;
        Number d = fraction(42);
        if (d.n != 42.0) return 16;
    }
    {
        Anchor a = (++steps, build(40 + steps));
        Anchor b = sequenced();
        Anchor c = get_carrier()->make();
        if (a.read() != 41 || b.read() != 42 || c.read() != 43 || steps != 3) return 17;
        const Anchor &d = (++steps, build(42));
        if (steps != 4 || d.read() != 42 || alive != 4) return 18;
    }
    return alive || bad_address || made != 17 || lost != 17;
}
