#include <new>
int built, destroyed;
struct Item {
    int id;
    Item() { id = ++built; }
    ~Item() { destroyed = destroyed * 10 + id; }
};
struct Defaulted { int number = 42; int &link = number; };
int main() {
    Defaulted *values = new Defaulted[3];
    if (!values || values[2].number != 42 || &values[1].link != &values[1].number) return 4;
    ++values[1].link;
    if (values[0].number != 42 || values[1].number != 43) return 5;
    delete[] values;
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
