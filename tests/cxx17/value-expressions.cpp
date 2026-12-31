#include <type_traits>

template<int N> struct Value { static constexpr int n = N; };
template<class T> struct Box {};
template<int N> constexpr int number() { return N; }
template<int N> int group(std::enable_if_t<N < 8, int> x) { return x + N; }
template<int N> int group(std::enable_if_t<N >= 8, int> x) { return x - N; }
template<void *P> int test(typename std::enable_if<P == nullptr>::type * = nullptr) { return 42; }
template<int *P> int read(std::enable_if_t<P != nullptr, int> n) { return *P + n; }
int data = 40;
static_assert(Value<(3 * 2 + 1) << 2>::n == 28);
static_assert(Value<42 | 3>::n == 43 && Value<42 & 7>::n == 2);
static_assert(Value<2 < 3 ? 42 : 7>::n == 42);
static_assert(Value<false || true && true>::n == 1);
static_assert(Value<2 == 2 ? 84 / 2 : 1>::n == 42);
static_assert(Value<(84 >> 1)>::n == 42);
static_assert(Value<(42 > 7)>::n == 1);
static_assert(std::is_same_v<Box<Value<40 ^ 2>>,Box<Value<42>>>);
static_assert(number<4 + 2 == 6 ? 40 + 2 : 1>() == 42);
int main() {
    return test<(void *)0>() != 42 || test<nullptr>() != 42 ||
           read<&data>(2) != 42 || group<7>(35) != 42 || group<9>(51) != 42;
}
