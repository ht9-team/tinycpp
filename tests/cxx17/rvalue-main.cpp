#include "rvalue.h"
#include <type_traits>
#include <utility>
template<class T> int relay(T &&n) {
    return pick(std::forward<T>(n));
}
struct Resource {
    int n;
    Resource(int value) : n(value) {}
    Resource(const Resource &other) : n(other.n) {}
    Resource(Resource &&other) : n(other.n) { other.n = 0; }
};
int main() {
    int n = 12;
    const int c = 7;
    if (pick(n) != 1 || pick(c) != 2 || pick(3) != 3 || pick(std::move(c)) != 4) return 1;
    if (relay(n) != 1 || relay(c) != 2 || relay(3) != 3 || relay(std::move(c)) != 4) return 2;
    int &&alias = transfer(n);
    static_assert(std::is_same_v<decltype(alias), int &&>);
    static_assert(std::is_same_v<decltype((alias)), int &>);
    static_assert(!std::is_same_v<int &, int &&>);
    using Ref = int &&;
    Ref &collapsed = n;
    if (&alias != &n || &collapsed != &n || pick(alias) != 1 || pick(transfer(n)) != 3) return 3;
    auto &&tmp = 20;
    auto &&lref = n;
    ++lref;
    if (combine_refs(n, std::move(tmp), 9) != 42) return 4;
    Cell cell{42};
    if (take(std::move(cell)) != 42 || cell.value || take(Cell{3}) != 3) return 5;
    Resource original(42);
    Resource copied(original);
    Resource moved(std::move(original));
    if (original.n || moved.n != 42 || copied.n != 42) return 6;
    auto forward_arg = [](auto &&x) { return pick(static_cast<decltype(x)>(x)); };
    if (forward_arg(n) != 1 || forward_arg(42) != 3) return 7;
    return 0;
}
