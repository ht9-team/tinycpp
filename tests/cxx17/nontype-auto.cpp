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
int main() {
    Options::flag += 1;
    if (Options::flag != 4u) return 1;
    Row data = {3, 4, 5};
    RowRef row = data;
    row[1] = read_value<21>() + read_fixed<21>();
    return data[1] != Extract<Value<42>>::value;
}
