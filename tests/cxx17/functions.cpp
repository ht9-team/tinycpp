template <class T> constexpr T maximum(T a, T b) { return a < b ? b : a; }
template <typename T> constexpr auto widen(T x) {
    if constexpr (sizeof(T) < 8) return x + 1LL;
    else return 9;
}
template <typename T> constexpr T sum_down(T n) {
    return n ? n + sum_down<T>(n - 1) : 0;
}
template <class T> constexpr auto first_bit() {
    return static_cast<T>(1);
}
template <class T> void swap_values(T &a, T &b) {
    T temp = a;
    a = b;
    b = temp;
}
template <class T> T load_value(const T *p) { return *p; }
template <class T> auto get_field(const T &v) { return v.value; }
template <class T> T nested(T a, T b) { return maximum(a, b); }
struct Value { int value; };
auto half(long long x) { return x / 2; }
auto count(int n) {
    if (!n) return 0;
    return 1 + count(n-1);
}
auto no_result() {}
static_assert(maximum(3, 7) == 7);
static_assert(maximum<long long>(3, 0x100000000LL) == 4294967296LL);
static_assert(sum_down(9) == 45);
static_assert(first_bit<unsigned long long>() == 1);
static_assert(sizeof(widen(2)) == 8 && sizeof(widen(2LL)) == 4);
static_assert(widen(2) == 3 && widen(2LL) == 9);
int main() {
    int a = 4, b = 7;
    swap_values(a, b);
    if (a != 7 || b != 4 || load_value(&a) != 7) return 1;
    long long high = 10000000000LL, low = 3LL;
    if (nested(high, low) != high || nested(a, b) != 7) return 2;
    if (half(high) != 5000000000LL || count(3) != 3) return 3;
    Value item = {42};
    if (get_field(item) != 42 || sum_down(5) != 15) return 4;
    no_result();
}
