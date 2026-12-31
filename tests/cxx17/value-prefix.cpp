#include <type_traits>

// Keep each declared conversion, even when a single expansion supplies
// both fixed positions and the tail.
template<int, auto, long, auto...> struct Channels;
template<int Base, auto Scale, long Bias, auto... Inputs> struct Channels {
    using scale_type = decltype(Scale);
    using bias_type = decltype(Bias);
    static constexpr int count = sizeof...(Inputs);
    static constexpr long total = Base + Scale * Bias + (0L + ... + Inputs);
    static int serial() { static int n; return ++n; }
};
template<auto... V> using From = Channels<V...>;
template<auto A, auto B, auto C, auto... D> using Direct = Channels<A, B, C, D...>;
using Simple = From<2, 4, 10>;
using Mixed = From<1u, 2L, 3, 4, 30L, true>;
static_assert(Simple::count == 0 && Simple::total == 42);
static_assert(Mixed::count == 3 && Mixed::total == 42);
static_assert(std::is_same_v<Mixed::scale_type, long>);
static_assert(std::is_same_v<Simple::bias_type, long>);
static_assert(std::is_same_v<Simple, Direct<2L, 4, 10u>>);
static_assert(!std::is_same_v<Simple, Channels<2, 4u, 10>>);

template<auto First, decltype(First) Second, auto Third> struct Triple {
    static constexpr auto sum = First + Second + Third;
    using type = decltype(Second);
};
static_assert(Triple<10L, 20, 12>::sum == 42);
static_assert(std::is_same_v<Triple<1u, 2, 3>::type, unsigned>);

enum class Mode { add, sub };
template<Mode M, int N, auto... Delta> struct Adjustment {
    static int apply() {
        if constexpr (M == Mode::add) return (N + ... + Delta);
        else return (N - ... - Delta);
    }
};
int main() {
    if (Simple::serial() != 1 || Channels<2u, 4, 10L>::serial() != 2) return 1;
    if (Channels<2, 4u, 10>::serial() != 1) return 2;
    if (Adjustment<Mode::add, 40, 2>::apply() != 42) return 3;
    return Adjustment<Mode::sub, 50, 3, 5>::apply() != 42;
}
