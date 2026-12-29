#include "operators.h"
Number counter{2};
int trace;
Number &left() { trace = trace * 10 + 1; return counter; }
int right() { trace = trace * 10 + 2; return 3; }

int main() {
    Number a{9};
    const Number b{4};
    if (+a != 9 || -b != -4 || ~a != ~9 || !a || !(!Number{})) return 1;
    if (a + 3 != 12 || 3 + a != 22 || Number{9} + 3 != 112) return 2;
    if (operator+(a, 3) != 12 || a.operator*(3) != 27 || b * 2 != 8) return 3;
    if ((a - b).value != 5 || !(b == Number{4})) return 4;
    if (a++ != 9 || (++a).value != 11) return 5;
    *a = 7;
    Wrapper w{{&a}};
    if (w->value != 7 || &(a += 4) != &a || w->value != 11) return 6;
    left() += right();
    if (trace != 21 || counter.value != 5) return 7;
    trace = 0;
    left().operator+=(right());
    if (trace != 12 || counter.value != 8) return 8;
    trace = 0;
    if ((left() << right()) != 64 || trace != 12) return 9;
    trace = 0;
    left() = right();
    if (trace != 21 || counter.value != 3) return 10;
    return 0;
}
