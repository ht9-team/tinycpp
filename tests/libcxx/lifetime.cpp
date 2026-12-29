#include <new>
int built, destroyed;
struct Item {
    int id;
    Item() { id = ++built; }
    ~Item() { destroyed = destroyed * 10 + id; }
};
int main() {
    Item *items = new Item[3];
    if (!items || built != 3 || items[1].id != 2) return 1;
    delete[] items;
    if (destroyed != 321) return 2;
    Item *one = new Item;
    if (!one || one->id != 4) return 3;
    delete one;
    Item *absent = nullptr;
    delete[] absent;
    return destroyed != 3214;
}
