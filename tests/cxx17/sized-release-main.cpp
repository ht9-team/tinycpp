#include "sized-release.h"

struct Item {
    int value;
    ~Item() { trace = trace * 10 + value; }
};
struct alignas(64) WideItem {
    int value;
    ~WideItem() { trace = trace * 10 + value; }
};

bool finished(int count, int order) {
    return !pending && !errors && allocations == count && releases == count &&
           trace == order && release_trace == order;
}

int main() {
    int *i = new int(42);
    if (*i != 42 || requested != sizeof(int) || boundary || array_request) return 1;
    delete i;
    if (!finished(1, 0)) return 2;

    WideItem *one = new WideItem;
    if (requested != sizeof(WideItem) || boundary != 64 || array_request) return 3;
    one->value = 4;
    delete one;
    if (!finished(2, 4)) return 4;

    // Array cookies differ between implementations. Compare the raw
    // request and release directly and require room for all elements.
    trace = 0;
    Item *many = new Item[3];
    if (requested < 3 * sizeof(Item) || boundary || !array_request) return 5;
    for (int j = 0; j < 3; ++j) many[j].value = j + 1;
    delete[] many;
    if (!finished(3, 321)) return 6;

    trace = 0;
    WideItem *wide = new WideItem[2];
    if (requested < 2 * sizeof(WideItem) || boundary != 64 || !array_request ||
        reinterpret_cast<Size>(wide) % 64) return 7;
    wide[0].value = 5;
    wide[1].value = 6;
    delete[] wide;
    if (!finished(4, 65)) return 8;

    trace = 0;
    Secondary *view = make_secondary();
    if ((void *)view == pending || requested <= sizeof(Secondary) || boundary || array_request)
        return 9;
    delete view;
    if (!finished(5, 321)) return 10;

    trace = 0;
    Size bytes = 37;
    Alignment tag = static_cast<Alignment>(128);
    void *p = ::operator new(bytes);
    ::operator delete(p, bytes);
    if (!finished(6, 0) || array_request || boundary || requested != bytes) return 11;
    p = ::operator new[](bytes);
    ::operator delete[](p, bytes);
    if (!finished(7, 0) || !array_request || boundary || requested != bytes) return 12;
    p = ::operator new(bytes, tag);
    ::operator delete(p, bytes, tag);
    if (!finished(8, 0) || array_request || boundary != 128 || requested != bytes) return 13;
    p = ::operator new[](bytes, tag);
    ::operator delete[](p, bytes, tag);
    if (!finished(9, 0) || !array_request || boundary != 128 || requested != bytes) return 14;
    return 0;
}
