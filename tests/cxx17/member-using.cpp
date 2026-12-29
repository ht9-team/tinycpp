struct Prefix { long padding; };
struct Core {
protected:
    using Count = int;
    static constexpr int factor = 2;
    static int scale(int n) { return n * factor; }
    int value;
    int *location() { return &value; }
    int read() { return value; }
    int read() const { return -1; }
    int pick(int n) const { return n + 1; }
};
class View : private Prefix, private Core {
public:
    using Core::value, Core::location, Core::read;
    using Core::Count, Core::scale, Core::factor;
    using Core::pick;
    int read() const { return value + 1; }
    int pick(long n) const { return (int)n + 2; }
};
struct More : View {
    void update(int n) { View::value = n; }
};
struct Integers { int choose(int) const { return 20; } };
struct Reals { int choose(double) const { return 22; } };
template<class... Base> struct Combine : private Base... {
    using Base::choose...;
};
template<class T> struct Expose : private T {
    using typename T::Count;
    using T::value;
};
static_assert(View::factor == 2 && sizeof(View::Count) == sizeof(int));
static_assert(sizeof(Combine<>) == 1);
int calls;
More &visit(More &v) { ++calls; return v; }
int main() {
    More item{};
    item.update(41);
    const View &cv = item;
    if (item.read() != 41 || cv.read() != 42) return 1;
    if (item.location() != &item.value || (char *)item.location() - (char *)&item != 8) return 2;
    if (cv.pick(41) != 42 || cv.pick(40L) != 42) return 3;
    if (View::scale(21) != 42 || visit(item).scale(3) != 6 || calls != 1) return 4;
    if (visit(item).read() != 41 || calls != 2) return 5;
    Combine<Integers, Reals> combined;
    if (combined.choose(0) + combined.choose(0.5) != 42) return 6;
    Expose<Core> exposed;
    Expose<Core>::Count n = 42;
    exposed.value = n;
    return exposed.value != 42;
}
