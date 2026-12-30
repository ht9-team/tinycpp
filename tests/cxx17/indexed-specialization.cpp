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
template<class T, int N> struct Block {};
template<class T, int N> struct Other {};
template<class> struct Measure;
template<class T, int N> struct Measure<Block<T, N>> {
    static constexpr long value = N * sizeof(T);
};
template<class T, int N> struct Measure<const Block<T, N>> {
    static constexpr int value = N;
};
template<class> struct Measure { static constexpr int value = -1; };
template<int I, class T, int N> struct Index<I, Block<T, N>> {
    static constexpr int value = I * N + sizeof(T);
};
template<int I, class T, int N> struct Index<I, const Block<T, N>> {
    static constexpr int value = I + N;
};
static_assert(Measure<Block<int, 4>>::value == 16);
static_assert(Measure<const Block<int, 4>>::value == 4);
static_assert(Measure<Other<int, 4>>::value == -1 && Measure<Block<int, 4>&>::value == -1);
static_assert(Index<5, Block<short, 8>>::value == 42);
static_assert(Index<5, const Block<short, 8>>::value == 13);
static_assert(Index<5, Other<short, 8>>::value == -5);
int main() { return Index<39, Sample>::value != 42; }
