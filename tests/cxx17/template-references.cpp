#include <type_traits>

int left = 20, right = 20;
constexpr int base = 21;
struct Data { int value; };
constexpr Data datum{42};

template<int &N> int increment() { return ++N; }
template<auto &Object> struct Identity {
    static auto &get() { return Object; }
};
template<const auto &Object> constexpr int read() { return Object.value; }
template<const int &N> constexpr int twice() { return N * 2; }
template<auto &... Values> int sum() { return (0 + ... + Values); }
template<const auto &N> constexpr bool const_reference() {
    return std::is_same_v<decltype(N), const int &>;
}
static_assert(!std::is_same_v<Identity<left>, Identity<right>>);
static_assert(std::is_same_v<Identity<left>, Identity<left>>);
static_assert(read<datum>() == 42 && twice<base>() == 42);
static_assert(const_reference<left>());

auto &left_ref() { return left; }
const auto &view(int &x) { return x; }
auto &&forward_left() { return left; }
static_assert(std::is_same_v<decltype(view(left)), const int &>);
static_assert(std::is_same_v<decltype(forward_left()), int &>);

template<int N> int *local_object() {
    static int value = 10;
    return &Identity<value>::get();
}
struct Scale {
    int factor;
    template<class T> int operator()(T n) & { return factor * n; }
    template<class T> int operator()(T n) const & { return factor * n + 1; }
};
struct OddAddress {
    int value;
    int operator&() const { return 99; }
};
constexpr OddAddress token{42};
template<auto const &Item> struct Reader {
    template<typename Result = int> Result operator()() const { return Item.value; }
};
constexpr int add_two(int x) noexcept { return x + 2; }
int subtract_one(int x) { return x - 1; }
using Unary = int(int);
template<int (&F)(int) noexcept> constexpr int invoke(int n) { return F(n); }
template<Unary &F> int via_alias(int n) { return F(n); }
template<auto &F> constexpr bool preserves_type() {
    return std::is_same_v<decltype(F), int (&)(int) noexcept>;
}
template<auto &... F> int calls(int n) { return (0 + ... + F(n)); }
static_assert(invoke<add_two>(40) == 42);
static_assert(preserves_type<add_two>() && !preserves_type<subtract_one>());
template<decltype(auto) V> struct Exact {
    using type = decltype(V);
    static decltype(auto) get() { return V; }
};
template<decltype(auto) V = (left)> int update() { return ++V; }
template<decltype(auto)... V> int exact_sum() { return (0 + ... + V); }
template<decltype(auto) F> int call_exact(int n) { return F(n); }
template<decltype(auto) A, decltype(auto) B = (A)> int swap_in(int n) {
    int old = B;
    B = n;
    return old;
}
static_assert(std::is_same_v<Exact<base>::type, int>);
static_assert(std::is_same_v<Exact<(base)>::type, const int &>);
static_assert(std::is_same_v<Exact<(right)>::type, int &>);
static_assert(!std::is_same_v<Exact<(left)>, Exact<(right)>>);
static_assert(std::is_same_v<Exact<(add_two)>::type, int (&)(int) noexcept>);
int main() {
    if (update<>() != 21 || exact_sum<(left), base, 1>() != 43) return 9;
    if (swap_in<(left)>(20) != 21 || left != 20) return 10;
    if (&Exact<(right)>::get() != &right || Exact<base>::get() != 21) return 11;
    if (call_exact<(add_two)>(40) != 42) return 12;
    if (Exact<(add_two)>::get()(40) != 42 || &Exact<(add_two)>::get() != &add_two) return 13;
    if (via_alias<subtract_one>(43) != 42 || calls<add_two, subtract_one>(20) != 41) return 8;
    Scale scale{2};
    const Scale frozen{2};
    if (scale(21) != 42 || frozen(21) != 43 || scale.operator()<long>(21) != 42) return 6;
    Reader<token> reader;
    if (reader() != 42 || reader.operator()<long>() != 42) return 7;
    if (&left_ref() != &left || &view(left) != &left || &forward_left() != &left) return 5;
    if (increment<left>() != 21 || right != 20) return 1;
    Identity<right>::get() = 21;
    if (sum<left, right>() != 42 || &Identity<right>::get() != &right) return 2;
    if (local_object<1>() == local_object<2>()) return 3;
    *local_object<1>() = 42;
    if (*local_object<1>() != 42 || *local_object<2>() != 10) return 4;
    return read<datum>() != 42 || twice<base>() != 42;
}
