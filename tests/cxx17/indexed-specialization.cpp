#include <tuple>
#include <type_traits>

struct Sample { int x; int y; };
template<> struct std::tuple_size<Sample> { static constexpr unsigned long value = 2; };
template<unsigned long I> struct std::tuple_element<I, Sample> {
    static_assert(I < 2);
    using type = int;
};
static_assert(std::tuple_size<Sample>::value == 2);
static_assert(std::is_same_v<std::tuple_element_t<0, Sample>, int>);
static_assert(std::is_same_v<std::tuple_element_t<1, Sample>, int>);

template<int I, class T> struct Index;
template<int I> struct Index<I, Sample> { static constexpr int value = I + 3; };
template<int I> struct Index<I, const Sample> { static constexpr int value = I + 7; };
template<int I> struct Index<I, Sample &> { static constexpr int value = I + 11; };
template<int I> struct Index<I, Sample &&> { static constexpr int value = I + 19; };
template<int I, class T> struct Index { static constexpr int value = -I; };
template<class T> struct Index<0, T> { static constexpr int value = 0; };
template<> struct Index<0, Sample> { static constexpr int value = 42; };

static_assert(Index<2, Sample>::value == 5);
static_assert(Index<2, const Sample>::value == 9);
static_assert(Index<2, Sample &>::value == 13);
static_assert(Index<2, Sample &&>::value == 21);
static_assert(Index<0, Sample>::value == 42);
static_assert(Index<0, long>::value == 0);
static_assert(Index<7, long>::value == -7);
int main() { return Index<39, Sample>::value != 42; }
