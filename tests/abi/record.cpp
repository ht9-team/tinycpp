#include "record.h"
Cell root;
int numbers[4];

int sum(int *values, int n) {
    int total = 0;
    while (n-- > 0) total += *values++;
    return total;
}

Cell *advance(Cell *p, int distance) {
    while (distance-- && p) p = p->next;
    return p;
}

int distance(int *first, int *last) {
    return last - first;
}

extern "C" int inspect(char a, int b, int c, int d, char e, int f, Cell *cell) {
    return a + b + c + d + e + f + cell->value;
}
