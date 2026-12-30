// The exception types and the allocator must work without any system header.
#include "exception-allocation.h"
int attempts, stopped, destroyed, live, ready;

Item::Item() : id(++attempts) {
    if (id == stopped) throw 42;
    ++live;
}
Item::~Item() { destroyed = destroyed * 10 + id; --live; }

void make_grid(int rows) {
    auto p = new Item[rows][2];
    ready = live;
    delete[] p;
}
void make_one() {
    Item *p = new Item;
    delete p;
}
struct Holder {
    Holder(Item *) { ++ready; }
};
void nested_failure() {
    Holder *outer = new Holder(new Item);
    delete outer;
}
void make_invalid(int count) {
    int *p = new int[count]{++ready, ++ready};
    delete[] p;
}
