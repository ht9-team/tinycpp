template<class T> struct Meter {
    T base;
    template<class U> explicit Meter(U);
    template<class U> T add(U) &;
    template<class U> T add(U) const &;
    template<class U> bool operator==(const U &) const;
    template<class U> U operator()(U) const;
    template<class U> static constexpr int width() noexcept;
    template<class U = T> U copy() const;
};

int early(Meter<int> &m) { return m.add(2); }

template<typename A> template<typename B>
A Meter<A>::add(B n) & { return base + n; }
template<class T> template<class V>
T Meter<T>::add(V n) const & { return base + n + 1; }
template<class A> template<class B>
Meter<A>::Meter(B n) : base(n) {}
template<class X> template<class Y>
bool Meter<X>::operator==(const Y &v) const { return base == v; }
template<class A> template<class U>
U Meter<A>::operator()(U n) const { return n + base; }
template<class X> template<class Y>
constexpr int Meter<X>::width() noexcept { return sizeof(X) + sizeof(Y); }
template<class T> template<class U>
U Meter<T>::copy() const { return static_cast<U>(base); }

static_assert(Meter<int>::width<long>() == 12);
static_assert(Meter<long>::width<long>() == 16);
int main() {
    Meter<int> a(40L);
    const Meter<int> &b = a;
    if (early(a) != 42 || a.add(2L) != 42 || b.add(1L) != 42) return 1;
    if (!(a == 40L) || a(2L) != 42 || a.copy() != 40) return 2;
    Meter<long> c(4000000000L);
    if (c.add(2) != 4000000002L || sizeof(c.copy()) != 8) return 3;
    if (a.copy<long>() != 40 || sizeof(a.copy<long>()) != 8) return 4;
    return 0;
}
