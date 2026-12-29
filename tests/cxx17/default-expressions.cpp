int created;
int destroyed;
int calls;
int source = 40;
int next() { return ++calls; }
int read(int n = next()) { return n; }
int increment(int &p = source) { return ++p; }
struct Tick {
    int n;
    Tick() : n(++created) {}
    ~Tick() { ++destroyed; }
};
int use(const Tick &tick = Tick()) {
    if (destroyed + 1 != created) return -1;
    return tick.n;
}
template<class T> struct Event {
    T n;
    Event(int first, const T &other, const Tick &tick = Tick())
        : n(first + other + tick.n) {}
};
struct Late {
    int n;
    template<class T> explicit Late(T);
    template<class T> Late(T *, int);
};
int before() {
    int n = 20;
    Late a(22L);
    Late b(&n, 0);
    return a.n + b.n;
}
template<class U> Late::Late(U *p, int k) : n(*p + k) {}
template<class V> Late::Late(V value) : n(value) {}
template<class T> struct Empty {};
Empty(...) -> Empty<int>;
Empty empty = {};
int main() {
    int source = 7;
    if (read() != 1 || read(42) != 42 || read() != 2 || calls != 2) return 1;
    if (increment() != 41 || increment() != 42 || source != 7) return 2;
    if (use() != 1) return 3;
    if (created != 1 || destroyed != 1) return 4;
    Event event = {20, 20};
    if (event.n != 42 || created != 2 || destroyed != 2) return 5;
    if (before() != 42) return 6;
    Late a(19);
    Late b(&a.n, 4);
    if (a.n + b.n != 42) return 7;
    Empty<int> *p = &empty;
    return p != &empty;
}
