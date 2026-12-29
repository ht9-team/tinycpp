template<class A, typename B> constexpr auto add(A x, B y) { return x + y; }
template<typename A, class B> B &select_second(A, B &value) { return value; }
template<int N> constexpr int factorial() {
    if constexpr (N == 0) return 1;
    else return N * factorial<N - 1>();
}
template<auto N> constexpr auto value_of() { return N; }
template<bool B> constexpr int choice() {
    if constexpr (B) return 42;
    else return 17;
}
template<class T, int N> constexpr T scale(T x) { return x * N; }
template<int N> void require_zero() { static_assert(N == 0); }
template<class T> int checked(T x) { static_assert(sizeof(T) == 4); return x; }
template<class T, int N> struct Buffer { T data[N]; };
constexpr int extent = 2;
static_assert(factorial<5>() == 120);
static_assert(factorial<0>() == 1);
static_assert(value_of<-12>() == -12);
static_assert(sizeof(value_of<true>()) == sizeof(bool));
static_assert(sizeof(value_of<1>()) == sizeof(int));
static_assert(sizeof(value_of<1L>()) == sizeof(long));
static_assert(value_of<0xffffffffffffffffULL>() == 0xffffffffffffffffULL);
static_assert(add(1, 2LL) == 3 && sizeof(add(1, 2LL)) == 8);
static_assert(add<long>(1, 2) == 3);
static_assert(choice<false>() == 17 && choice<true>() == 42);
static_assert(scale<long, extent + 1>(14L) == 42);
struct Item { int key, value; };
template<int N> int sum_rows() {
    Item data[2] = {{N, 1}, {N, 2}};
    auto total = [](auto &rows) {
        int result = 0;
        for (auto &[a, b] : rows) result += a + b;
        return result;
    };
    Item other[1] = {{N, 3}};
    return total(data) + total(other);
}
int main() {
    if (sum_rows<12>() != 42) return 3;
    if constexpr (false) {
        require_zero<sizeof(int *)>();
        checked(3LL);
        checked(42);
    }
    Buffer<int, extent + 1> buf = {{3, 6, 9}};
    Buffer<int, 3> &ref = buf;
    select_second(0L, ref.data[1]) = checked(42);
    if (buf.data[1] != 42 || factorial<4>() != 24) return 1;
    if (scale<int, -2>(-21) != 42) return 2;
    return add<int, long>(20, 22) != 42;
}
