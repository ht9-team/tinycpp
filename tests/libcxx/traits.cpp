#include <type_traits>
#include <utility>
struct Tag { int n; };
struct Named { Named() {} };
static_assert(std::true_type::value && !std::false_type::value);
static_assert(std::is_same<int, int>::value);
static_assert(std::is_same<int &, int &>::value);
static_assert(!std::is_same<int, int &>::value);
static_assert(!std::is_same<int &, const int &>::value);
static_assert(!std::is_same<const int *, int *>::value);
static_assert(std::is_same<void, void>::value);
static_assert(std::is_class<Tag>::value && !std::is_class<Tag *>::value);
static_assert(std::is_trivial<Tag>::value && !std::is_trivial<Named>::value);
static_assert(std::is_class_v<Tag> && !std::is_class_v<Tag *>);
static_assert(std::is_trivial_v<Tag> && !std::is_trivial_v<Named>);
static_assert(std::is_same_v<int, int> && !std::is_same_v<const int, int>);
static_assert(!std::is_same_v<int &, int> && std::is_same_v<int &, int &>);
static_assert(std::integral_constant<long, 42>::value == 42L);
static_assert(std::is_same_v<decltype(std::integral_constant<long, 42>::value), const long>);
static_assert(std::bool_constant<std::is_same_v<int, int>>::value);
template<class T> int kind() {
    if constexpr (std::is_same_v<T, long>) return 42;
    return 1;
}
int main() {
    int n = 21;
    auto item = std::make_pair(&n, 21L);
    static_assert(std::is_same<decltype(item), std::pair<int *, long>>::value);
    if (*item.first + item.second != 42) return 1;
    auto [left, right] = std::make_pair(20, 22);
    if (left + right != 42 || std::make_pair(n, 42).second != 42) return 2;
    return kind<long>() != 42 || kind<int>() != 1;
}
