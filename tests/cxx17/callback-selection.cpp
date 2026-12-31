#include <type_traits>

// These overloads depend on the signature, not the value returned by fn.
int read_value(int id, long gain) { return id * gain; }
long zero() { return 0; }
int alternate(long id, int n) { return id + n; }

template<class R, class... A> int select(R (*)(A...)) { return 0; }
template<class R, class... A> int select(R (*)(int, A...)) { return 1; }
template<class R, class... A> int select(R (*)(int, long, A...)) { return 2; }

template<class> struct Rank;
template<class R, class... A> struct Rank<R(int, long, A...)> { static constexpr int value = 3; };
template<class R, class... A> struct Rank<R(A...)> { static constexpr int value = 0; };
template<class R, class H, class... A> struct Rank<R(H, A...)> { static constexpr int value = 1; };
template<class R, class... A> struct Rank<R(int, A...)> { static constexpr int value = 2; };
static_assert(Rank<decltype(zero)>::value == 0);
static_assert(Rank<decltype(alternate)>::value == 1);
static_assert(Rank<int(int)>::value == 2);
static_assert(Rank<decltype(read_value)>::value == 3);
static_assert(Rank<void(int, long, char)>::value == 3);

template<class> struct First;
template<class R, class T, class... A>
struct First<R (*)(const T &, T *, A...)> {
    using value_type = T;
    static constexpr int count = sizeof...(A);
};
int move_data(const int &source, int *dest, long offset) {
    *dest = source + offset;
    return *dest;
}
using Move = First<decltype(&move_data)>;
static_assert(std::is_same_v<Move::value_type, int> && Move::count == 1);

template<class R, class T, class... A>
R write(R (*fn)(const T &, T *, A...), const T &source, T *dest, A... rest) {
    return fn(source, dest, rest...);
}
template<auto> struct Default;
template<class R, class... A, R (*Fn)(int, A...)>
struct Default<Fn> {
    static R call(A... args) { return Fn(6, args...); }
};

int main() {
    if (select(zero) || select(alternate) || select(read_value) != 2) return 1;
    int source = 40;
    int dest = 0;
    if (write(move_data, source, &dest, 2L) != 42 || dest != 42) return 2;
    if (Default<&read_value>::call(7L) != 42) return 3;
    int (*run)(int (*)(int, long)) = &select<int>;
    return run(read_value) != 2;
}
