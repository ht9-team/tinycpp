#include <type_traits>

template<class... T> struct List {};
template<class A, class B> struct Pair {};
template<class... A, class... B> auto zip(List<A...>, List<B...>) {
    return List<Pair<A, B>...>{};
}
template<class... A, class... B> int combined(List<A...>, B... b) {
    return (0 + ... + (sizeof(A) * b));
}
template<class... A, class... B> int count(List<A...>, B...) {
    return 10 * sizeof...(A) + sizeof...(B);
}
template<class... A, class... B> int distinct(List<A...>, List<B...>) {
    static int n;
    return ++n;
}
int main() {
    using Head = List<short, int>;
    using Tail = List<int, long>;
    auto pairs = zip(Head{}, Tail{});
    static_assert(std::is_same_v<decltype(pairs), List<Pair<short,int>,Pair<int,long>>>);
    auto empty = zip(List<>{}, List<>{});
    static_assert(std::is_same_v<decltype(empty), List<>>);
    if (combined(Head{}, 5, 8) != 42 || count(Head{}, 1, 2, 3) != 23) return 1;
    if (distinct(List<int>{}, List<long>{}) != 1) return 2;
    if (distinct(List<int,long>{}, List<>{}) != 1) return 3;
    if (distinct(List<>{}, List<int,long>{}) != 1) return 4;
    return distinct(List<int>{}, List<long>{}) != 2;
}
