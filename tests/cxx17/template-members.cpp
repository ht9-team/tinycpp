#include <type_traits>
template<class T> struct Item { using value_type = T; };
template<class T, template<class> class Op> struct Access {
    using type = Op<T>;
};
template<class T, template<class> class Op>
using AccessType = typename Access<T, Op>::type;
struct Direct {
    template<class T> using View = typename T::value_type;
};
struct Indirect {
    template<class T> using View = typename T::value_type *;
};
template<class T> struct Provider : Indirect {
    using pointer = AccessType<T, View>;
};
using Number = Item<int>;
using A = Access<Number, Direct::View>;
using B = Access<Number, Indirect::View>;
static_assert(!std::is_same_v<A, B>);
static_assert(std::is_same_v<A::type, int>);
static_assert(std::is_same_v<B::type, int *>);
static_assert(std::is_same_v<Provider<Number>::pointer, int *>);

template<class T> struct Read : Direct {
    template<class U> using Input = AccessType<U, View>;
    static int get(Input<T> n) { return n; }
};
int main() {
    A::type value = 41;
    Provider<Number>::pointer p = &value;
    B::type q = p;
    ++*q;
    return Read<Number>::get(value) != 42;
}
