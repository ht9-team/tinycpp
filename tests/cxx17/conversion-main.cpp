#include "conversion-abi.h"

int rank(NullResult) { return 1; }
int rank(void *) { return 2; }
int rank(long n) { return n; }
int rank(double n) { return n == 42.5 ? 3 : 0; }
int rank(int *p) { return *p; }
int check_null(void *p) { return p == nullptr; }

int main() {
    int count = 0;
    Missing missing{&count};
    if (!check_null(missing) || count != 1) return 1;
    if (rank(missing) != 1 || count != 2) return 2;
    int *p = missing;
    if (p || count != 3) return 3;
    Measure m{42};
    if (rank(m) != 42 || rank(Measure{42}) != 3) return 4;
    if (m.operator long() != 42 || Measure{42}.operator double() != 42.5) return 5;
    Address a{&m.n};
    if (rank(a) != 42 || !a || a.operator int *() != &m.n) return 6;
    const long &value = m;
    if (value != 42) return 7;
    return 0;
}
