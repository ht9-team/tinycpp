#include <type_traits>

template<class T> struct Entry {
    T first;
    int second;
    template<class U> constexpr Entry(T a, U b) : first(a), second(static_cast<int>(b)) {}
};
template<class T> struct Outer {
    template<class U> struct Inner {
        U middle;
        T sum;
        template<class V> Inner(T a, U b, V c) : middle(b), sum(a + c) {}
    };
};
template<class T> struct Total {
    T value;
    template<class... U> Total(T n, U... rest) : value((n + ... + rest)) {}
};
struct Pick {
    int n;
    Pick(long) : n(1) {}
    template<class U> Pick(U) : n(2) {}
    template<class U> Pick(U *p) : n(*p) {}
};
struct Lazy {
    int n;
    template<class U> Lazy(U x) : n(x.missing()) {}
    Lazy(int v) : n(v) {}
};
struct Parent {
    int n;
    template<class T> explicit Parent(T n) : n(n) {}
};
struct Child : Parent {
    Parent extra;
    Child() : Parent(19), extra(23L) {}
};
struct Borrow {
    int *p;
    template<class U> explicit Borrow(U &&val) : p(&val) {}
};
struct Convert {
    int n;
    template<class U> Convert(U value) : n(value) {}
};
Convert converted() { return 42L; }
Entry global(20, 22.0);
constexpr Entry fixed{19L, 23};
static_assert(fixed.first + fixed.second == 42);
static_assert(std::is_same_v<decltype(global), Entry<int>>);
Outer<int>::Inner nested(20, 5.5, 22L);
static_assert(std::is_same_v<decltype(nested), Outer<int>::Inner<double>>);
int calls;
long once() { ++calls; return 22; }

int main() {
    Entry pair(20, once());
    Entry<int> explicit_type{21, 21L};
    if (pair.first + pair.second != 42 || calls != 1 || explicit_type.second != 21) return 1;
    if (global.first + global.second != 42 || nested.sum != 42 || nested.middle != 5.5) return 2;
    Outer<long>::Inner other(2L, 19, 40);
    if (other.sum != 42 || other.middle != 19) return 3;
    if (Outer<int>::Inner{20, 1L, 22}.sum != 42) return 10;
    int x = 42;
    Pick plain(1L), exact(1), pointer(&x);
    if (plain.n != 1 || exact.n != 2 || pointer.n != 42) return 4;
    Lazy selected(42);
    if (selected.n != 42) return 5;
    Child child;
    if (child.n + child.extra.n != 42) return 6;
    Borrow ref(x);
    ++*ref.p;
    if (x != 43) return 7;
    Convert by_copy = 42;
    Convert from_return = converted();
    if (by_copy.n != 42 || from_return.n != 42 || Convert{42L}.n != 42) return 8;
    Total values(12, 14L, 16);
    Total single(42L);
    if (values.value != 42 || single.value != 42) return 9;
    Entry copy = pair;
    pair.first = 0;
    return copy.first != 20 || copy.second != 22;
}
