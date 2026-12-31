#include <type_traits>

auto number(40);
constexpr auto offset{2};
template<auto N> auto add([](auto x) { return N + x; });
template<class T> constexpr auto width(sizeof(T));
template<int N> auto counter(N);
template<int N> constexpr auto brace{N};
template<class T> auto identity(T n) { return n; }
template<class... T> constexpr auto sum(T... xs) { return (0 + ... + xs); }
static_assert(sum() == 0 && sum(20,22) == 42);
auto times_two(int n) { return n * 2; }

static_assert(width<int> == sizeof(int) && brace<42> == 42);
static_assert(std::is_same_v<decltype(number), int>);
static_assert(std::is_same_v<decltype(offset), const int>);
int main() {
    if (add<2>(number) != 42 || add<40>(2L) != 42) return 1;
    if (add<2>(3) != 5 || add<2L>(5) != 7) return 2;
    counter<20> += 1;
    if (counter<20> != 21 || counter<40> != 40) return 3;
    return times_two(identity(counter<20>)) != 42;
}
