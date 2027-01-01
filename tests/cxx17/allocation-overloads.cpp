#include <new>

alignas(16) unsigned char area[256];
int allocated, released, errors, constructed, destroyed, failed, tags;
unsigned long requested;
struct Cell {
    int id;
    static void *operator new(unsigned long n) {
        ++allocated;
        requested = n;
        return area;
    }
    void operator delete(void *p, unsigned long n) noexcept {
        if (p != area || n != requested) ++errors;
        ++released;
    }
    void *operator new[](unsigned long n) {
        ++allocated;
        requested = n;
        return area;
    }
    void operator delete[](void *p, unsigned long n) noexcept {
        if (p != area || n != requested) ++errors;
        ++released;
    }
    Cell() : id(++constructed) { if (id == failed) throw id; }
    ~Cell() { destroyed = destroyed * 10 + id; }
};
int tag() { ++tags; return 42; }
struct Placed {
    int id;
    // Top-level const on this by-value parameter does not change the
    // placement signature used to find the matching delete[] below.
    void *operator new[](unsigned long n, const int t) noexcept {
        if (n > sizeof(area) || t != 42) ++errors;
        return area;
    }
    void operator delete[](void *p, int t) noexcept {
        if (p != area || t != 42) ++errors;
        ++released;
    }
    Placed() : id(++constructed) { if (id == failed) throw id; }
    ~Placed() { destroyed = destroyed * 10 + id; }
};
struct Absent {
    void *operator new(unsigned long) noexcept { return nullptr; }
    void *operator new[](unsigned long) noexcept { return nullptr; }
    Absent(int i = 0) { ++constructed; }
    ~Absent() { ++destroyed; }
};

class GlobalOnly {
    void operator delete(void *);
    void operator delete[](void *);
public:
    int value;
};

int main() {
    GlobalOnly *one = ::new GlobalOnly;
    GlobalOnly *row = ::new GlobalOnly[2];
    one->value = 42;
    row[1].value = one->value;
    if (row[1].value != 42) return 13;
    ::delete one;
    ::delete[] row;
    Cell *single = new Cell;
    if ((void *)single != area || requested != sizeof(Cell) || single->id != 1) return 1;
    delete single;
    if (allocated != 1 || released != 1 || destroyed != 1 || errors) return 2;
    constructed = destroyed = 0;
    int count = 2;
    Cell *group = new Cell[++count];
    if (count != 3 || constructed != 3 || group[2].id != 3) return 3;
    delete[] group;
    if (allocated != 2 || released != 2 || destroyed != 321 || errors) return 4;
    constructed = destroyed = 0;
    failed = 3;
    try { new Cell[4]; return 5; }
    catch (int i) { if (i != 3 || released != 3 || destroyed != 21 || errors) return 6; }
    constructed = destroyed = 0;
    try { new(tag()) Placed[4]; return 7; }
    catch (int i) { if (i != 3 || tags != 1 || released != 4 || destroyed != 21 || errors) return 8; }
    constructed = destroyed = failed = 0;
    int side = 0;
    if (new Absent(++side) || new Absent[2] || side || constructed || destroyed) return 9;
    Cell *bypass = ::new Cell;
    ::delete bypass;
    if (allocated != 3 || released != 4 || destroyed != 1 || errors) return 10;
    int *value = new(std::nothrow) int(42);
    if (!value || *value != 42) return 11;
    delete value;
    int *many = new(std::nothrow) int[3]{42};
    if (!many || many[0] != 42 || many[2]) return 12;
    delete[] many;
    void *raw = ::operator new(32);
    ::operator delete(raw);
    return errors;
}
