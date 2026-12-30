// Result deduction must not instantiate a losing body.
struct Source {
    int n;
    template<class T> operator T() const { return static_cast<T>(n); }
    operator int() const { return n + 1; }
    int named() const { return operator int(); }
};
struct Lazy {
    template<class T> operator T() const { return T::missing; }
    operator int() const { return 42; }
};
struct PointerSource {
    int *p;
    template<class T> operator T() const { return T::missing; }
    template<class T> operator T *() const { return p; }
};
struct Reference {
    int *p;
    template<class T> operator T &() & { return *p; }
    template<class T> operator const T &() const & { return *p; }
    template<class T> operator T &&() && { return static_cast<T &&>(*p); }
};
struct Locked {
    int n;
    template<class T> explicit operator T() const { return n; }
};
struct Declared {
    int n;
    template<class T> operator T() const;
};
template<class T> struct Box { T value; };
template<class A, class B> struct Pair { A a; B b; };
struct Factory {
    int n;
    template<class T> operator Box<T>() const { return Box<T>{static_cast<T>(n)}; }
    template<class X, class Y> operator Pair<Y, X>() const {
        return Pair<Y, X>{static_cast<Y>(n), static_cast<X>(n + 1)};
    }
};
struct Handle {
    Box<int> *p;
    template<class T> operator Box<T> &() const { return *p; }
};
struct Qualified {
    template<class T> operator T() & { return 40; }
    template<class T> operator T() && { return 42; }
};
struct Constant {
    template<class T> constexpr operator T() const { return 42; }
};
constexpr long answer = Constant{};
static_assert(answer == 42);

int read(long n) { return n; }
int read(...) { return -1; }
int from_box(Box<long> b) { return b.value; }
int from_box(...) { return -1; }
int modify(int &v) { return ++v; }
int move_from(int &&v) { return ++v; }
Box<int> produce(Factory f) { return f; }

int main() {
    Source s{41};
    int n = s;
    long l = s;
    double d = s;
    if (n != 42 || l != 41 || d != 41.0 || s.named() != 42) return 1;
    if (read(s) != 41 || s.operator long() != 41 || static_cast<int>(Lazy{}) != 42) return 2;
    PointerSource ptr{&n};
    int *p = ptr;
    const int *cp = ptr;
    if (p != &n || cp != p || ptr.operator int *() != p) return 3;
    Reference ref{p};
    int &alias = ref;
    const Reference &fixed = ref;
    const int &view = fixed;
    if (&alias != p || &view != p || &ref.operator int &() != p) return 4;
    if (modify(ref) != 43 || move_from(Reference{p}) != 44 || view != 44) return 5;
    Locked key{42};
    if (static_cast<long>(key) != 42 || key.operator int() != 42) return 6;
    Declared declared{42};
    if (read(declared) != 42 || declared.operator int() != 42) return 7;
    Factory factory{41};
    Box<int> box = factory;
    Pair<short, long> pair = factory;
    if (box.value != 41 || pair.a != 41 || pair.b != 42) return 8;
    if (from_box(factory) != 41 || produce(factory).value != 41) return 9;
    const Box<long> &b = factory;
    if (b.value != 41 || static_cast<Box<int> >(factory).value != 41) return 10;
    Handle h{&box};
    Box<int> &slot = h;
    slot.value = 42;
    if (&slot != &box || static_cast<Box<int> &>(h).value != 42) return 11;
    Qualified q;
    if (read(q) != 40 || read(Qualified{}) != 42) return 12;
    return 0;
}

// Both specializations used above have to be completed by this definition.
template<class U> Declared::operator U() const { return static_cast<U>(n); }
