struct Parent {
    int n;
    Parent(int x) : n(x) {}
    Parent(const Parent &other, int delta = 1) : n(other.n + delta) {}
};
struct Child : Parent {
    using Parent::Parent;
    int extra = 2;
};
struct Forward;
struct Source {
    int n;
    Source(int x) : n(x) {}
    Source(const Forward &, int = 1);
};
struct Forward : Source {
    using Source::Source;
};
Source::Source(const Forward &other, int k) : n(other.n + k) {}
struct Generic {
    int n;
    Generic(int x) : n(x) {}
    template<class T> Generic(T &&x) : n(x.missing()) {}
};
struct View : Generic {
    using Generic::Generic;
    View(const View &other) : Generic(other.n + 1) {}
};
int main() {
    Parent p(40);
    Child a(p, 2);
    Child b(a);
    if (a.n != 42 || b.n != 43 || b.extra != 2) return 1;
    Forward c(40);
    Forward d(c);
    Forward e(c, 2);
    if (d.n != 40 || e.n != 42) return 2;
    View v(41);
    View w(v);
    return w.n != 42;
}
