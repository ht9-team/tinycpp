template<int A, auto B, auto... Rest> constexpr long total(int n) {
    return A + B + n + (0L + ... + Rest);
}
template<auto... X> constexpr long forwarded() { return total<X...>(2); }
template<auto X, auto Y, auto Z> inline constexpr auto product = X * Y * Z;
template<int A, auto B, auto... R> inline constexpr long score = total<A, B, R...>(1);
template<auto X, auto Y, auto Z> int counter() { static int n; return ++n; }
template<auto P, auto F, auto... Values> int apply() {
    *P += (0 + ... + Values);
    return F(*P);
}
template<int Start, auto... Tail> constexpr long add() { return (Start + ... + Tail); }
template<auto... Values> constexpr long relay() { return add<Values...>(); }
static_assert(relay<42L>() == 42 && relay<5, 10L, 27>() == 42);
int state = 10;
int twice(int x) { return x * 2; }

static_assert(total<20, 21>(1) == 42 && total<10, 20L, 5, 6u>(1) == 42);
static_assert(forwarded<10, 20, 10>() == 42);
static_assert(product<2, 3L, 7> == 42 && score<1, 20, 10L, 10> == 42);
int main() {
    long (*callback)(int) = &total<1, 2, 3L, 4>;
    if (callback(32) != 42) return 1;
    if (counter<1, 2, 3>() != 1 || counter<1, 2u, 3>() != 1) return 2;
    if (counter<1, 2, 4>() != 1 || counter<1, 2, 3>() != 2) return 3;
    return apply<&state, &twice, 5, 6>() != 42 || state != 21;
}
