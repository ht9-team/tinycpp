using NullResult = decltype(nullptr);
struct Missing {
    int *calls;
    operator NullResult() const;
};
struct Measure {
    int n;
    operator long() const &;
    operator double() &&;
};
struct Address {
    int *p;
    operator int *() const;
};
using MutableInt = int &;
struct Cell {
    int n;
    operator MutableInt() &;
    operator const int &() const &;
};
struct MovableCell {
    int *p;
    operator int &&() &&;
};
struct Item { int n; };
struct View {
    Item *item;
    operator Item &() const;
};
struct ItemSource {
    int n;
    operator Item() const;
};
