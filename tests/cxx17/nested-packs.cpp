template<class T, int Offset> struct Total {
    T value;
    template<class... U> T sum(U...) const;
    T get() const;
};
template<class R, int N> template<class... A>
R Total<R, N>::sum(A... args) const { return ((value + N) + ... + args); }
template<class R, int N> R Total<R, N>::get() const { return value + N; }

template<class... Ts> struct Layout {
    template<class... U> static constexpr int count(U...);
    template<class V> static constexpr int width(V);
};
template<class... A> template<class... B>
constexpr int Layout<A...>::count(B... values) { return sizeof...(A) + sizeof...(values); }
template<class... Fields> template<class Extra>
constexpr int Layout<Fields...>::width(Extra x) { return (sizeof(x) + ... + sizeof(Fields)); }
static_assert(Layout<>::count() == 0);
static_assert(Layout<int, long>::count(1, 2L, 3) == 5);
static_assert(Layout<int, long>::width(1) == 16);
static_assert(Layout<>::width(1L) == 8);
int main() {
    Total<int, 2> a{40};
    Total<long, 1> b{39};
    if (a.get() != 42 || a.sum() != 42 || b.sum(1, 1L) != 42) return 1;
    return Layout<int>::count(1L) != 2 || Layout<int>::width(1L) != 12;
}
