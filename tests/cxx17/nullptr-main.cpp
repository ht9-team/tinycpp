#include <cstddef>
#include <type_traits>

using Null = decltype(nullptr);
struct Point { int x; };
using Slot = int Point::*;
using Callback = int (*)(int);
int select_null(int);
int select_null(int *);
int select_null(Null);
int null_pair(Null, Null);
int null_ref(const Null &);
Null next_null(int &);

constexpr auto empty = nullptr;
constexpr Null declared = nullptr;
constexpr Null make_null() { return declared; }
template<void *Address> struct Destination {};
static_assert(std::is_same_v<Destination<declared>, Destination<nullptr>>);
static_assert(make_null() == nullptr);
constexpr int *absent = empty;
constexpr Slot no_field = empty;
static_assert(sizeof(Null) == sizeof(void *) && alignof(Null) == alignof(void *));
static_assert(std::is_same_v<Null, std::nullptr_t>);
static_assert(!std::is_same_v<Null, int> && !std::is_same_v<Null, void *>);
static_assert(std::is_null_pointer<decltype(empty)>::value && !std::is_pointer_v<Null>);
static_assert(std::is_fundamental_v<Null> && std::is_scalar_v<Null> && !std::is_compound_v<Null>);
static_assert(!static_cast<bool>(nullptr) && !static_cast<bool>(empty) && empty == nullptr);
static_assert(no_field == empty && absent == empty);
static_assert(std::is_same_v<decltype(true ? nullptr : absent), int *>);
template<auto V> struct Tag {};
static_assert(!std::is_same_v<Tag<nullptr>, Tag<0>>);
static_assert(std::is_same_v<Tag<nullptr>, Tag<empty>>);
template<Null V> constexpr bool is_empty() { return V == nullptr; }
static_assert(is_empty<nullptr>());

int main() {
    auto n = nullptr;
    Null value{};
    bool direct{nullptr};
    if (direct) return 9;
    Null from_zero = 0;
    if (from_zero != nullptr) return 8;
    static_assert(std::is_same_v<decltype(n), Null>);
    int *p = n;
    Callback cb = n;
    Slot member = n;
    if (p || cb || member || value != nullptr || n != nullptr) return 1;
    if (select_null(0) != 1 || select_null(p) != 2 || select_null(n) != 42) return 2;
    if (select_null(nullptr) != 42 || null_pair(n, nullptr) != 3) return 3;
    if (!null_ref(n) || !null_ref(nullptr)) return 4;
    int calls = 0;
    member = next_null(calls);
    if (member || calls != 1) return 5;
    if (member != next_null(calls) || calls != 2) return 6;
    p = next_null(calls);
    if (p || calls != 3) return 7;
    bool flag(next_null(calls));
    return flag || calls != 4;
}
