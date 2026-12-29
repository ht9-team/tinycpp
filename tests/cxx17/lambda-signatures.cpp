#include <type_traits>

int calls;
int safe(int x) throw() { ++calls; return x + 1; }
long safe(long x) { ++calls; return x + 2; }
template<class T> T pass(T x) throw() { return x; }
using Ref = int &(int &x) noexcept;
Ref first;
Ref second;
int &first(int &a) throw() { ++a; return a; }
int &second(int &b) noexcept { ++b; return b; }
decltype(first) third;
int &third(int &c) noexcept { return c; }
typedef void Method() const & noexcept;
static_assert(std::is_same_v<Method, void() const & noexcept>);
static_assert(!std::is_same_v<Method, void() const && noexcept>);
static_assert(!std::is_same_v<Method, void() & noexcept>);
static_assert(!std::is_same_v<Method, void() const &>);
static_assert(noexcept(pass(1)));

struct Large { long a, b, c; };

int main() {
    Ref third;
    int n = 36;
    auto call = [](auto x) noexcept(noexcept(safe(x))) -> decltype(safe(x)) {
        return safe(x);
    };
    static_assert(noexcept(call(1)));
    static_assert(!noexcept(call(1L)));
    static_assert(std::is_same_v<decltype(call(1L)), long>);
    static_assert(std::is_same_v<decltype(call(1)), int>);
    if (calls || call(41) != 42 || call(40L) != 42 || calls != 2) return 1;
    auto ref = [](auto &x) noexcept(noexcept(++x)) -> decltype((x)) { return x; };
    auto exact = [](int &x) throw() -> decltype(auto) { return (x); };
    static_assert(std::is_same_v<decltype(ref(n)), int &>);
    static_assert(std::is_same_v<decltype(exact(n)), int &>);
    ++ref(first(n));
    ++exact(second(n));
    third(n) += 2;
    if (n != 42) return 2;
    auto size = [](auto... xs) noexcept(sizeof...(xs) == 2) -> int { return sizeof...(xs); };
    static_assert(noexcept(size(1, 2)));
    static_assert(!noexcept(size()));
    if (size(1, 2, 3) != 3) return 3;
    auto build = [n](auto x) noexcept -> Large { return {n, x, n + x}; };
    Large v = build(2L);
    return v.a != 42 || v.b != 2 || v.c != 44;
}
