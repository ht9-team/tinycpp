#include <utility>
#include <type_traits>

template<class...> struct Layout;
template<class... T> struct Layout {
    static constexpr unsigned long count = sizeof...(T);
    static constexpr unsigned long bytes = (0UL + ... + sizeof(T));
    static constexpr long sum(T... xs) { return (0L + ... + xs); }
    long product(const T &... factors) const { return (1L * ... * factors); }
    void bump(T &... refs) const { (++refs, ...); }
};
template<class First, typename... Rest> struct Row {
    First head;
    static constexpr int tail = Layout<Rest...>::count;
    static constexpr int width = Layout<First, Rest...>::bytes;
};
template<int... N> struct Numbers {
    static constexpr int sum = (0 + ... + N);
    int add(int n) const { return (n + ... + N); }
};
template<auto... V> struct Constants {
    static constexpr unsigned long bytes = (0UL + ... + sizeof(V));
};
template<class T, T... N> struct Sequence {
    static constexpr T sum = (0 + ... + N);
    static constexpr unsigned long count = std::integer_sequence<T, N...>::size();
};
template<class T, T... N> constexpr auto sum_as() { return (T(0) + ... + N); }
template<class... T> constexpr auto sizes() { return Numbers<sizeof(T)...>::sum; }
template<int... N> constexpr auto twice() { return Numbers<(2 * N)...>::sum; }
template<typename... T> struct Tags {};
static_assert(Layout<>::count == 0 && Layout<>::bytes == 0);
static_assert(Layout<int, char, long>::bytes == 13);
static_assert(Layout<>::sum() == 0 && Layout<int, long>::sum(20, 22L) == 42);
static_assert(Row<int>::tail == 0 && Row<int, char, long>::width == 13);
static_assert(Numbers<>::sum == 0 && Numbers<44, -2>::sum == 42);
static_assert(Constants<1, true, 1L>::bytes == 13);
static_assert(Sequence<int, -2, 44>::sum == 42);
static_assert(Sequence<unsigned char, 1, 2, 3>::count == 3);
static_assert(Sequence<long>::count == 0);
static_assert(sum_as<int, 1, 41>() == 42 && sum_as<long>() == 0);
static_assert(sizes<int, long, char>() == 13 && sizes<>() == 0);
static_assert(twice<10, 11>() == 42 && twice<>() == 0);
static_assert(std::is_same_v<Numbers<40+2>, Numbers<42>>);
static_assert(!std::is_same_v<Constants<1>, Constants<true>>);
static_assert(!std::is_same_v<Tags<int, long>, Tags<long, int>>);
static_assert(!std::is_same_v<Tags<int &>, Tags<int &&>>);
static_assert(!std::is_same_v<Tags<>, Tags<Tags<>>>);
template<class...> struct Width;
template<> struct Width<> { static const int value = 0; };
template<class Head, class... Tail> struct Width<Head, Tail...> {
    static const int value = sizeof(Head) + Width<Tail...>::value;
};
template<class... Args> struct Match { static const int id = 0; };
template<class T> struct Match<T, T> { static const int id = 1; };
template<> struct Match<long, long> { static const int id = 2; };
template<int N> struct Special { static const int value = N; };
template<> struct Special<6 * 7> { static const int value = 7; };
static_assert(Width<>::value == 0 && Width<int, long, char>::value == 13);
static_assert(Match<int, long>::id == 0 && Match<int, int>::id == 1);
static_assert(Match<int &, int &&>::id == 0 && Match<long, long>::id == 2);
static_assert(Special<42>::value == 7 && Special<21>::value == 21);
int main() {
    if (Width<long, short, int>::value != 14 || Match<char, char>::id != 1) return 5;
    Layout<> empty;
    empty.bump();
    if (empty.product() != 1) return 1;
    Layout<int, long> pair;
    int x = 5;
    long y = 6;
    pair.bump(x, y);
    if (x != 6 || y != 7 || pair.product(x, y) != 42) return 2;
    Numbers<1, 2, 3> seq;
    if (seq.add(36) != 42) return 3;
    Row<int, long, short> row{42};
    if (row.head != 42 || row.tail != 2) return 4;
    return 0;
}
