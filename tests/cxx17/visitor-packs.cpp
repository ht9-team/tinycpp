#include <type_traits>

template<class... T> struct Count { static constexpr int n = sizeof...(T); };
template<class T> struct Count<T> { using type = T; static constexpr int n = 10; };
template<class T> struct Count<T*> { static constexpr int n = 20; };
static_assert(Count<>::n == 0 && Count<int>::n == 10 && Count<int, long>::n == 2);
static_assert(Count<int*>::n == 20);
static_assert(std::is_same_v<Count<const int&>::type, const int&>);

template<class T, class U = T> struct Identity { using type = U; };
template<class F, class... Rest> struct First : First<F>::type, First<Rest...>::type {
    using type = First;
    using First<F>::type::operator();
};
template<class F> struct First<F> { using type = F; };
template<class... F, class R = typename First<typename Identity<F>::type...>::type>
R first(F... f) { return R{f...}; }

template<class... F> struct Visitor : F... {
    using F::operator()...;
};
template<class... T, class R = Count<T...>> int size(T...) { return R::n; }
template<class... T, class R = typename Count<T...>::type> int only(T...) { return sizeof(R); }
int only(...) { return -1; }

// Copying an empty base must not overwrite the first byte of Payload.
struct Payload { int value; };
struct Tag {};
struct Tagged : Payload, Tag {};
int visits;
Tag &observe(Tag &tag) { ++visits; return tag; }
template<class... T> Tagged assemble(T... args) { return Tagged{args...}; }

struct Pair { int head; long tail = 2; };
template<class... T> Pair combine(T... xs) { return Pair{xs...}; }
int main() {
    Payload payload{42};
    Tag tag{};
    Tagged tagged{payload, observe(tag)};
    if (tagged.value != 42 || visits != 1) return 12;
    Tagged nested{payload, {observe(tag)}};
    if (nested.value != 42 || visits != 2) return 13;
    Tagged packed = assemble(payload, tag);
    if (packed.value != 42) return 14;
    Pair empty = combine();
    Pair one = combine(40);
    Pair two = combine(20, 22L);
    Pair copied = combine(two);
    if (empty.head || empty.tail != 2 || one.head + one.tail != 42 ||
        copied.head != 20 || copied.tail != 22) return 6;
    if (size() != 0 || size(1) != 10 || size(1, 2L) != 2) return 1;
    if (only(3L) != 8 || only(3, 4) != -1) return 2;
    auto a = [](int x) { return x + 42; };
    auto b = [](long x) { return x * 2; };
    auto selected = first(a, b);
    if (selected({}) != 42 || selected({1}) != 43) return 3;
    Visitor<decltype(a), decltype(b)> both{a, b};
    if (both(0) != 42 || both(21L) != 42) return 4;
    int bias = 40;
    long scale = 2;
    auto add = [bias](int x) { return x + bias; };
    auto mul = [scale](long x) { return x * scale; };
    Visitor<decltype(add), decltype(mul)> captured{add, mul};
    if (captured(2) != 42 || captured(21L) != 42) return 5;
    const Visitor<decltype(add), decltype(b)> mixed{add, b};
    if (mixed(2) != 42) return 7;
    if (mixed(21L) != 42) return 15;
    Visitor<decltype(a), decltype(mul)> reverse{a, mul};
    if (reverse(0) != 42 || reverse(21L) != 42) return 8;
    auto mutable_call = [](int n) mutable { return n - 1; };
    Visitor<decltype(mutable_call), decltype(mul)> state{mutable_call, mul};
    if (state(43) != 42) return 9;
    const auto &fixed = state;
    if (fixed.operator()(21) != 42) return 10;
    int (*plain)(int) = a;
    if (plain(0) != 42) return 11;
    return 0;
}
