#include <utility>

template<int... I> struct Order {};
template<int... I, class... T> int dot(Order<I...>, T... x);
template<int... N, class... U> int dot(Order<N...>, U... values) {
    return (0 + ... + (N * values));
}

template<int... I, class... T> int independent(Order<I...>, T... values) {
    int a = (0 + ... + I);
    int b = (0 + ... + values);
    return a * 100 + b * 10 + sizeof...(I) + sizeof...(T);
}

template<int... I, class... T> int scatter(Order<I...>, T &... values) {
    ((values += I), ...);
    int entries[] = {0, (values * I)...};
    if (sizeof(entries) != (1 + sizeof...(I)) * sizeof(int)) return -1;
    int sum = 0;
    for (int x : entries) sum += x;
    return sum;
}

int digits(int a, int b, int c) { return a * 100 + b * 10 + c; }
template<unsigned long... I, class... T> int numbered(std::index_sequence<I...>, T &&... x) {
    return digits((I + x)...);
}
template<class... T> int serial(T &&... x) {
    return numbered(std::index_sequence_for<T...>{}, std::forward<T>(x)...);
}

template<int... I, class... T> int repeated(Order<I...>, Order<I...>, T... x) {
    return (0 + ... + (I + x));
}
template<int... I, class... T> int implicit_prefix(T... x) {
    return (0 + ... + (I * x));
}

int main() {
    if (dot(Order<2, 3>{}, 6, 10L) != 42 || dot(Order<>{}) != 0) return 1;
    if (dot<2>(Order<2, 3>{}, 6, 10L) != 42) return 2;
    if (independent(Order<1, 3>{}, 2) != 423 || independent(Order<>{}, 1, 2) != 32) return 3;
    int a = 4, b = 7;
    if (scatter(Order<2, 3>{}, a, b) != 42 || a != 6 || b != 10) return 4;
    if (scatter(Order<>{}) != 0) return 5;
    if (serial(a, 1L, 2) != 624) return 6;
    if (repeated(Order<1, 2>{}, Order<1, 2>{}, 19, 20) != 42) return 7;
    if (implicit_prefix<2, 3>(6, 10) != 42) return 8;
    int (*f)(Order<2, 3>, int, long) = &dot<2, 3>;
    return f(Order<2, 3>{}, 6, 10L) != 42;
}
