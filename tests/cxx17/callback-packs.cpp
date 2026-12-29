#include <type_traits>

constexpr int empty() noexcept { return 42; }
constexpr long sum(int x, long y) { return x + y; }
constexpr int plus(int x) noexcept { return x + 2; }
int calls;
void notify(int n) noexcept { calls += n; }
int &current() noexcept { return calls; }
int add(int &a, const int &b) { a += b; return a; }

template<class R, class... A, bool B>
constexpr R invoke(R (*fn)(A...) noexcept(B), A... args) noexcept(B) {
    return fn(args...);
}
template<class R, class... A, bool B>
constexpr int describe(R (*)(A...) noexcept(B)) {
    return sizeof...(A) * 10 + B;
}
template<class... A, bool B>
constexpr bool checked(void (*)(A...) noexcept(B)) { return B; }
template<class R, class... A>
int prefer(R (*)(A...)) { return 1; }
template<class R, class... A>
int prefer(R (*)(A...) noexcept) { return 2; }
template<class R, class... A>
int arity(R (&)(A...) noexcept) { return sizeof...(A); }
template<class R, class... A>
int both(R (*)(A...), R (*)(A...)) { return sizeof...(A); }

static_assert(noexcept(invoke(empty)) && noexcept(invoke(plus, 40)));
static_assert(!noexcept(invoke(sum, 20, 22L)));
static_assert(std::is_same_v<decltype(invoke(sum, 20, 22L)), long>);
static_assert(std::is_same_v<decltype(invoke(current)), int &>);
static_assert(describe(empty) == 1 && describe(sum) == 20 && describe(plus) == 11);
static_assert(describe(add) == 20);
static_assert(invoke(empty) == 42 && invoke(sum, 20, 22L) == 42);
static_assert(invoke<long, int>(sum, 20, 22L) == 42);
static_assert(checked(notify));

template<class> struct Shape { static constexpr int id = -1; };
template<class R, class... A> struct Shape<R(A...) const &> {
    static constexpr int id = 1;
    using result = R;
};
template<class R, class... A> struct Shape<R(A...) const && noexcept> {
    static constexpr int id = 2;
    static int count() { return sizeof...(A); }
};
template<class R, class... A> struct Shape<R(*)(A...) noexcept> {
    static constexpr int id = 3;
    using result = R;
};
static_assert(Shape<int() const &>::id == 1 && Shape<int() &>::id == -1);
static_assert(Shape<int() const &&>::id == -1 && Shape<int() const && noexcept>::id == 2);
static_assert(Shape<int() const & noexcept>::id == -1 && Shape<int()>::id == -1);
static_assert(std::is_same_v<Shape<int &&(int &) const &>::result, int &&>);
static_assert(std::is_same_v<Shape<decltype(&current)>::result, int &>);
static_assert(Shape<decltype(&current)>::id == 3 && Shape<decltype(current)>::id == -1);

template<class> struct FunctionView;
template<class R, class... A, bool B> struct FunctionView<R(A...) noexcept(B)> {
    using signature = R(A...) noexcept(B);
    static constexpr bool safe = B;
    static constexpr int count = sizeof...(A);
};
template<class R, class... A, bool B> struct FunctionView<R (*)(A...) noexcept(B)> {
    using signature = R(A...) noexcept(B);
    static constexpr bool safe = B;
    static R run(R (*p)(A...) noexcept(B), A... args) noexcept(B) { return p(args...); }
};
template<class R, class... A, bool B> struct FunctionView<R(A...) const & noexcept(B)> {
    using signature = R(A...) const & noexcept(B);
    static constexpr bool safe = B;
};
static_assert(FunctionView<decltype(empty)>::safe && FunctionView<decltype(empty)>::count == 0);
static_assert(!FunctionView<decltype(sum)>::safe && FunctionView<decltype(sum)>::count == 2);
static_assert(std::is_same_v<FunctionView<decltype(&current)>::signature, int &() noexcept>);
static_assert(std::is_same_v<FunctionView<decltype(add)>::signature, int(int &, const int &)>);
static_assert(std::is_same_v<FunctionView<void() const & noexcept>::signature, void() const & noexcept>);
static_assert(!FunctionView<void() const &>::safe);
static_assert(noexcept(FunctionView<decltype(&plus)>::run(plus, 1)));
static_assert(!noexcept(FunctionView<decltype(&sum)>::run(sum, 1, 2L)));

int main() {
    if (FunctionView<decltype(&plus)>::run(plus, 40) != 42 ||
        FunctionView<decltype(&sum)>::run(sum, 19, 23L) != 42) return 5;
    if (Shape<long(int, char) const && noexcept>::count() != 2) return 4;
    if (prefer(plus) != 2 || prefer(sum) != 1) return 1;
    if (arity(empty) != 0 || arity(plus) != 1 || both(sum, sum) != 2) return 2;
    invoke(notify, 40);
    invoke(current) += 2;
    if (calls != 42) return 3;
    return invoke(plus, 40) != invoke(sum, 20, 22L);
}
