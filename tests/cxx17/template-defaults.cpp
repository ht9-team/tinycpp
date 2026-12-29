#include <type_traits>

template<class T = int, class U = T> struct Duo {
    T first;
    U second;
};
template<class T = long, unsigned N = sizeof(T)> struct Storage {
    T data[N];
};
template<class T, typename U = typename T::value_type> struct From {
    using type = U;
};
template<class T = short, class U = Duo<T, T>> using Wrap = U;
template<class T = int, T N = 42> struct Integral {
    static constexpr T value = N;
};
template<class T, class U = T *> struct Forward;
template<class X = int, class Y> struct Forward {
    using type = Y;
};
template<class = int> struct Choice { static constexpr int id = 0; };
template<> struct Choice<> { static constexpr int id = 1; };
template<auto N = 42L> constexpr auto constant = N;
template<int N = 21> constexpr int twice() { return 2 * N; }
template<class T = long> constexpr int width(T value = 0) { return sizeof(value); }
template<class T, int N = sizeof(T)> constexpr int size_of(T) { return N; }
template<class T = int, class U> constexpr int mixed(U) { return sizeof(T) * 10 + sizeof(U); }
template<class T = int, class... Rest> struct Pack { static constexpr int count = sizeof...(Rest); };
struct Item { using value_type = long; };

static_assert(std::is_same_v<Duo<>, Duo<int, int>>);
static_assert(std::is_same_v<Duo<short>, Duo<short, short>>);
static_assert(!std::is_same_v<Duo<short>, Duo<short, long>>);
static_assert(std::is_same_v<Wrap<>, Duo<short>>);
static_assert(std::is_same_v<Wrap<long>, Duo<long, long>>);
static_assert(std::is_same_v<Forward<>::type, int *>);
static_assert(std::is_same_v<Forward<char>::type, char *>);
static_assert(std::is_same_v<From<Item>::type, long>);
static_assert(std::is_same_v<From<int, char>::type, char>);
static_assert(sizeof(Storage<>) == 64 && sizeof(Storage<short>) == 4);
static_assert(sizeof(Storage<char, 42>) == 42);
static_assert(Choice<int>::id == 1 && Choice<>::id == 1 && Choice<long>::id == 0);
static_assert(Integral<>::value == 42 && Integral<short>::value == 42);
static_assert(sizeof(constant<>) == 8 && sizeof(constant<42>) == 4);
static_assert(twice() == 42 && twice<>() == 42 && twice<3>() == 6);
static_assert(width() == 8 && width<>(42) == 4 && width<long>(42) == 8);
static_assert(size_of(42L) == 8 && size_of<int, 42>(0) == 42);
static_assert(mixed(short(1)) == 42);
static_assert(Pack<>::count == 0 && Pack<int, char, long>::count == 2);

int sum;
template<class T, class... Rest> void accumulate(T n, Rest... rest) {
    sum += n;
    if constexpr (sizeof...(rest) != 0) accumulate(rest...);
}
int main() {
    Duo<> pair{19, 23};
    if (pair.first + pair.second != 42) return 1;
    if (&constant<> != &constant<42L>) return 2;
    accumulate(10, 11L, 21);
    return sum != 42;
}
