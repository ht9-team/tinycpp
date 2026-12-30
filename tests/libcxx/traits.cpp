#include <type_traits>
#include <utility>
struct Tag { int n; };
struct Incomplete;
using Pending = Incomplete[];
using OpenRow = const int[][3];
template<class T> using Slice = T[];
static_assert(std::is_array_v<int[]> && std::is_array<OpenRow>::value);
static_assert(alignof(OpenRow) == alignof(int));
static_assert(std::is_array_v<Pending> && std::is_object_v<Incomplete>);
static_assert(std::is_same_v<Slice<int>, int[]> && !std::is_same_v<int[], int[3]>);
static_assert(!std::is_array_v<OpenRow &> && !std::is_array_v<OpenRow *>);
static_assert(std::is_object_v<OpenRow> && !std::is_object_v<void()>);
static_assert(std::is_void_v<const void> && !std::is_void_v<void *>);
static_assert(std::is_signed_v<double> && std::is_signed_v<wchar_t>);
static_assert(std::is_unsigned_v<bool> && std::is_unsigned_v<char16_t>);
static_assert(!std::is_signed_v<int &> && !std::is_unsigned_v<unsigned *>);
struct Named { Named() {} };
struct First : Tag {};
struct Second : Tag {};
struct Diamond : First, Second {};
static_assert(std::is_base_of_v<const Tag, First>);
static_assert(std::is_base_of_v<Tag, Diamond> && std::is_base_of_v<Tag, Tag>);
static_assert(!std::is_base_of_v<Diamond, Tag> && !std::is_base_of_v<Tag &, First>);
static_assert(!std::is_base_of_v<int, int> && !std::is_base_of_v<Tag *, First *>);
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
static_assert(std::is_const_v<const int> && !std::is_const_v<const int &>);
static_assert(std::is_const_v<int *const> && !std::is_const_v<const int *>);
static_assert(std::is_same_v<std::remove_const_t<const int *const>, const int *>);
static_assert(std::is_same_v<std::remove_const_t<const Tag &>, const Tag &>);
static_assert(std::is_lvalue_reference_v<const int &> && !std::is_lvalue_reference_v<int &&>);
static_assert(std::is_rvalue_reference_v<int &&> && !std::is_rvalue_reference_v<int &>);
static_assert(std::is_reference_v<Tag &&> && std::is_reference_v<int &> && !std::is_reference_v<int *>);
static_assert(std::is_same_v<std::remove_reference_t<const Tag &&>, const Tag>);
static_assert(std::is_same_v<std::remove_reference_t<int *&>, int *>);
static_assert(std::is_pointer_v<void *> && std::is_pointer_v<int *const> && !std::is_pointer_v<int *&>);
static_assert(std::is_same_v<std::remove_pointer_t<const int *const>, const int>);
static_assert(std::is_same_v<std::remove_pointer_t<const Tag>, const Tag>);
static_assert(std::is_same_v<std::remove_pointer_t<int *const *>, int *const>);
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
