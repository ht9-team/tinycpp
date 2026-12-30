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
