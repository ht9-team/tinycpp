// A specialization must check the result and all argument types, then bind B.
template<class T> struct Classify { static constexpr int value = -1; };
template<bool B> struct Classify<int(int) noexcept(B)> {
    static constexpr int value = B ? 1 : 0;
};
template<bool B> struct Classify<int (*)(int) noexcept(B)> {
    static constexpr int value = B ? 3 : 2;
};
template<bool B> struct Classify<int(int &) noexcept(B)> {
    static constexpr int value = B ? 5 : 4;
};
constexpr int safe(int n) noexcept { return n + 1; }
constexpr int normal(int n) { return n + 2; }
static_assert(Classify<decltype(safe)>::value == 1);
static_assert(Classify<decltype(normal)>::value == 0);
static_assert(Classify<decltype(&safe)>::value == 3);
static_assert(Classify<decltype(&normal)>::value == 2);
static_assert(Classify<int(int &) noexcept>::value == 5);
static_assert(Classify<int(int &&) noexcept>::value == -1);
static_assert(Classify<void(int) noexcept>::value == -1);
static_assert(Classify<int(int, ...)>::value == -1);
static_assert(Classify<int (*const)(int)>::value == -1);

template<bool B> constexpr bool check(int (*fn)(int) noexcept(B)) {
    return B && noexcept(fn(1));
}
template<bool B> constexpr int exec(int (*fn)(int) noexcept(B), int x) noexcept(B) {
    return fn(x);
}
template<bool B> constexpr bool agree(int (*)(int) noexcept(B), int (*)(int) noexcept(B)) {
    return B;
}
constexpr int forward_call(int (*fn)(int), int n) {
    if (fn == nullptr) return -1;
    return exec(fn, n);
}
constexpr int select(int (*fn)(int), int n) {
    auto next = fn;
    if (next == safe) next = normal;
    return next(n);
}
static_assert(check(safe) && !check(normal));
static_assert(!check<false>(safe));
static_assert(agree(safe, safe) && !agree(normal, normal));
static_assert(!agree<false>(safe, normal));
static_assert(noexcept(exec(safe, 1)) && !noexcept(exec(normal, 1)));
static_assert(exec(safe, 41) == 42 && exec(normal, 40) == 42);
static_assert(forward_call(safe, 41) == 42 && forward_call(nullptr, 0) == -1);
static_assert(select(safe, 40) == 42);

int calls;
int count(int n) noexcept { ++calls; return n + 1; }
int main() {
    int (*p)(int) noexcept = count;
    int (*q)(int) = p;
    if (!check(p) || check(q) || calls) return 1;
    if (exec(p, 41) != 42 || forward_call(q, 41) != 42 || calls != 2) return 2;
    if (select(safe, 40) != 42 || select(normal, 40) != 42) return 3;
    return forward_call(nullptr, 0) != -1;
}
