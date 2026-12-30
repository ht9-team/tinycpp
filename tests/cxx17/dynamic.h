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
