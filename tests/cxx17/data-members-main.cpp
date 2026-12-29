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
static_assert(std::is_trivial_v<Group> && std::is_trivial_v<Slot>);
static_assert(std::is_member_pointer_v<Slot> && std::is_member_object_pointer_v<Slot>);
struct Incomplete;
static_assert(std::is_member_object_pointer_v<int Incomplete::*>);
constexpr Point fixed{20, 22};
constexpr Slot choose(bool second) { return second ? &Point::y : &Point::x; }
constexpr int lookup(Slot part) { return Point{20, 22}.*part; }
static_assert(fixed.*x_slot == 20 && fixed.*choose(true) == 22);
static_assert(lookup(choose(false)) + lookup(y_slot) == 42);
template<auto M> struct Tag {};
static_assert(std::is_same_v<Tag<&Point::x>, Tag<x_slot>>);
static_assert(!std::is_same_v<Tag<&Point::x>, Tag<&Other::x>>);
static_assert(!std::is_same_v<Tag<&Point::x>, Tag<&Point::y>>);
template<int Point::*M = nullptr> int fetch(Point &p) {
    if constexpr (M) return p.*M;
    else return 0;
}
template<class C, int C::*M> int &field(C &p) { return p.*M; }
template<class T, T M> int read_slot(Point &p) { return p.*M; }
template<auto... M> int sum_slots(Point &p) { return (0 + ... + (p.*M)); }
template<class T, class... M> decltype(auto) project(T &p, M... parts) {
    return (p .* ... .* parts);
}
template<class... T> int follow(T... parts) { return (... ->* parts); }
int calls;
Point *visit(Point *p) { ++calls; return p; }
int main() {
    Point point{20, 22};
    if (fetch(point) || fetch<&Point::x>(point) != 20 || fetch<y_slot>(point) != 22) return 9;
    if (read_slot<Slot, &Point::x>(point) != 20 || sum_slots<x_slot, y_slot>(point) != 42) return 10;
    field<Point, &Point::y>(point) = 23;
    if (point.y != 23) return 11;
    point.y = 22;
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
