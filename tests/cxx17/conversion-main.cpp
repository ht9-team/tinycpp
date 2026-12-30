#include "conversion-abi.h"

int rank(NullResult) { return 1; }
int rank(void *) { return 2; }
int rank(long n) { return n; }
int rank(double n) { return n == 42.5 ? 3 : 0; }
int rank(int *p) { return *p; }
struct CustomIndex {
    int *p;
    operator int *() const { return p; }
    int operator[](int i) const { return i + 1; }
};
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
    int data[3] = {19, 20, 22};
    Address b{data};
    if (*b != 19 || b[1] != 20 || *(b + 2) != 22 || b == nullptr) return 8;
    b[0] = 42;
    if (data[0] != 42 || (+b) != data || (b + 2) - b != 2) return 9;
    CustomIndex custom{data};
    if (custom[0] != 1 || *custom != 42) return 10;
    return 0;
}
