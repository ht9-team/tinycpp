#include "unions.h"
Number to_real(Number n) {
    int i = n.integer;
    n.real = i + 0.5;
    return n;
}
Real scale(Real r) {
    r.d *= 2;
    return r;
}
Block translate(Block b) {
    b.point.x += 2;
    b.point.y -= 2;
    return b;
}
void replace(Bits &b) {
    int n = b.a;
    b.b = -n;
}

static Coordinates data{10, 17};
// This function sees only the declarations, even in the defining unit.
long sum_shared() { return Shared::left + Shared::right; }
long &shared_alias = data.y;
long &Shared::left = data.x;
long &Shared::right{data.y};
const long &Shared::view = data.y;
Coordinates &shared_coordinates() { return data; }
