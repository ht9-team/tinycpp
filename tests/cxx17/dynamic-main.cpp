#include "dynamic.h"
int count;
Item *get(Item *item) { ++count; return item; }
bool consumer(Item *item) {
    const Item *p = item;
    const Branch *branch = dynamic_cast<const Branch *>(p);
    return branch && branch->id() == 3 && dynamic_cast<Last *>(item) == item &&
           dynamic_cast<Sibling *>(item) == nullptr && dynamic_cast<Other *>(item) == nullptr;
}
struct Left { int x; };
struct Right { int y; };
struct Both : Left, Right {};
int main() {
    Last last;
    Item *p = &last;
    if (as_branch(p) != &last || as_last(p) != &last || !cross_unit()) return 1;
    if (dynamic_cast<void *>(p) != &last || dynamic_cast<Last *>(get(p))->id() != 3 || count != 1) return 2;
    Sibling sibling;
    if (as_branch(&sibling) || as_last(&sibling)) return 3;
    Branch branch;
    if (as_branch(&branch) != &branch || as_last(&branch)) return 4;
    if (dynamic_cast<Sibling *>(get(&branch)) || count != 2) return 5;
    if (as_branch(nullptr) || as_last(nullptr)) return 6;
    Hidden hidden;
    if (dynamic_cast<Hidden *>(hidden.expose())) return 7;
    Both both;
    both.y = 42;
    if (dynamic_cast<Right *>(&both)->y != 42) return 8;
    static_assert(noexcept(dynamic_cast<Branch *>(p)));
    Diamond d;
    Branch *one = &d;
    Second *two = &d;
    Item *left = one;
    Item *right = two;
    if (cross(left) != two || cross(right) != two || complete(right) != &d) return 9;
    if (dynamic_cast<void *>(get(right)) != &d || count != 3) return 10;
    if (as_branch(right) != one || &side(*right) != static_cast<PlainSide *>(&d)) return 11;
    if (side(*left).data != 31 || &dynamic_cast<Branch &>(*right) != one) return 12;
    static_assert(!noexcept(dynamic_cast<Branch &>(*right)));
    static_assert(noexcept(dynamic_cast<Item &>(*one)));
    Branch &&moved = dynamic_cast<Branch &&>(*right);
    if (&moved != one) return 16;
    HiddenSide h;
    Branch *accessible = &h;
    if (cross(accessible) || as_branch(h.inside()) || dynamic_cast<HiddenSide *>(h.inside())) return 13;
    Crowded crowd;
    if (ambiguous(&crowd) || dynamic_cast<void *>(get(nullptr)) || count != 4) return 14;
    if (cross(nullptr) || complete(nullptr)) return 15;
    return 0;
}
