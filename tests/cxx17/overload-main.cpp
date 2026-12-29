#include "overload.h"
int main() {
    short small = 1;
    if (pick(1) != 1 || pick(1L) != 2 || pick(1LL) != 3 || pick(1U) != 4) return 1;
    if (pick('x') != 5 || pick(true) != 6 || pick() != 7 || pick(4, 5) != 9) return 2;
    if (pick(small) != 1 || pick(small == 1) != 6) return 3;
    int n = 4;
    const int c = 5;
    if (indirect(&n) != 1 || indirect(&c) != 2 || indirect(&small) != 3) return 4;
    if (read_ref(n) != 5 || n != 5 || read_ref(c) != 15 || read_ref(8) != 18) return 5;
    if (with_default(1) != 10 || with_default(1L) != 2) return 6;
    Choice first;
    Choice second(3);
    Choice third(4L);
    const Choice &view = second;
    if (first.value() != 1 || second.value() != 4 || third.value() != 7) return 7;
    if (view.value() != 14 || view.add(5) != 9 || view.add(5L) != 109) return 8;
    Cursor cursor{6};
    const Cursor &reader = cursor;
    if (cursor++ != 6 || cursor.value != 7 || (++cursor).value != 8) return 9;
    if (cursor-- != 8 || cursor.value != 7 || (--cursor).value != 6) return 10;
    cursor[0] = 20;
    if (reader(22) != 42 || cursor.operator++(3) != 23 || reader.operator()(1) != 22) return 11;
    return 0;
}
