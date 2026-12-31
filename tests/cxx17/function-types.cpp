template<class A, class B, class C> C sum(A a, B b, C c);
long early() { return sum(10, 12L, 20L); }
template<class X, class Y, class Z> Z sum(X x, Y y, Z z) { return x + y + z; }
template<class A, class B, class C, class D> D store(A a, B b, const C *p, D &out) {
    out = a + b + *p;
    return out;
}
template<class A, class B, class C = B, class D = C>
constexpr int width(A, B) { return sizeof(A) + sizeof(B) + sizeof(C) + sizeof(D); }
template<class A, class B, class C> int both(A, B, C a, C b) { return a + b; }
template<class A, class B, class C> C cast_sum(A a, B b) { return static_cast<C>(a + b); }
template<class T> struct Value { T n; };
template<class A, class B, class C>
int add(A a, B b, const Value<C> &v) { return a + b + v.n; }
struct Member {
    template<class A, class B, class C> C &pick(A, B, C &v) const { return v; }
};
template<class T> struct Simple { T value; };
template<class T> struct Multi { T value, multiplier; };
template<class T, template<class> class Field>
int convert(const Field<T> &field) {
    if constexpr (sizeof(Field<T>) == sizeof(T)) return field.value;
    else return field.value * field.multiplier;
}
static_assert(width(1, 2L) == 28);
static_assert(width<int, long, short>(1, 2L) == 16);
static_assert(width<int, long, short, int>(1, 2L) == 18);
int main() {
    if (early() != 42 || sum<int, long>(2, 20, 20L) != 42) return 1;
    long out = 0;
    int n = 29;
    if (store(10, 3L, &n, out) != 42 || out != 42) return 2;
    if (both(1, 2L, 19, 23) != 42 || both<int, long, int>(1, 2, 20, 22L) != 42) return 3;
    long (*fp)(int, int) = cast_sum;
    if (fp(20, 22) != 42 || add(19, 2L, Value<long>{21}) != 42) return 4;
    Member m;
    m.pick(1, 2, n) = 42;
    if (n != 42) return 5;
    if (convert(Simple<int>{42}) != 42 || convert(Multi<int>{21, 2}) != 42) return 6;
    return 0;
}
