template<class T> struct Box { T value; };
template<class T> struct Pad { T value; T extra; };

template<template<class> class F, class T>
int read(const F<T> &a) { return a.value + sizeof(F<T>); }
template<class T, template<typename> typename F>
int join(const F<T> &a, const F<T> *b) { return a.value + b->value; }
template<class T, template<class> class F = Box>
F<T> make(T value) { return F<T>{value}; }
template<template<class> class F>
int size_of() { return sizeof(F<int>); }
template<class T, template<class> class F>
int offset(F<T> v);
template<class A, template<typename> typename B>
int offset(B<A> v) { return sizeof(B<A>) + v.value; }

int main() {
    Box<int> first{38};
    Pad<long> second{26, 1};
    if (read(first) != 42 || read(second) != 42) return 1;
    if (read<Box>(first) != 42 || read<Pad, long>(second) != 42) return 2;
    Box<int> four{4};
    if (join(first, &four) != 42 || join<int, Box>(first, &four) != 42) return 3;
    if (offset(first) != 42 || offset(second) != 42) return 4;
    if (size_of<Box>() != 4 || size_of<Pad>() != 8) return 5;
    Box<int> a = make(42);
    Pad<long> b = make<long, Pad>(42L);
    if (a.value != 42 || b.value != 42 || b.extra != 0) return 6;
    return 0;
}
