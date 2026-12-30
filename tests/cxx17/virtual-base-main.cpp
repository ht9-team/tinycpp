#include "virtual-base.h"
#include <type_traits>
#include <typeinfo>

struct More : Join {
    long padding[3];
    More() : Root(53) {}
};
struct Plain { int value = 17; };
struct One : virtual Plain { int a = value + 1; };
struct Two : virtual Plain { int b = value + 2; };
struct Pair : One, Two {};
struct Abstract : virtual Root {
    Abstract() {}
    int id() override = 0;
};
struct Concrete : Abstract {
    Concrete() : Root(61) {}
    int id() override { return 6; }
};
static_assert(!std::is_polymorphic_v<Pair>);
static_assert(std::is_polymorphic_v<Join> && std::is_abstract_v<Abstract>);
static_assert(std::is_base_of_v<Plain, Pair>);

int main() {
    {
        Left single;
        if (single.data != 11 || single.left != 12 || arguments != 1 || events != 12) return 1;
        if (cross(&single)) return 2;
    }
    if (events != 1221) return 3;
    events = arguments = 0;
    Join *p = new Join;
    if (events != 1234 || arguments != 1 || p->data != 42) return 4;
    if (p->left != 43 || p->right != 44) return 5;
    Root *a = from_left(p);
    Root *b = from_right(p);
    if (a != b || (Root *)p != a || observe(a) != 4) return 6;
    if (cross(p) != static_cast<Right *>(p) || dynamic_cast<Join *>(a) != p) return 7;
    if (&dynamic_cast<Right &>(*b) != static_cast<Right *>(p)) return 8;
    if (dynamic_cast<void *>(b) != p || typeid(*a) != typeid(Join)) return 9;
    if (a->identity(true) != a || b->identity(false) || &b->ref() != a) return 10;
    if (p->identity(true) != p || &p->ref() != p) return 11;
    delete b;
    if (events != 12344321 || arguments != 1) return 12;
    if (from_left(nullptr) || from_right(nullptr) || cross(nullptr)) return 13;
    events = 0;
    {
        More more;
        Root *r = from_right(&more);
        if (r != from_left(&more) || r->data != 53 || more.right != 55) return 14;
        if (r->identity(true) != r || typeid(*r) != typeid(More)) return 15;
    }
    if (arguments != 1 || events != 12344321) return 16;
    Pair first;
    if (first.a != 18 || first.b != 19) return 17;
    first.value = 42;
    Pair copy = first;
    if (copy.value != 42 || &copy.value == &first.value) return 18;
    copy.value = 7;
    first = copy;
    if (first.value != 7 || first.a != 18) return 19;
    events = 0;
    Concrete last;
    if (last.data != 61 || observe(&last) != 6) return 20;
    return 0;
}
