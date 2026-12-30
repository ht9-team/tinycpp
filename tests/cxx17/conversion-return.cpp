// A named automatic object may be moved when building a different result.
struct Result { int n; };
int calls;
struct Source {
    int n;
    operator Result() & { ++calls; return {n}; }
    operator Result() && { ++calls; return {n + 2}; }
};
Result parameter(Source s) { return s; }
Result local() { Source s{40}; return ((s)); }
Result borrowed(Source &s) { return s; }
Result persistent() { static Source s{40}; return s; }
struct Holder { Source value; };
Result subobject(Holder h) { return h.value; }
Result choice(bool b, Source a, Source c) { return b ? a : c; }
Result dereference(Source *p) { return *p; }

struct Tracked {
    int n;
    Tracked(int v) : n(v) {}
    Tracked(const Tracked &) = delete;
    ~Tracked() { ++calls; }
    operator Result() && { return {n}; }
};
Result indirect(Tracked t) { return t; }
struct LeftOnly {
    operator Result() & { return {42}; }
};
Result retry(LeftOnly arg) { return arg; }
struct Input { int n; };
struct Sink {
    int n;
    Sink(Input &) : n(-1) {}
    Sink(Input &&x) : n(x.n) {}
};
Sink consume(Input in) { return in; }
Sink keep(Input &in) { return in; }
struct Copy {
    int n;
    Copy(Input &x) : n(x.n) {}
    Copy(const Input &) : n(-1) {}
};
Copy copy(Input in) { return in; }
struct Generic {
    int n;
    template<class U> Generic(U &&v) : n(v.n) {}
};
Generic forward(Input in) { return in; }

// An incomplete partial specialization must retain its own identity.
template<class T> struct Tag { int other; };
template<class T> struct Tag<T &>;
Tag<int &> *saved;
template<class U> struct Tag<U &> { U n; };
template<class T> struct Tag<T &>;
int main() {
    Source s{40};
    if (parameter(s).n != 42 || local().n != 42 || calls != 2) return 1;
    if (borrowed(s).n != 40 || persistent().n != 40) return 2;
    if (subobject(Holder{s}).n != 40 || choice(true, s, s).n != 40) return 3;
    if (dereference(&s).n != 40 || calls != 7) return 4;
    if (indirect(Tracked(42)).n != 42) return 5;
    if (calls != 8 || retry(LeftOnly{}).n != 42) return 6;
    Input in{42};
    if (consume(in).n != 42 || keep(in).n != -1) return 7;
    if (forward(in).n != 42) return 8;
    Tag<int &> tag{42};
    saved = &tag;
    if (saved->n != 42) return 9;
    int copied = copy(in).n;
    if (copied == -1) return 10; // Copy(const Input &) selected
    if (copied != 42) return 11;
    return 0;
}
