#include "result-abi.h"
int made, alive, lost, bad_address, copied, moved;
Anchor::Anchor(int value) : home(this), n(value) { ++made; ++alive; }
Anchor::~Anchor() {
    if (home != this) ++bad_address;
    ++lost;
    --alive;
}
int Anchor::read() const { return home == this ? n : -1; }
Anchor Anchor::shifted(int delta) const { return {n + delta}; }
Anchor build(int n) { return Anchor(n); }
Anchor relay(int depth, int n) {
    if (!depth) return build(n);
    return relay(depth - 1, n + 1);
}
Anchor select_one(bool first, int n) { return first ? Anchor(n) : build(n + 1); }
Anchor stacked_result(int a, int b, int c, int d, int e, int f, int g) {
    return a + b + c + d + e + f + g;
}
Anchor operator+(const Anchor &a, int delta) { return a.shifted(delta); }
Box::Box(int v) : left(10), item(build(v)), right(20) {}
Box boxed(int n) { return Box(n); }
int consume_result(Anchor a) { return a.read(); }

Packet::Packet(int v) : n(v) {}
Packet::Packet(const Packet &p) : n(p.n + 1) { ++copied; }
Packet::Packet(Packet &&p) : n(p.n + 2) { ++moved; p.n = 0; }
Packet::~Packet() { n = -1; }
Packet from_reference(const Packet &p) { return p; }
Packet from_parameter(Packet p) { return p; }
Number fraction(int n) { return Number(n); }
