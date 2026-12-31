#include <type_traits>

struct Small { using type = short; static constexpr int flag = 7; };
struct Large { using type = long; static constexpr long flag = 19; };
struct Missing {};
struct Reference { using type = int &; };

template<class T> int add(typename T::type x, T);
template<class U> int add(typename U::type x, U) { return x + sizeof(typename U::type); }
template<class T> void set(T, typename T::type x) { x = 42; }
template<class T> int read(T *, const typename T::type &v) { return v; }
template<class T> int read(T, int) { return -1; }
template<class T> int check(T *, typename T::type * = nullptr) { return 1; }
template<class T> int check(T) { return 2; }

template<class T> int category(T, std::enable_if_t<std::is_integral_v<T>, int> = 0) { return 3; }
template<class T> int category(T, std::enable_if_t<std::is_floating_point_v<T>, int> = 0) { return 4; }
template<class T> int typed(T *, decltype(T::flag) n) { return sizeof(n) + n; }
template<class T> int typed(T, long) { return -2; }
template<class T> decltype(T::flag) get_flag(T *) { return T::flag; }
template<class T> int get_flag(T) { return 0; }
template<class T> int sizes(decltype(sizeof(T)) n, T, const typename T::type &x) {
    return n + sizeof(x);
}

int main() {
    Small small;
    Large large;
    Missing missing;
    Reference ref;
    short n = 40;
    int out = 0;
    set(Reference{}, out);
    if (out != 42 || add(n, small) != 42 || add(34, large) != 42) return 1;
    if (read(&small, n) != 40 || read(&missing, 0) != -1) return 2;
    if (check(&small) != 1 || check(&missing) != 2 || check(&ref) != 2) return 3;
    if (category(42) != 3 || category(1.5) != 4) return 4;
    if (typed(&small, 38) != 42 || typed(&missing, 0) != -2) return 5;
    if (get_flag(&small) != 7 || get_flag(&large) != 19 || get_flag(&missing) != 0) return 6;
    int (*p)(short, Small) = &add<Small>;
    if (p(n, small) != 42 || sizes(40UL, small, n) != 42) return 7;
    return 0;
}
