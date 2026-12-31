#include <type_traits>
#include <utility>

int choose(int &) { return 1; }
int choose(const int &) { return 2; }
int choose(int &&) { return 3; }
int choose(const int &&) { return 4; }
template<class T> int relay(T &&x) { return choose(std::forward<T>(x)); }
struct Item { int value; };
int main() {
    int x = 40;
    const int c = 2;
    int &l = std::forward<int &>(x);
    int &&r = std::forward<int>(x);
    static_assert(std::is_same_v<decltype(std::move(x)), int &&>);
    static_assert(std::is_same_v<decltype(std::move(c)), const int &&>);
    static_assert(std::is_same_v<decltype(std::move(42)), int &&>);
    static_assert(std::is_same_v<decltype(std::forward<const int &>(c)), const int &>);
    static_assert(noexcept(std::forward<int>(42)) && noexcept(std::move(x)));
    if (&x != &l || &r != &x) return 1;
    if (relay(x) != 1 || relay(c) != 2 || relay(42) != 3 || relay(std::move(c)) != 4) return 2;
    if (choose(std::forward<int>(42)) != 3 || choose(std::move(42)) != 3) return 3;
    if (std::forward<Item>(Item{42}).value != 42) return 4;
    int a[2] = {40, 2};
    auto &b = std::forward<decltype(a)&>(a);
    return b[0] + b[1] != 42 || a != b;
}
