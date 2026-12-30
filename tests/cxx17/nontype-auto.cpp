#include <type_traits>

template<long N> struct Number {};
template<auto V> struct Value {};
template<class> struct Extract;
template<class T, T N> struct Extract<Number<N>> {
    using type = T;
    static constexpr T value = N;
};
template<class T, T N> struct Extract<Value<N>> {
    using type = T;
    static constexpr T value = N;
};
template<class T, T N> struct Extract<int[N]> {
    using type = T;
    static constexpr T value = N;
};
template<auto...> struct One;
template<auto V> struct One<V> { static constexpr auto value = V; };
template<auto V> constexpr decltype(V) read_value() { return V; }
template<int N> decltype(42) read_fixed() { return N; }
constexpr int answer = 42;
template<decltype(auto) V> decltype(V)& access();
struct Options { inline static auto flag = 3u; };
using Row = int[3];
using RowRef = int (&)[3];
static_assert(std::is_same_v<Extract<Number<2>>::type, long>);
static_assert(std::is_same_v<Extract<Value<2>>::type, int>);
static_assert(std::is_same_v<Extract<Value<2u>>::type, unsigned>);
static_assert(std::is_same_v<Extract<Value<'a'>>::type, char>);
static_assert(std::is_same_v<Extract<Value<true>>::type, bool>);
static_assert(std::is_same_v<Extract<int[42]>::type, decltype(sizeof 0)>);
static_assert(std::is_same_v<decltype(access<answer>()), int&>);
static_assert(std::is_same_v<decltype(read_value<7u>()), unsigned>);
static_assert(Extract<Row>::value == 3 && Extract<int[42]>::value == 42);
static_assert(Extract<Number<-2>>::value == -2);
static_assert(One<42u>::value == 42 && One<'a'>::value == 'a');
template<auto I, decltype(I) X> int add_bound(Value<X>) { return I + X; }
template<auto I, decltype(I) X = I> struct Pair {
    static constexpr auto sum = I + X;
};
template<class T, T N> int width(const Value<N> &) { return sizeof(T); }
template<auto N> int equal_values(Value<N>, Value<N>) { return N; }
template<long N> int select(Number<N> *) { return N; }
template<class T> int select(T *) { return -1; }
struct Index { using type = long; };
template<class T = Index, typename T::type M> int from_alias(Number<M>);
int initial = from_alias(Number<42>{});
template<class U, typename U::type V> int from_alias(Number<V>) { return V; }
static_assert(Pair<21>::sum == 42 && Pair<40L, 2>::sum == 42);
int main() {
    Number<42> number;
    if (add_bound<2>(Value<40>{}) != 42 || add_bound<1L, 41>(Value<41L>{}) != 42) return 2;
    if (width(Value<1u>{}) != sizeof(unsigned) || width(Value<1L>{}) != sizeof(long)) return 3;
    if (equal_values(Value<42>{}, Value<42>{}) != 42 || select(&number) != 42) return 4;
    if (initial != 42 || from_alias<Index>(Number<21>{}) != 21) return 5;
    Options::flag += 1;
    if (Options::flag != 4u) return 1;
    Row data = {3, 4, 5};
    RowRef row = data;
    row[1] = read_value<21>() + read_fixed<21>();
    return data[1] != Extract<Value<42>>::value;
}
