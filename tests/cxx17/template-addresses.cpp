#include <type_traits>

int left = 20, right = 22;
const char word[] = {'o', 'k', 0};
int inc(int n) { return n + 1; }
int dec(int n) { return n - 1; }

template<int *P = nullptr> struct Slot {
    static constexpr bool present = P != nullptr;
    static int load() {
        if constexpr (P) return *P;
        else return 0;
    }
};
template<int (*F)(int) = nullptr> int call(int n) {
    if constexpr (F) return F(n);
    else return n;
}
template<auto F> int invoke(int n) { return call<F>(n); }
template<const char *P = nullptr> int letter() {
    if constexpr (P == nullptr) return 0;
    else return P[1];
}
template<class T, T *P> T read() { return *P; }
template<int *... P> int sum() { return (0 + ... + *P); }
template<auto F> struct Tag {};
static_assert(std::is_same_v<Slot<>, Slot<nullptr>>);
static_assert(!std::is_same_v<Slot<&left>, Slot<&right>>);
static_assert(!Slot<>::present && Slot<&left>::present);
static_assert(std::is_same_v<Tag<inc>, Tag<&inc>>);
static_assert(!std::is_same_v<Tag<inc>, Tag<dec>>);
static_assert(!std::is_same_v<Tag<&left>, Tag<&right>>);

constexpr int plus_one(int x) noexcept { return x + 1; }
constexpr int (*known)(int) noexcept = plus_one;
using Callback = int (*)(int);
constexpr Callback relaxed = known;
constexpr Callback none = nullptr;
Callback runtime_copy = relaxed;
static_assert(known == &plus_one && relaxed == known && none == nullptr);
static_assert(noexcept(known(1)) && !noexcept(relaxed(1)));
static_assert(known(41) == 42 && relaxed(17) == 18);
static_assert(std::is_same_v<Tag<known>, Tag<plus_one>>);
template<int (*F)(int)> struct Typed {};
static_assert(std::is_same_v<Typed<known>, Typed<relaxed>>);
static_assert(std::is_same_v<Typed<none>, Typed<nullptr>>);

int main() {
    constexpr auto local = known;
    static constexpr Callback stored = local;
    constexpr int (*explicit_ptr)(int) noexcept = &plus_one;
    static_assert(local(1) == 2 && stored(2) == 3 && explicit_ptr(3) == 4);
    static_assert(std::is_same_v<Typed<local>, Typed<plus_one>>);
    if (call<stored>(41) != 42 || runtime_copy(41) != 42 || none != nullptr) return 5;
    if (known(41) != 42 || relaxed(41) != 42 || explicit_ptr(41) != 42) return 6;
    if (Slot<>::load() != 0 || Slot<&left>::load() != 20) return 1;
    if (sum<&left, &right>() != 42 || sum<>() != 0) return 2;
    if (letter() != 0 || letter<word>() != 'k') return 3;
    if (call(42) != 42 || call<inc>(41) != 42 || invoke<&dec>(43) != 42) return 4;
    left = 42;
    return read<int, &left>() != 42 || Slot<&left>::load() != 42;
}
