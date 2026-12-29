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
    Cell item{10};
    const Cell fixed{20};
    if (item.read() != 11 || fixed.read() != 22 || Cell{30}.read() != 33) return 8;
    if (std::move(item).read() != 13 || std::move(fixed).read() != 24) return 9;
    if (Cell{42}.fallback() != 42 || Cell{41}.named() != 42) return 10;
    static_assert(noexcept(Cell{0}.read()));
    static_assert(!noexcept(item.read()));
    Cell &&named = static_cast<Cell &&>(item);
    if (named.read() != 11 || static_cast<Cell &&>(named).read() != 13) return 11;
    using Address = __UINTPTR_TYPE__;
    static_assert(sizeof(Address) == sizeof(Cell *));
    Address bits = reinterpret_cast<Address>(&item);
    if (reinterpret_cast<Cell *>(bits)->read() != 11) return 12;
    const Cell *view = &item;
    const_cast<Cell *>(view)->value = 40;
    const_cast<Cell &>(*view).value++;
    if (item.read() != 42 || const_cast<Cell &&>(*view).read() != 44) return 13;
    const unsigned char *bytes = reinterpret_cast<const unsigned char *>(view);
    if (reinterpret_cast<const Cell *>(bytes) != view) return 14;
    if (&reinterpret_cast<const int &>(item) != &item.value) return 15;
    __INTPTR_TYPE__ signed_bits = reinterpret_cast<__INTPTR_TYPE__>(view);
    if (reinterpret_cast<const Cell *>(signed_bits) != view) return 16;
    return 0;
}
