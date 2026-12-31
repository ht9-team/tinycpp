// A private base can expose selected names without changing the owner
// of each function template specialization.
struct Pad { long space; };
struct Engine {
protected:
    int bias;
    template<class T> int apply(T value) const;
    template<class T> static int apply(T *p);
    template<int N> int add(int n) const { return n + N + bias; }
    template<class T> int read(T n) & { return bias + n; }
    template<class T> int read(T n) const & { return bias - n; }
};
struct Meter : Pad, private Engine {
    using Engine::apply, Engine::add, Engine::read;
    int apply(int n) const { return n * 2; }
    void set(int n) { bias = n; }
    int inside() const { return apply(21) + apply<int>(2); }
    static int from(int *p) { return apply(p); }
};
int early(const Meter &m) { return m.apply(2L); }
template<class U> int Engine::apply(U n) const { return bias + n; }
template<class U> int Engine::apply(U *p) { return 2 * *p; }

struct Local : Meter {
    using Meter::apply;
    template<class V> int apply(V n) const { return Meter::apply<V>(n) + 1; }
};
struct Again : Local { using Local::apply; };
template<class M> int call(const M &m, int *p) {
    return m.template apply<long>(1) + M::template apply<int>(p);
}

struct General {
    template<class T> int select(T n) const { return n + 1; }
};
struct Pointer {
    template<class T> static int select(T *p) { return *p + 2; }
};
template<class... Bases> struct Group : Bases... { using Bases::select...; };
struct ByValue : Pointer {
    template<class T> int select(T n) const { return n + 1; }
    using Pointer::select;
};
struct Candidate {
    template<class T, class U = typename T::value_type> int choose(T n) const { return n.value; }
    template<class T> int unused(T n) const { return n.missing; }
};
struct Filter : Candidate {
    using Candidate::choose, Candidate::unused;
    int choose(...) const { return -1; }
    int unused(int n) const { return n + 2; }
};
struct Box { using value_type = int; int value; };
int calls;
Meter &get(Meter &m) { ++calls; return m; }
int main() {
    Meter m{};
    m.set(40);
    int n = 21;
    if (get(m).apply(&n) != 42 || calls != 1 || Meter::from(&n) != 42) return 1;
    if (get(m).apply(2L) != 42 || calls != 2 || early(m) != 42) return 2;
    if (m.inside() != 84 || m.apply(21) != 42 || m.apply<>(2) != 42 || m.add<1>(1) != 42) return 3;
    const Meter &fixed = m;
    if (m.read(2) != 42 || fixed.read(-2) != 42) return 4;
    Again a{};
    a.set(40);
    if (a.apply(1L) != 42 || a.apply(21) != 42 || Again::apply(&n) != 42 || call(a, &n) != 84) return 5;
    Group<General, Pointer> group;
    ByValue other;
    int value = 40;
    if (group.select(&value) != 42 || group.select(41) != 42 ||
        other.select(&value) != 42 || other.select(41) != 42) return 6;
    Filter f;
    if (f.choose(42) != -1 || f.choose(Box{42}) != 42 || f.unused(40) != 42) return 7;
    return 0;
}
