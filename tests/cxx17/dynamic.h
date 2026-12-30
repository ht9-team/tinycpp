#pragma once
struct Item {
    virtual int id() const { return 1; }
};
struct Branch : Item {
    int id() const override { return 2; }
};
struct Last : Branch {
    int id() const override { return 3; }
};
struct Sibling : Item {};
struct Other {};
struct Hidden : private Item {
    Item *expose() { return this; }
};
Branch *as_branch(Item *item);
Last *as_last(Item *item);
bool cross_unit();
bool consumer(Item *item);

struct PlainSide { int data = 31; };
struct Second : Item {};
struct Diamond : Branch, Second, PlainSide {};
struct HiddenSide : Branch, private Second {
    Second *inside() { return this; }
};
struct Observer { virtual int get() const { return 42; } };
struct Crowded : Observer, Diamond {};
Second *cross(Item *p);
Diamond *complete(Item *p);
Item *ambiguous(Observer *p);
PlainSide &side(Item &p);
