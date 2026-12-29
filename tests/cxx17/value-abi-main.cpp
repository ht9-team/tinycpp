#include "value-abi.h"

int main() {
    {
        Parcel x(40);
        if (consume(x, &x) != 42 || x.n != 40) return 1;
        if (copies != 1 || deaths != 1 || live != 1) return 2;
        int (*invoke)(Parcel, const Parcel *) = consume;
        if (invoke(Parcel(41), &x) != 42) return 3;
        if (copies != 1 || moves || deaths != 2 || live != 1) return 4;
        if (stacked(1, 2, 3, 4, 5, 6, x, 11L) != 73) return 5;
        if (scale(Scalar(2), x, 0.5) != 82.5) return 6;
        if (copies != 3 || deaths != 4 || live != 1) return 7;
        if (consume(static_cast<Parcel &&>(x), &x) != 41 || x.n != -1) return 8;
        if (moves != 1 || live != 1 || deaths != 5) return 9;
        if (Parcel(42).read() != 42) return 10;
        if (borrow(Parcel(42)) != 42) return 11;
        if (live != 1 || deaths != 7) return 12;
    }
    if (live || deaths != 8) return 13;
    {
        Envelope e = {{38}, 2};
        // Parameter destruction may be deferred to the end of this
        // full-expression. Observe post-call lifetime on the next line.
        int result = unpack(e);
        if (result != 42) return 14;
        if (e.p.n != 38) return 19;
        if (copies != 4) return 20;
        if (live != 1) return 21;
    }
    if (live || deaths != 10) return 15;
    if (unique_value(Fixed(42)) != 42) return 16;
    if (deaths != 11) return 17;
    auto get = [](Parcel p) { return p.n; };
    if (get(Parcel(42)) != 42) return 18;
    return live || deaths != 12;
}
