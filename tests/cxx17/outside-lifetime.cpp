// A call can appear before any out-of-class definition. The declarations
// already determine layout, overload selection and scope-exit cleanup.
int live, destroyed;
template<class T> struct Handle {
    T value;
    explicit Handle(T);
    Handle();
    ~Handle();
    T read() const;
};
int early() {
    Handle<int> item(42);
    return live == 1 ? item.read() : -1;
}
template<typename U> Handle<U>::Handle(U start) : value{start} { ++live; }
template<class X> Handle<X>::Handle() : Handle(40) { value += 2; }
template<class V> Handle<V>::~Handle() { --live; destroyed += value; }
template<class R> R Handle<R>::read() const { return value; }

template<class T, int N> struct Offset {
    T value;
    constexpr explicit Offset(T) noexcept;
    constexpr Offset();
    constexpr T get() const;
};
template<class A, int K> constexpr Offset<A,K>::Offset(A n) noexcept : value(n + K) {}
template<class U, int P> constexpr Offset<U,P>::Offset() : Offset(40) {}
template<class U, int P> constexpr U Offset<U,P>::get() const { return value; }
constexpr Offset<int,2> result{};
static_assert(result.get() == 42 && Offset<long,1>(41).get() == 42);

template<class T> struct Defaulted {
    T value = 42;
    Defaulted();
    Defaulted(const Defaulted &);
    ~Defaulted();
};
template<class U> Defaulted<U>::Defaulted() = default;
template<class U> Defaulted<U>::Defaulted(const Defaulted &other) = default;
template<class U> Defaulted<U>::~Defaulted() = default;

int main() {
    if (early() != 42 || live || destroyed != 42) return 1;
    {
        Handle<int> a;
        Handle<long> b(42);
        if (live != 2 || a.read() != 42 || b.read() != 42) return 2;
    }
    if (live || destroyed != 126) return 3;
    Defaulted<int> a;
    Defaulted<int> b(a);
    a.value = 0;
    return b.value != 42;
}
