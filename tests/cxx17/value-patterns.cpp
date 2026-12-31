#include <type_traits>

template<auto...> struct Sum;
template<auto X> struct Sum<X> { static constexpr long value = X; };
template<auto A, auto B, auto... Rest> struct Sum<A, B, Rest...>;
template<auto X, auto Y, auto... Tail> struct Sum<X, Y, Tail...> {
    static constexpr long value = X + Y + Sum<Tail...>::value;
    static constexpr int remaining = sizeof...(Tail);
};
template<auto... X> struct Sum { static constexpr long value = 0; };
static_assert(Sum<>::value == 0 && Sum<42>::value == 42);
static_assert(Sum<19, 23L>::value == 42 && Sum<19, 23L>::remaining == 0);
static_assert(Sum<4, 5u, 6, 7L, 20>::value == 42 && Sum<4, 5u, 6, 7L, 20>::remaining == 3);

template<auto... X> struct Format { static constexpr int kind = 0; };
template<int N, auto Dim, auto... Dims> struct Format<N, Dim, Dims...> {
    using dimension = decltype(Dim);
    static constexpr int kind = 1;
    static long measure() { return N * Dim + Sum<Dims...>::value; }
};
static_assert(Format<1>::kind == 0);
static_assert(Format<1, 2L>::kind == 1);
static_assert(std::is_same_v<Format<1, 2L>::dimension, long>);

template<int...> struct Size { static constexpr int n = 0; };
template<int X, int... T> struct Size<X, T...> { static constexpr int n = 1; };
template<int X, int Y, int... T> struct Size<X, Y, T...> { static constexpr int n = 2; };
template<int X, int Y, int Z> struct Size<X, Y, Z> { static constexpr int n = 3; };
template<> struct Size<1, 2> { static constexpr int n = 42; };
static_assert(Size<1>::n == 1 && Size<2, 3>::n == 2 && Size<1, 2>::n == 42);
static_assert(Size<2, 3, 4>::n == 3 && Size<2, 3, 4, 5>::n == 2);

template<auto... X> int arity(Sum<X...>) { return sizeof...(X); }
int main() {
    if (Format<6, 7>::measure() != 42 || Format<4, 5, 2, 20>::measure() != 42) return 1;
    if (arity(Sum<2, 3L, 4>{}) != 3) return 2;
    if (arity(Sum<>{}) != 0) return 3;
    // Clang may deduce the int slot from a long. Keep this probe last so
    // the harness can report the difference after all common checks.
    if (Format<1L, 2>::kind == 1) return 77;
    return Format<1L, 2>::kind != 0;
}
