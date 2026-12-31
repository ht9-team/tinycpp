template<class T> struct Box {
    T value;
    Box() : value(T::missing) {}
    constexpr explicit Box(T n) : value(n) {}
    constexpr T get() const { return value; }
    int unused() const { return value.absent(); }
    static int wrong() { return T::missing; }
    static T twice(T n) { return n + n; }
    int chain(int n) const { return n ? chain(n - 1) : get(); }
};
constexpr Box<int> answer(42);
static_assert(answer.get() == 42);
static_assert(sizeof(Box<long>) == sizeof(long));
using Unevaluated = decltype(Box<int>::wrong());

template<class... Args> struct Count {
    static int add(Args... xs) { return (0 + ... + xs); }
    static int size() { return sizeof...(Args); }
    int unused(Args... xs) { return (xs.missing() + ...); }
};

template<class T> struct Pointer {
    T *ptr;
    T *next() const { return ptr + 1; }
    int unavailable() { return T::missing; }
};
struct Item { Pointer<Item> link; int value; };

int main() {
    Box<int> b(42);
    int (*p)(int) = &Box<int>::twice;
    int (Box<int>::*m)(int) const = &Box<int>::chain;
    if (p(21) != 42 || (b.*m)(3) != 42) return 1;
    if (Count<int,long>::size() != 2 || Count<int,long>::add(40,2) != 42) return 2;
    if (Count<>::size() || Count<>::add()) return 3;
    Item a[2]{};
    a[0].link.ptr = a;
    a[1].value = 42;
    return a[0].link.next()->value != 42;
}
