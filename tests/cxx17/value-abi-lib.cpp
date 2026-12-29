#include "value-abi.h"
int copies, moves, deaths, live;
Parcel::Parcel(int v) : n(v) { ++live; }
Parcel::Parcel(const Parcel &p) : n(p.n + 1) { ++copies; ++live; }
Parcel::Parcel(Parcel &&p) : n(p.n) { p.n = -1; ++moves; ++live; }
Parcel::~Parcel() { --live; ++deaths; }
int Parcel::read() const { return n; }

int consume(Parcel p, const Parcel *original) {
    using Type = decltype(p);
    using Type = Parcel;
    if (&p == original || live != 2) return -1;
    return ++p.n;
}
int stacked(int a, int b, int c, int d, int e, int f, Parcel p, long tail) {
    return a + b + c + d + e + f + p.n + tail;
}
double scale(Scalar x, Parcel p, double bias) { return x.x * p.n + bias; }
int unpack(Envelope e) {
    auto &[part, tag] = e;
    if (&part != &e.p || live != 2) return -1;
    return ++part.n + tag;
}
int unique_value(Fixed value) { return value.n; }
int borrow(const Parcel &p) { return p.n; }
