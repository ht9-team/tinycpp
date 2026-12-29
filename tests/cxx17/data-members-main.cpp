#include "data-members.h"
#include <type_traits>
struct Prefix { long prefix; };
struct Derived : Prefix, Point {};
struct Pair { Point inner; };
struct Other { int x; };
struct Group { Slot first; Slot second; };
constexpr auto x_slot = &Point::x;
constexpr Slot y_slot = &Point::y;
static_assert(sizeof(Slot) == 8);
static_assert(std::is_same_v<Slot, decltype(&Point::x)>);
static_assert(!std::is_same_v<Slot, int Other::*>);
static_assert(!std::is_pointer_v<Slot>);
static_assert(x_slot != y_slot && x_slot != nullptr);
template<class T, class... M> decltype(auto) project(T &p, M... parts) {
    return (p .* ... .* parts);
}
template<class... T> int follow(T... parts) { return (... ->* parts); }
int calls;
Point *visit(Point *p) { ++calls; return p; }
int main() {
    Point point{20, 22};
    Slot empty{};
    if (initial != nullptr || empty || !missing(nullptr) || missing(x_slot)) return 1;
    Slot a = select_slot(0), b = select_slot(1);
    if (a != &Point::x || b != &Point::y || total(point, a, b) != 42) return 2;
    put_point(&point, b, 42);
    if (point.y != 42 || read_point(point, a) != 20) return 3;
    visit(&point)->*a += 22;
    if (calls != 1 || point.x != 42 || follow(&point, b) != 42) return 4;
    int &r = point.*a;
    r = 43;
    if (point.x != 43 || &(point.*a) != &point.x) return 5;
    Pair pair{{10, 20}};
    project(pair, &Pair::inner, &Point::y) = 42;
    if (pair.inner.y != 42) return 6;
    Derived d;
    d.prefix = 99;
    d.*a = 42;
    if (d.x != 42 || d.prefix != 99) return 7;
    Group group{&Point::x};
    if (!group.first || group.second != nullptr) return 8;
    a = nullptr;
    return a != nullptr || !b;
}
