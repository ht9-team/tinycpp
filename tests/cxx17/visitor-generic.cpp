#include <type_traits>

template<class... F> struct Visitor : F... { using F::operator()...; };
template<class... F> Visitor(F...) -> Visitor<F...>;
template<class T> struct Relay : T { using T::operator(); };
template<class T> struct Via : T {
    using T::operator();
    int operator()(int n) const { return n + 2; }
};
struct Box { int value; };
int calls;
int unlinked_visitor(int);
template<class T> T &get(T &v) { ++calls; return v; }

int main() {
    int bias = 40;
    auto exact = [](int n) { return n + 2; };
    auto other = [bias](auto n) { return n + bias; };
    Visitor visit{exact, other};
    static_assert(std::is_same_v<decltype(visit(2L)), long>);
    if (visit(40) != 42 || visit(2L) != 42 || visit(2.0) != 42) return 1;
    if (get(visit)(40) != 42 || get(visit)(2L) != 42 || calls != 2) return 2;
    const Visitor<decltype(other), decltype(exact)> reverse{other, exact};
    if (reverse(40) != 42 || reverse.operator()(2L) != 42) return 3;
    Relay<decltype(visit)> again{visit};
    if (again(40) != 42 || again(2L) != 42) return 4;
    Via<decltype(other)> extended{other};
    if (extended(40) != 42 || extended(2L) != 42) return 5;

    // The losing template would fail if its body were instantiated for int.
    auto field = [](auto item) { return item.value; };
    Visitor fields{field, exact};
    Box box{42};
    if (fields(40) != 42 || fields(box) != 42) return 6;
    auto unused = [](auto x) -> int { return unlinked_visitor(x); };
    Visitor skip{exact, unused};
    if (skip(40) != 42) return 7;

    auto any = [](auto... xs) { return 40 + sizeof...(xs); };
    auto read = [](auto x) -> decltype(x.value) { return x.value; };
    Visitor probe{any, read};
    if (probe(box) != 42 || probe(1) != 41 || probe(2, 3L) != 42 || probe() != 40) return 8;
    auto fixed = [](int n, auto x) { return n + x; };
    Visitor pair{any, fixed};
    if (pair(22, 20L) != 42 || pair(1, 2, 3) != 43) return 9;
    auto update = [bias](auto x) mutable { return bias += x; };
    Visitor change{update, any};
    if (change(1) != 41 || change(1) != 42) return 10;
    const auto &frozen = change;
    if (frozen(77) != 41) return 11;
    return 0;
}
