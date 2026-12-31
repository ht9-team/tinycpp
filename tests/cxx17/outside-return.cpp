// These declarations provide types only. No selected body calls them.
int unlinked_result(int);
long unlinked_pair(int, int);
template<class T> struct Sample {
    T value;
    auto get() const;
    auto get(int) const;
    auto &ref();
    decltype(auto) exact();
    static auto twice(T);
    static auto twice(int, int);
    constexpr auto plus(T) const noexcept -> T;
    auto ignored() const { return T::missing; }
};
template<class X> auto Sample<X>::get() const { return value; }
template<class X> auto Sample<X>::get(int n) const { return unlinked_result(n); }
template<class U> auto &Sample<U>::ref() { return value; }
template<class U> decltype(auto) Sample<U>::exact() { return (value); }
template<class V> auto Sample<V>::twice(V n) { return n + n; }
template<class V> auto Sample<V>::twice(int a, int b) { return unlinked_pair(a, b); }
template<class U> constexpr auto Sample<U>::plus(U n) const noexcept -> U { return value + n; }

constexpr Sample<int> answer{40};
static_assert(answer.plus(2) == 42);
static_assert(sizeof(decltype(Sample<long>::twice(1L))) == sizeof(long));

int main() {
    Sample<int> a{40};
    int (Sample<int>::*get)() const = &Sample<int>::get;
    if ((a.*get)() != 40) return 1;
    auto ref = &Sample<int>::ref;
    (a.*ref)() += 1;
    a.exact() += 1;
    if (a.get() != 42 || &a.ref() != &a.value) return 2;
    int (*twice)(int) = &Sample<int>::twice;
    return twice(21) != 42 || Sample<long>::twice(4000000000L) != 8000000000L;
}
