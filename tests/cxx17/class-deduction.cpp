#include <utility>
#include <initializer_list>
#include <type_traits>

template<class T> struct Box {
    T value;
    constexpr Box(T v) : value(v) {}
};
template<class T> struct Borrow {
    T *ptr;
    explicit Borrow(T &v) : ptr(&v) {}
};
template<class L, class R> struct Entry {
    L left;
    R right;
    Entry(L l, R r) : left(l), right(r) {}
};
template<class T> struct Equal {
    T sum;
    Equal(T a, T b) : sum(a + b) {}
};
template<class T> struct Record { T n; };
template<class U> Record(U) -> Record<U>;
Record(short) -> Record<long>;
template<class T> struct Cell { T n; };
struct Prefix { long padding; };
struct Derived : Prefix, Cell<int> {};

template<class T> struct Series {
    T sum;
    Series(T a, T b) : sum(a - b) {}
    Series(std::initializer_list<T> values) : sum(0) {
        for (T value : values) sum += value;
    }
};
template<class T = int> struct Defaulted { T n = 42; };
template<class T = long> struct Constructed {
    T n;
    Constructed() : n(42) {}
};
Series global_series{1, 2, 39};
Defaulted global_default;
int order;
int mark(int n) { return ++order == n ? n : -1; }

Box global(42);
constexpr Box fixed{42L};
static_assert(fixed.value == 42);
static_assert(std::is_same_v<decltype(global), Box<int>>);
static_assert(std::is_same_v<decltype(fixed), const Box<long>>);
Cell<int> source{41};
Cell saved(source);
Derived derived{{7}, {42}};
Cell sliced(derived);
int calls;
int next_value() { ++calls; return 42; }
template<class T> auto wrap(T v) { return Box(v); }

int main() {
    Box b = next_value();
    Box c{b};
    Box d = c;
    static_assert(std::is_same_v<decltype(d), Box<int>>);
    if (global.value != 42 || d.value != 42 || calls != 1) return 1;
    if (Box{next_value()}.value != 42 || calls != 2 || wrap(42L).value != 42) return 2;
    source.n = 7;
    if (saved.n != 41 || sliced.n != 42) return 3;
    Borrow ref(saved.n);
    ++*ref.ptr;
    if (saved.n != 42) return 4;
    Entry pair{19, 23L};
    static_assert(std::is_same_v<decltype(pair), Entry<int, long>>);
    if (pair.left + pair.right != 42) return 5;
    Equal sum(21, 21);
    if (sum.sum != 42) return 6;
    short x = 42;
    Record r{x};
    static_assert(std::is_same_v<decltype(r), Record<long>>);
    Record other{42};
    static_assert(std::is_same_v<decltype(other), Record<int>>);
    if (r.n != 42 || other.n != 42) return 7;
    std::pair p{20, 22L};
    static_assert(std::is_same_v<decltype(p), std::pair<int, long>>);
    if (Box check{p.first + p.second}; check.value != 42) return 8;
    Series series{20, 22};
    Series difference(43, 1);
    Series<int> typed{20, 22};
    static_assert(std::is_same_v<decltype(series), Series<int>>);
    if (series.sum != 42 || difference.sum != 42 || typed.sum != 42) return 9;
    Series ordered = {mark(1), mark(2), mark(3)};
    if (ordered.sum != 6 || order != 3 || global_series.sum != 42) return 10;
    Defaulted d1;
    Defaulted d2{};
    Constructed d3;
    static_assert(std::is_same_v<decltype(d3), Constructed<long>>);
    if (d1.n != 42 || d2.n != 42 || d3.n != 42 || global_default.n != 42) return 11;
    return 0;
}
