#include "rvalue.h"
int Cell::read() & { return value + 1; }
int Cell::read() const & { return value + 2; }
int Cell::read() && noexcept { return value + 3; }
int Cell::read() const && { return value + 4; }
int Cell::fallback() const & { return value; }
int Cell::named() && {
    Cell *&&self = this;
    return self == this ? read() : 0;
}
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
