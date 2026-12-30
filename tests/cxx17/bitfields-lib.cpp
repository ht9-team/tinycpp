#include "bitfields.h"
Flags initial = {5, -7, 2748, true, 111, 37};
Flags revise(Flags f) {
    f.a += 2;
    f.b -= 4;
    f.c ^= 255;
    f.ok = !f.ok;
    f.d >>= 1;
    ++f.tail;
    return f;
}
Wide adjust(Wide w) {
    w.high += 7;
    ++w.low;
    return w;
}
int mixed(const Mixed &m) {
    return m.a == 5 && m.b == 1823 && m.c == 23 && m.tail == 9;
}
void split(Split &s) {
    s.b = s.a / 100000000;
    s.c = -123456;
}
void update_extra(ExtraBits &e) {
    e.small += e.tag;
    e.large += e.tail;
    ++e.end;
}
