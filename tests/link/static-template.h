#pragma once

using Counter = int (*)(int);

namespace counters {
template<class T> static int local(T n) {
    static int total;
    return total += n;
}

// The first declaration determines the linkage of the later definition.
template<class T> static int declared(T);
static int before_definition(int n) { return declared(n); }
template<class U> int declared(U n) {
    static int total;
    return total += n;
}

template<class T> inline static int seeded(T seed) {
    static int value = seed;
    return ++value;
}
template int seeded<int>(int);

template<class T> static int special(T n) { return -1; }
template<> int special<int>(int n) {
    static int total;
    return total += n;
}
template<class T> static T cell;
template<class T> constexpr static int twice(T n) { return n + n; }
static_assert(twice(21) == 42);

template<class T> static inline int callback(T n) {
    auto add = [](auto step) { static int total; return total += step; };
    Counter invoke = add;
    if (n == 0) return add(0);
    return invoke(n);
}

template<class T> int shared(T n) {
    static int total;
    return total += n;
}
}

namespace {
int initial;
template<class T> int hidden(T n) {
    static int total = initial;
    return total += n;
}
}
template<class T> static int imported(T n) { return initial + n; }

Counter library_local();
Counter library_declared();
Counter library_seeded();
Counter library_callback();
Counter library_shared();
Counter library_special();
Counter library_hidden();
int *library_cell();
int library_before();
int library_update(int n);
