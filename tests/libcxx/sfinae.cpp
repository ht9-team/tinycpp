#include <type_traits>

struct Item { using value_type = int; };
struct Empty {};
enum class Code { ok };

static_assert(std::is_same_v<std::enable_if_t<true>, void>);
static_assert(std::is_same_v<typename std::enable_if<true, int>::type, int>);
static_assert(std::is_same_v<std::enable_if_t<true, const long &>, const long &>);
static_assert(std::is_same_v<std::void_t<>, void>);
static_assert(std::is_same_v<std::void_t<int, double, Item>, void>);
static_assert(std::is_integral_v<const bool> && std::is_integral_v<unsigned long>);
static_assert(!std::is_integral_v<int &> && !std::is_integral_v<Code>);
static_assert(std::is_floating_point_v<const double> && !std::is_floating_point_v<float *>);
static_assert(std::is_arithmetic_v<float> && !std::is_arithmetic_v<void>);
static_assert(std::is_base_of_v<std::true_type, std::is_integral<int>>);

template<int N, class T = short> struct Table {
    using element = T;
    static constexpr int number = N;
};
template<class V> struct Table<1, V> { using element = V *; };
template<class V> struct Table<-1, V> { using element = const V &; };
template<int N, class T = int> using entry = typename Table<N, T>::element;
static_assert(std::is_same_v<Table<2>::element, short>);
static_assert(Table<2, long>::number == 2);
static_assert(std::is_same_v<entry<1>, int *>);
static_assert(std::is_same_v<entry<-1, int>, const int &>);
template<int N, class T = int> constexpr int times(T n) { return N * n; }
static_assert(times<2>(21) == 42 && times<3, long>(14) == 42);

template<class T, class = std::void_t<typename T::value_type>>
int named(T *) { return 1; }
template<class T> int named(T) { return 0; }

template<class T, class = std::enable_if_t<std::is_integral_v<T>>>
int integral(T *) { return 1; }
template<class T> int integral(T) { return 0; }

template<class T, std::enable_if_t<std::is_integral_v<T>, int> = 0>
constexpr int category(T) { return 1; }
template<class U, std::enable_if_t<std::is_floating_point_v<U>, int> = 0>
constexpr int category(U) { return 2; }
static_assert(category(10) == 1 && category(5.5) == 2);
static_assert(category<unsigned, 7>(1) == 1);

template<class T> typename T::value_type read_tag(T *);
template<class U> typename U::value_type read_tag(U *) { return 42; }
template<class T> int read_tag(T) { return -1; }

template<class T> constexpr std::enable_if_t<std::is_integral_v<T>, int>
kind(T) { return 1; }
template<class U> constexpr std::enable_if_t<std::is_floating_point_v<U>, int>
kind(U) { return 2; }
static_assert(kind(7) == 1 && kind(0.5) == 2);

template<class T> typename T::value_type &as_ref(T *, int &n) { return n; }
template<class T> typename T::value_type lazy(T) { return T::missing; }
int lazy(Item) { return 3; }

int main() {
    Item item;
    Empty none;
    int n = 20;
    double d = 0.5;
    if (named(&item) != 1 || named(&none) || named(&n)) return 1;
    if (!integral(&n) || integral(&d) || integral(&item)) return 2;
    if (times<2>(n) + category(d) != 42) return 3;
    if (read_tag(&item) != 42 || read_tag(&none) != -1 || read_tag(&n) != -1) return 4;
    if (kind(n) + kind(d) != 3 || lazy(item) != 3) return 5;
    as_ref(&item, n) = 42;
    if (n != 42) return 6;
    return 0;
}
