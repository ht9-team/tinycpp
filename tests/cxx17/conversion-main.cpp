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

int edit(int &n) { return ++n; }
int edit(const int &n) { return -n; }
int take(int &&n) { return ++n; }
int take(const int &) { return -1; }
struct Either {
    operator int &() const { return *p; }
    operator long &() const { return *q; }
    int *p;
    long *q;
};
int select_ref(int &n, int) { return n; }
int select_ref(long &, long) { return -1; }
int &borrow(Cell &c) { return c; }
void update(Item &i) { ++i.n; }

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
    Cell cell{39};
    int &ref = cell;
    if (&ref != &cell.n || &borrow(cell) != &ref) return 11;
    ref = 40;
    if (edit(cell) != 41 || cell.n != 41) return 12;
    const Cell &fixed = cell;
    const int &read = fixed;
    if (&read != &ref || edit(fixed) != -41) return 13;
    MovableCell movable{&ref};
    if (take(static_cast<MovableCell &&>(movable)) != 42 || read != 42) return 14;
    if (&cell.operator int &() != &ref || &fixed.operator const int &() != &read) return 15;
    Item item{41};
    View view{&item};
    Item &alias = view;
    update(view);
    if (&alias != &item || alias.n != 42) return 16;
    long other = 7;
    Either either{&ref, &other};
    if (select_ref(either, 1) != 42) return 17;
    ItemSource source{42};
    Item converted = source;
    if (converted.n != 42 || source.operator Item().n != 42) return 18;
    return 0;
}
