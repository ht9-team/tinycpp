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

int main() {
    if (Slot<>::load() != 0 || Slot<&left>::load() != 20) return 1;
    if (sum<&left, &right>() != 42 || sum<>() != 0) return 2;
    if (letter() != 0 || letter<word>() != 'k') return 3;
    if (call(42) != 42 || call<inc>(41) != 42 || invoke<&dec>(43) != 42) return 4;
    left = 42;
    return read<int, &left>() != 42 || Slot<&left>::load() != 42;
}
