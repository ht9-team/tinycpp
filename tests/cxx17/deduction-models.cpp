template<int N> struct Tag { int get() const { return N; } };
template<int N> struct Double { int get() const { return N * 2; } };
template<int N> struct Measure {
    int value;
    template<template<int> class Model>
    Measure(Model<N> x) : value(x.get()) {}
};
template<class T> struct Packet {
    T data;
    int code;
    template<class U, template<U u> class Key>
    Packet(T x, U y, Key<42> key) : data(x), code(key.get() + y) {}
};
template<template<int> class Model>
int read(Model<7> x) { return x.get(); }

Tag<7> seven;
Measure global(seven);
int main() {
    Measure<7> *p = &global;
    Double<7> twice;
    Measure m{twice};
    if (p->value != 7 || m.value != 14) return 1;
    if (read(seven) != 7 || read(twice) != 14 || read<Tag>(seven) != 7) return 2;
    int target = 1;
    Tag<42> key;
    Packet packet(&target, 3, key);
    Packet<int *> *typed = &packet;
    if (typed->data != &target || typed->code != 45) return 3;
    Double<42> second;
    Packet another(&target, 3, second);
    return another.code != 87;
}
