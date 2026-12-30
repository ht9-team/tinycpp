// Context selects the exact prototype, independent of declaration order.
using Unary = int (*)(int);
using Signature = int(int);
int add(int v) { return v + 2; }
int add(double v) { return 0; }
template<class T> T twice(T v) { return v + v; }
template<class T> T create() { return static_cast<T>(42); }
template<class T> int pick(T) { return T::unused; }
template<class T> int pick(T *p) { return *p; }
template<class T> int choose(T) { return 1; }
int choose(int v) { return v + 1; }
template<class T> int future(T v);
template<int (*Fn)(int)> int apply(int v) { return Fn(v); }
int run(Unary op, int n) { return op(n); }
Unary get() { return twice; }
Unary global = &add;
Unary late = future;
struct Acc {
    int n;
    template<class T> int plus(T x) & { return n + x; }
    template<class T> int plus(T x) const & { return n - x; }
    template<class T> int plus(T x) && { return n * x; }
    template<class T> static int bump(T v) noexcept { return v + 2; }
    template<int K> int constant() const { return n + K; }
    template<class T> int read(T) const { return T::unused; }
    template<class T> int read(T *p) const { return n + *p; }
    template<int> int token() { return 42; }
    template<int> long token() { return 43L; }
};
using Mutable = int (Acc::*)(int) &;
using Fixed = int (Acc::*)(int) const &;
using Moving = int (Acc::*)(int) &&;
template<class R, class C> int invoke(C &obj, R C::*p) { return (obj.*p)(2); }
template<class R> int get_field(Acc &obj, R Acc::*p) { return obj.*p; }
template<Mutable Fn> int call(Acc &obj) { return (obj.*Fn)(2); }
struct Prefix { long cookie; };
struct Payload { int x; };
struct Combined : Prefix, Payload {
    template<class T> int sum(T a) const { return x + cookie + a; }
};
using BaseFn = int (Payload::*)(int) const;
using DerivedFn = int (Combined::*)(int) const;
namespace Widgets {
    struct Item { int n; };
    struct Reader {
        int read(Item *x) const { return x->n; }
        int check(Item *x);
    };
}
int Widgets::Reader::check(Item *x) {
    typedef int (Reader::*Handler)(Item *) const;
    Handler h = &Reader::read;
    return (this->*h)(x);
}
struct Item { int other; };

struct Mixed {
    int n;
    static int f(int);
    int f() const;
    int g(long) const;
    static int g(int);
    int check() const {
        Unary cb = f;
        return f() + cb(18) + g(0);
    }
};
int Mixed::f() const { return n; }
int Mixed::f(int v) { return v + 2; }
int Mixed::g(int v) { return v + 1; }
int Mixed::g(long v) const { return n + v; }
int visits;
Mixed &visit(Mixed &obj) { ++visits; return obj; }
class Access {
public:
    static int f(int n) { return n + 2; }
private:
    int f();
};

int main() {
    if (global(40) != 42 || late(40) != 42 || run(add, 40) != 42) return 1;
    Unary ptr = &twice;
    if (ptr(21) != 42 || get()(21) != 42 || apply<add>(40) != 42) return 2;
    ptr = choose;
    if (ptr(41) != 42 || apply<&twice>(21) != 42) return 3;
    ptr = &choose<>;
    if (ptr(41) != 1) return 4;
    Signature &ref = add;
    long (*make)() = create;
    if (ref(40) != 42 || make() != 42) return 5;
    int n = 42;
    int (*select)(int *) = &pick;
    if (select(&n) != 42) return 6;
    Acc obj{40};
    Mutable plus = &Acc::plus;
    Fixed minus = &Acc::plus<int>;
    Moving times = &Acc::plus<>;
    if (invoke(obj, plus) != 42 || invoke(obj, minus) != 38) return 7;
    if ((Acc{21}.*times)(2) != 42 || call<&Acc::plus>(obj) != 42) return 8;
    auto extra = &Acc::constant<2>;
    if ((obj.*extra)() != 42 || get_field(obj, &Acc::n) != 40) return 9;
    int (Acc::*read)(int *) const = &Acc::read;
    if ((obj.*read)(&n) != 82) return 10;
    int (Acc::*a)() = &Acc::token<0>;
    long (Acc::*b)() = &Acc::token<0>;
    if ((obj.*a)() != 42 || (obj.*b)() != 43) return 11;
    Unary inc = &Acc::bump;
    if (inc(40) != 42 || run(Acc::bump<int>, 40) != 42) return 12;
    Combined combined;
    combined.cookie = 20;
    combined.x = 21;
    BaseFn part = static_cast<BaseFn>(&Combined::sum);
    DerivedFn all = part;
    if ((combined.*part)(1) != 42 || (combined.*all)(1) != 42) return 13;
    BaseFn empty = static_cast<BaseFn>(static_cast<DerivedFn>(nullptr));
    if (empty != nullptr) return 14;
    Widgets::Item item{42};
    Widgets::Reader reader;
    Item outer{1};
    if (reader.check(&item) != 42 || outer.other != 1) return 15;
    Mixed m{21};
    Unary by_name = Mixed::f;
    Unary by_address = &Mixed::f;
    int (Mixed::*method)() const = &Mixed::f;
    int (Mixed::*other)(long) const = &Mixed::g;
    if (by_name(40) != 42 || by_address(40) != 42 || (m.*method)() != 21) return 16;
    if (m.g(41) != 42 || m.g(21L) != 42 || (m.*other)(21) != 42) return 17;
    if (Mixed::f(40) != 42 || m.check() != 42 || apply<Mixed::f>(40) != 42) return 18;
    if (visit(m).f(40) != 42 || visits != 1 || visit(m).f() != 21 || visits != 2) return 19;
    Unary visible = &Access::f;
    if (Access::f(40) != 42 || visible(40) != 42) return 20;
    return 0;
}

template<class U> int future(U v) { return v + 2; }
