// Ordinary and template operators must compete before any body is emitted.
struct Meter {
    int n;
    template<class T> Meter &operator+=(T amount) & {
        n += amount;
        return *this;
    }
    template<class I> int &operator[](I index) { return n; }
    template<class I> int operator[](I index) const { return n + index; }
    template<class T> int operator-(T x) const { return n - x; }
};
template<class T> int operator+(const Meter &m, T x) { return m.n + x; }
template<class T> int operator+(const Meter &m, T *x) { return m.n + *x; }
int operator+(const Meter &m, int x) { return m.n + x + 1; }
int operator-(const Meter &m, int x) { return m.n - x - 1; }
template<class T> int operator*(Meter, T) { return T::missing; }
int operator*(Meter, int) { return 42; }

template<class T> int operator++(T &m, int) { return m.n++; }

struct Item { using value_type = int; };
template<class T> typename T::value_type operator|(Meter, T *) { return 42; }
template<class T> int operator|(Meter, T) { return 7; }

namespace output {
struct Sink { int n; };
template<class T> Sink &operator<<(Sink &, const T &);
template<class A, class B> struct Pair { A a; B b; };
template<class A, class B> bool operator!=(const Pair<A,B> &x, const Pair<A,B> &y) {
    return x.a != y.a || x.b != y.b;
}
template<class A, class B> int reversed(const Pair<B,A> &x) {
    return sizeof(A) * 10 + sizeof(B);
}
}

int main() {
    Meter m{20};
    int n = 22;
    if (m + 21 != 42 || m + &n != 42 || m + 22L != 42) return 1;
    if (operator+<int>(m, 22) != 42 || operator+(m, 21) != 42) return 2;
    if (m - 1 != 18 || m - 1L != 19 || m * 1 != 42) return 3;
    if (&(m += 22) != &m || m.n != 42) return 4;
    m[0] = 40;
    const Meter &r = m;
    if (r[2L] != 42 || m.operator[]<int>(1) != 40) return 5;
    Item item;
    if ((m | &item) != 42 || (m | &n) != 7) return 6;
    output::Sink sink{0};
    if (&(sink << 20 << 22L) != &sink || sink.n != 42) return 7;
    output::Pair<int,long> a{1,2}, b{1,3};
    if (!(a != b) || a != a || output::reversed(a) != 84) return 8;
    if (m++ != 40 || m.n != 41) return 9;
    return 0;
}

// This definition must complete both previously selected specializations.
namespace output {
template<class U> Sink &operator<<(Sink &sink, const U &x) {
    sink.n += x;
    return sink;
}
}
