#include <type_traits>

template<class T, int N> struct Outer {
private:
    using element = T;
    template<class U> struct Hidden { using type = U; };
public:
    template<class U = T> struct Item {
        element x;
        U y;
        static constexpr int extent = N;
        template<class V> struct Pair { U first; V second; };
        template<class V> using selected = typename Hidden<V>::type;
        int sum() const { return x + y + N; }
    };
    template<class U> using Rebind = Item<U>;
    template<class U> using Reference = U &;
    using Default = Item<>;
};
template<class O> using Dependent = typename O::template Rebind<long>;
template<class T> struct Item { int other; };
struct Base {
    template<class T> struct Item { static constexpr int tag = 1; };
    template<class T> struct Item<T *> { static constexpr int tag = 2; };
};
struct Derived : Base {};
struct Other {
    template<class T> struct Item { static constexpr int tag = 3; };
};

int value = 40;
int *ptr = &value;
template<int N> struct Select {
    template<auto> struct Path;
    template<auto **P> struct Path<P> {
        static int load() { return **P + N; }
        using type = decltype(P);
    };
    template<auto *P> struct Path<P> {
        static int load() { return *P + N; }
        using type = decltype(P);
    };
};
template<auto *P> int read() { return *P; }
using O = Outer<int, 2>;
using A = O::Item<long>;
using B = Outer<int, 3>::Item<long>;
using C = Outer<long, 2>::Item<long>;
using Pair = A::Pair<short>;
static_assert(std::is_same_v<A, Dependent<O>>);
static_assert(std::is_same_v<O::Default, O::Item<int>>);
static_assert(std::is_same_v<A::selected<int>, int>);
static_assert(std::is_same_v<O::Reference<int>, int &>);
static_assert(!std::is_same_v<A, B> && !std::is_same_v<A, C>);
static_assert(!std::is_same_v<Other::Item<int>, Item<int>>);
static_assert(Derived::Item<char>::tag == 1 && Base::Item<char *>::tag == 2);
static_assert(Other::Item<char>::tag == 3);
static_assert(A::extent == 2 && B::extent == 3);
static_assert(std::is_same_v<Select<2>::Path<&value>::type, int *>);
static_assert(std::is_same_v<Select<2>::Path<&ptr>::type, int **>);
int main() {
    A a{19, 21};
    B b{19, 21};
    O::Rebind<short> c{20, 20};
    Pair pair{35, 7};
    O::Reference<int> r = value;
    if (a.sum() != 42 || b.sum() != 43 || c.sum() != 42) return 1;
    if (pair.first + pair.second != 42 || Select<2>::Path<&ptr>::load() != 42) return 2;
    if (Select<1>::Path<&value>::load() != 41) return 3;
    r += 2;
    return read<&value>() != 42;
}
