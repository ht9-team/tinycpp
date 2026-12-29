#include "inheritance.h"
struct Empty {};
struct WithEmpty : Empty { int n; };
struct Again : Empty { Empty member; int n; };
struct Only : Empty, Right {};
struct Hide : Right {
    int value;
    int sum() const { return value + Right::read(); }
};
class Public : public Right { public: int twice() const { return unit * value; } };
template<class T> struct Data { T n; };
template<class T> struct Layer : Data<T> { T get() const { return this->n; } };
struct A : Empty {};
struct B : Empty {};
struct Repeated : A, B {};
static_assert(sizeof(WithEmpty) == 4 && sizeof(Again) == 8 && sizeof(Repeated) == 2);
static_assert(sizeof(Both) == 16 && sizeof(More) == 24 && alignof(More) == 8);
static_assert(Both::unit == 2 && sizeof(Both::Index) == sizeof(int));
constexpr Both original = {{1.5}, {40}, 1};
static_assert(original.weight == 1.5 && original.value == 40 && original.extra == 1);
struct Secret : private Right {
    Secret(int n) : Right{n} {}
    friend int bump(Secret &s) {
        auto &[n] = s;
        return ++n;
    }
    int via_lambda() { return [this] { return value; }(); }
    int via_pointer() { int Right::*p = &Secret::value; return this->*p; }
};
template<class... T> class HiddenPack : private T... {
public:
    int sum() { return (int)this->weight + this->value; }
    void init() { this->weight = 19.; this->value = 23; }
};
struct Visible : Right {};
struct Shared : Secret, Visible {
    Shared() : Secret(5), Visible{} {}
};
static_assert(__is_base_of(Right, Enclosed) && __is_base_of(Right, Last));
static_assert(sizeof(Enclosed) == 16 && Shared::unit == 2);
int main() {
    Both b{{1.5}, {40}, 1};
    if (b.total() != 42 || b.read() != 40 || b.Right::value != 40) return 1;
    Right *p = &b;
    if (p != right_of(&b) || &right_ref(b) != p || whole(p) != &b || p != &b) return 2;
    if (right_of(nullptr) || whole(nullptr)) return 3;
    if ((char *)p - (char *)&b != 8) return 4;
    Right &r = b;
    r.add(2);
    if (b.value != 42 || take_right(b) != 42 || slice(b).value != 42) return 5;
    if (&static_cast<Both &>(r) != &b || &static_cast<Right &>(b) != p) return 6;
    Both changed = shift(b, 3);
    if (changed.weight != 2. || changed.value != 45 || changed.extra != 1) return 7;
    More m{{{2.}, {8}, 3}, 10};
    More out = update(m);
    if (out.value != 9 || out.tail != 13 || select_base(m) != 2 || select_base(r) != 1) return 8;
    Only single{{}, {20}};
    auto &[v] = single;
    v += 1;
    if (&v != &single.value || v != 21) return 9;
    Hide hidden{{23}, 19};
    if (hidden.sum() != 42 || hidden.Right::value != 23) return 10;
    Public pub{{21}};
    if (pub.twice() != 42) return 11;
    Layer<long> layer{{42L}};
    if (layer.get() != 42) return 12;
    Repeated repeated;
    A *a = &repeated;
    B *other = &repeated;
    if (static_cast<Empty *>(a) == static_cast<Empty *>(other)) return 13;
    Right *choice = b.extra ? &b : p;
    if (choice != p) return 14;
    Enclosed e(40);
    Right *rp = e.address();
    if ((char *)rp - (char *)&e != 8 || e.weight != 1.5) return 15;
    if (Enclosed::recover(rp) != &e || Enclosed::recover(nullptr)) return 16;
    if (edit(e) != 41 || e.inspect() != 42 || rp->read() != 41) return 17;
    Last last(20);
    last.expose().add(1);
    if (last.read_twice() != 42) return 18;
    Secret s(41);
    if (bump(s) != 42 || s.via_lambda() != 42 || s.via_pointer() != 42) return 19;
    HiddenPack<Left, Right> pack;
    pack.init();
    if (pack.sum() != 42) return 20;
    return 0;
}
