struct Plain {};
struct Sample { int value; };
struct Other { long count; };
struct WithType { using result = int; };
template<class T> auto read(T *p) -> decltype(p->value) { return p->value; }
template<class U> auto read(U *q) -> decltype(q->count) { return q->count; }
template<class T> int read(T) { return -1; }

template<class T> auto select(T *p) -> typename T::result { return 42; }
template<class T> int select(T) { return -2; }

int unlinked(int);
template<class T> auto speculative(T *v) -> decltype(v->missing) {
    return unlinked(v->missing);
}
template<class T> int speculative(T) { return 42; }

template<class T> auto pair_sum(T *a, typename T::result n) -> decltype(n + n) {
    return n + n;
}

int main() {
    Sample s{42};
    Other o{4000000000L};
    Plain p;
    WithType w;
    if (read(&s) != 42 || read(&o) != 4000000000L || read(&p) != -1) return 1;
    if (select(&w) != 42 || select(&p) != -2 || speculative(&p) != 42) return 2;
    int (*a)(Sample *) = &read<Sample>;
    long (*b)(Other *) = &read<Other>;
    if (a(&s) != 42 || b(&o) != 4000000000L) return 3;
    return pair_sum(&w, 21) != 42;
}
