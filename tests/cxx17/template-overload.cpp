template<class T> constexpr int kind(T) { return 1; }
template<class T> constexpr int kind(T *) { return 2; }
template<class T> constexpr int kind(const T *) { return 3; }
template<class T> constexpr int kind(T, T) { return 4; }
template<class A, class B> constexpr int kind(A, B) { return 5; }
static_assert(kind(42) == 1 && kind(2, 3) == 4 && kind(1, 3L) == 5);

int ordinary(int) { return 6; }
template<class T> int ordinary(T) { return 7; }
template<class T> int later(T) { return 8; }
int later(long) { return 9; }

template<class... Ts> int tail(Ts... xs) { return 10 + sizeof...(xs); }
template<class T> int tail(T) { return 20; }
template<class T> int tail(T, int) { return 30; }

template<class T> int route(T *);
template<class T> int route(T);
int early(int *p) { return route(p) + route(*p); }
template<class X> int route(X x) { return x; }
template<class X> int route(X *p) { return *p + 2; }

struct WithType { using value_type = long; };
struct WithoutType {};
template<class T, class U = typename T::value_type>
int inspect(T *) { return sizeof(U); }
template<class T> int inspect(T) { return -1; }

// The generic body is invalid for pointers. Only its signature is needed.
template<class T> auto lazy(T v) { return v.read(); }
template<class U> auto lazy(U *p) { return *p; }

template<class T> int choose(T &&) { return 1; }
template<class T> int choose(T &) { return 2; }

template<class T> void pick();
template<class T> void pick(int);
template<class T = int, decltype(auto) = &pick<T>> int fallback() { return -1; }
template<class = int> int fallback() { return 42; }

template<class T> int inc(T n) { return n + 1; }
template<class T = int, decltype(auto) F = &inc<T>> int apply() { return F(41); }

template<class T> struct Cell {
    T data;
    T &get() const { return data; }
};
template<class T> struct Other { T data; };
template<class T> int identify(T) { return 1; }
template<class T> int identify(Cell<T>) { return 2; }
template<class T> int identify(Other<T>) { return 3; }
template<class T, class U> int join(Cell<T> &a, const Other<U> &b) {
    return a.data + b.data;
}
template<class T> int unwrap(Cell<T> *p) { return p->data; }
template<class T> auto writer(Cell<T> c) {
    return [&out = c.get()](auto n) { out += n; return out; };
}

int calls;
int *once(int *p) { ++calls; return p; }
int main() {
    int n = 20;
    const int c = 3;
    if (kind(once(&n)) != 2 || calls != 1 || kind(&c) != 3) return 1;
    if (kind<int>(&n) != 2 || kind<int>(n) != 1 || early(&n) != 42) return 2;
    if (ordinary(1) != 6 || ordinary(1L) != 7 || ordinary<>(1) != 7) return 3;
    if (later(1) != 8 || later(1L) != 9 || later<long>(1) != 8) return 4;
    if (tail() != 10 || tail(3) != 20 || tail(3, 4) != 30 || tail(1, 2, 3) != 13) return 5;
    WithType yes;
    WithoutType no;
    if (inspect(&yes) != 8 || inspect(&no) != -1 || inspect(&n) != -1) return 6;
    if (lazy(&n) != 20 || choose(n) != 2 || choose(1) != 1) return 7;
    auto callback = &inc<int>;
    Cell<int &> cell{n};
    Other<long> other{22L};
    if (identify(cell) != 2 || identify(other) != 3 || identify(7) != 1) return 9;
    if (join(cell, other) != 42 || unwrap(&cell) != 20) return 10;
    auto write = writer(cell);
    if (write(22) != 42 || n != 42) return 11;
    if (callback(41) != 42 || apply() != 42 || fallback() != 42) return 8;
    return 0;
}
