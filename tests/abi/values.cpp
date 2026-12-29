#include "values.h"
long sum(Pair pair, Large large, Bytes bytes, int last) {
    ++pair.left;
    ++large.y;
    return pair.left + pair.right + large.x + large.y + large.z +
           bytes.a + bytes.b + bytes.c + last;
}
int spill(int a, int b, int c, int d, int e, Pair pair, int last, Large big) {
    return a + 2*b + 3*c + 4*d + 5*e + pair.left - pair.right + last + big.z;
}
