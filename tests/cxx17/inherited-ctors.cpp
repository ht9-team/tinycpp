// Access is checked on the selected base declaration. A private using
// declaration still exposes a public constructor.
int defaults;
int offset() { ++defaults; return 2; }
struct Source {
    int value;
    Source() : value(40) {}
    Source(int n, int delta = offset()) : value(n + delta) {}
    explicit Source(long n) : value(n - 1) {}
    Source(const Source &s) : value(s.value + 1) {}
private:
    Source(int *);
};
class View : public Source {
    using Source::Source;
public:
    int extra = value + 1;
};
struct Final : View {
    using View::View;
    int last = extra + 1;
};
struct Override : Source {
    using Source::Source;
    Override(long n) : Source(2, n) {}
};
struct Reverse : Source {
    Reverse(long n) : Source(2, n) {}
    using Source::Source;
};
struct Delegated : Source {
    using Source::Source;
    Delegated() : Delegated(20, 22) {}
};
struct Constant {
    int value;
    constexpr Constant(int n) noexcept : value(n) {}
};
struct Fixed : Constant {
    using Constant::Constant;
    int extra = 2;
};
constexpr Fixed answer(40);
static_assert(answer.value + answer.extra == 42);
Final make() { return 38; }
int main() {
    View empty;
    if (empty.extra != 41 || defaults) return 1;
    Final f = make();
    if (f.last != 42 || defaults != 1) return 2;
    View a{40}, b(43L), c(19, 23);
    if (a.value != 42 || b.value != 42 || c.value != 42 || defaults != 2) return 3;
    View copy = a;
    if (copy.value != 43 || copy.extra != 43 || defaults != 2) return 4;
    Override left(40L);
    Reverse right(40L);
    if (left.value != 42 || right.value != 42) return 5;
    Delegated d;
    if (d.value != 42 || defaults != 2) return 6;
    View *heap = new View(40);
    int value = heap->value;
    delete heap;
    return value != 42 || defaults != 3;
}
