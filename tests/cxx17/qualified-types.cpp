struct Base {
    virtual int run() const { return 0; }
    int bias;
};
struct Prefix {
    virtual int first() const { return -1; }
    long pad;
};
int rate = 2;
int scale(int n) { return n * rate; }
namespace metric {
    template<class T> struct Reading {
        T value;
    };
}
namespace detail {
    int rate = 100;
    int scale(int n) { return n + rate; }
    struct Base { int unrelated; };
    struct Derived : Prefix, public ::Base {
        int rate;
        int run() const override {
            ::metric::Reading<int> r{rate};
            return ::scale(r.value) + ::rate + bias;
        }
        class ::Base &self() { return *this; }
    };
    int check(int rate) { return ::rate + rate + scale(1); }
}
__attribute__((noinline)) int dispatch(const ::Base &b) { return b.run(); }

template<class T> struct Box {
    int n;
    Box(int x) : n(x) {}
    template<class U> Box(const Box<U> &other) : n(other.n + 1) {}
    int read(const class Box<long> &other) const { return other.n; }
};

int main() {
    detail::Derived d;
    d.rate = 19;
    d.bias = 2;
    if (dispatch(d.self()) != 42 || detail::check(5) != 108) return 1;
    Box<int> a(41);
    if (a.read(a) != 42) return 2;
    struct ::metric::Reading<long> r{42};
    return r.value != 42;
}
