#include <type_traits>

template<class T> struct Cell { T value; };
template<class T> struct Pair { T left, right; };
template<class T> using Identity = T;
template<class T> using Handle = T *;
template<class T, template<class> class Model = Cell> struct Box;
template<class X, template<class> typename Field> struct Box {
    using type = Field<X>;
    Field<X> field;
    int width() const;
    template<class Y> int extra() const { return sizeof(Field<Y>); }
    int delayed() const { return []() { return sizeof(Field<X>); }(); }
};
template<class T, template<class> class C>
int Box<T, C>::width() const { return sizeof(C<T>); }

template<template<class> class F, class T> using Apply = F<T>;
template<class T, template<class> class F> using Forward = Apply<F, T>;
template<template<class> class F = Cell> struct Factory {
    template<class T> using Make = F<T>;
};
template<class T, template<class> class> using Ignore = T;
template<class T> using Missing = typename T::missing;
static_assert(std::is_same_v<Ignore<int, Missing>, int>);
static_assert(std::is_same_v<Forward<long, Handle>, long *>);
static_assert(std::is_same_v<Factory<>::Make<int>, Cell<int>>);
static_assert(std::is_same_v<Factory<Pair>::Make<int>, Pair<int>>);
static_assert(std::is_same_v<Box<int>, Box<int, Cell>>);
static_assert(!std::is_same_v<Box<int>, Box<int, Identity>>);
static_assert(std::is_same_v<Box<int, Identity>::type, int>);

int main() {
    Box<int> a{{42}};
    Box<int, Pair> b{{19, 23}};
    Box<int, Identity> c{42};
    if (a.field.value != b.field.left + b.field.right || c.field != 42) return 1;
    if (a.width() != 4 || b.width() != 8 || b.delayed() != 8) return 2;
    if (b.extra<long>() != 16 || a.extra<long>() != 8 || c.extra<int>() != 4) return 3;
    return 0;
}
