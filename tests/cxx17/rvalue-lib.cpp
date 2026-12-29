#include "rvalue.h"
int pick(int &) { return 1; }
int pick(const int &) { return 2; }
int pick(int &&) { return 3; }
int pick(const int &&) { return 4; }
int combine_refs(int &x, int &&y, int &&z) { return x + y + z; }
int &&transfer(int &n) { return static_cast<int &&>(n); }
int take(Cell &&cell) {
    int n = cell.value;
    cell.value = 0;
    return n;
}
