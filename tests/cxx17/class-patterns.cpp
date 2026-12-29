template<class, class> struct Equal;
template<class T> struct Equal<T, T> { static constexpr int width = sizeof(T); };
template<class> struct Later;
template<class T> struct Later { T item; };
template<int N> struct Number {
    static constexpr int value = N;
    int add(int n) const { return value + n; }
};
template<auto N> struct Constant {
    static constexpr int width = sizeof(N);
    static constexpr bool flag = N != 0;
};
template<class T, int N> struct Shift { static constexpr int step = N; };
template<int> int use_lambda() {
    auto [value] = []{ return Later<int>{42}; }();
    return value;
}
template<class> int anonymous() { return 42; }
auto wide() {
    if constexpr (sizeof(int) == 3) return 42;
    else return 42L;
}
static_assert(Equal<decltype(wide()), long>::width == 8);
static_assert(Number<-3>::value == -3);
static_assert(Constant<true>::width == sizeof(bool) && Constant<true>::flag);
static_assert(Constant<1L>::width == 8 && Constant<1>::width == 4);
static_assert(Shift<char, -4>::step == -4);
int predicate();
int predicate(int);
template<bool predicate> int param_shadow() {
    if constexpr (predicate) return 1;
    return 2;
}
template<class> int local_shadow() {
    constexpr bool predicate = false;
    if constexpr (predicate) return 3;
    return 4;
}
int main() {
    if (param_shadow<true>() != 1 || local_shadow<int>() != 4) return 3;
    Number<1 + 1> n;
    Number<2> &ref = n;
    if (ref.add(40) != 42 || anonymous<char>() != 42) return 1;
    return use_lambda<0>() != 42;
}
