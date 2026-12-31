#include <new>

using Size = std::size_t;
using Align = std::align_val_t;
static_assert(sizeof(Align) == sizeof(Size));

struct alignas(64) Line { int value; };
bool aligned(const void *p, Size boundary) {
    return p && reinterpret_cast<Size>(p) % boundary == 0;
}

// Count class-specific calls only. The implementation may elide calls
// to replaceable global allocation functions.
alignas(128) unsigned char area[1024];
int allocated, released, errors, refused;
int constructed, destroyed, fail_at;
Size requested;

// Retry without the alignment argument when the class hides global new.
struct alignas(64) Legacy {
    int value;
    void *operator new(Size n) {
        if (n != sizeof(Legacy)) ++errors;
        ++allocated;
        return area;
    }
    void operator delete(void *p) noexcept {
        if (p != area) ++errors;
        ++released;
    }
};

struct alignas(128) Record {
    int id;
    Record() : id(++constructed) { if (id == fail_at) throw id; }
    ~Record() { destroyed = destroyed * 10 + id; }

    void *operator new(Size) { ++errors; return area; }
    void operator delete(void *) noexcept { ++errors; }
    void *operator new(Size n, Align a) {
        if (n != sizeof(Record) || static_cast<Size>(a) != 128) ++errors;
        ++allocated;
        return area;
    }
    void operator delete(void *p, Align a) noexcept {
        if (p != area || static_cast<Size>(a) != 128) ++errors;
        ++released;
    }
    void *operator new(Size n, Align a, const std::nothrow_t &) noexcept {
        if (n != sizeof(Record) || static_cast<Size>(a) != 128) ++errors;
        ++refused;
        return nullptr;
    }
    void *operator new[](Size n, Align a) {
        if (n > sizeof(area)) throw 99;
        if (static_cast<Size>(a) != 128) ++errors;
        requested = n;
        ++allocated;
        return area;
    }
#ifdef UNSIZED_ARRAY_CONTROL
    void operator delete[](void *p, Align a) noexcept {
        if (p != area || static_cast<Size>(a) != 128) ++errors;
#else
    void operator delete[](void *p, Size n, Align a) noexcept {
        // Compare with the original allocation, including any array overhead.
        if (p != area || n != requested || static_cast<Size>(a) != 128) ++errors;
#endif
        ++released;
    }
};

int main() {
    Align tag = static_cast<Align>(128);
    void *raw = ::operator new(37, tag);
    if (!aligned(raw, 128)) return 17;
    ::operator delete(raw, tag);
    Line *one = new Line{42};
    if (!aligned(one, 64) || one->value != 42) return 1;
    delete one;
    Line *row = new Line[3]();
    if (!aligned(row, 64) || !aligned(&row[2], 64) || row[2].value) return 2;
    delete[] row;
    one = new (std::nothrow) Line{19};
    row = new (std::nothrow) Line[2]();
    if (!aligned(one, 64) || !aligned(row, 64) || one->value != 19 || row[1].value) return 3;
    delete one;
    delete[] row;

    void *site = area;
    one = new (site) Line{23};
    if (one != site || one->value != 23) return 4;
    row = new (site) Line[2]();
    if (row != site || row[0].value || row[1].value) return 5;

    Legacy *legacy = new Legacy{42};
    if (legacy != site || legacy->value != 42) return 6;
    delete legacy;
    if (allocated != 1 || released != 1 || errors) return 7;
    if (new (std::nothrow) Record || refused != 1 || constructed) return 8;
    Record *item = new Record;
    if (item != site || item->id != 1) return 9;
    delete item;
    if (allocated != 2 || released != 2 || destroyed != 1 || errors) return 10;

    constructed = destroyed = 0;
    Record *items = new Record[3];
    if (!aligned(items, 128) || requested < 3 * sizeof(Record) || items[2].id != 3) return 11;
    delete[] items;
    if (allocated != 3 || released != 3 || destroyed != 321 || errors) return 12;
    constructed = destroyed = 0;
    fail_at = 3;
    try { new Record[4]; return 13; }
    catch (int n) {
        if (n != 3 || allocated != 4 || destroyed != 21) return 14;
        if (errors) return 18;
        if (released == 3) return 19; // No call to the matching array delete.
        if (released != 4) return 20;
    }
    constructed = destroyed = 0;
    fail_at = 1;
    try { new Record; return 15; }
    catch (int n) {
        if (n != 1 || allocated != 5 || released != 5 || destroyed || errors) return 16;
    }
    return 0;
}
