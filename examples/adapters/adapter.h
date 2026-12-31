#pragma once
#include <utility>

struct Counter {
    using value_type = int;
    int value;
    int add(int &amount) { value += amount; return value; }
    int add(int &&amount) { value += 2 * amount; return value; }
};

template<class C> int adjust(C &counter, typename C::value_type amount);
extern template int adjust<Counter>(Counter &, int);

template<class C, class T> int relay(C &counter, T &&amount) {
    return counter.add(std::forward<T>(amount));
}

template<int N> struct Capacity { int used; };
template<int... Sizes> int available(Capacity<(0 + ... + Sizes)> block);
extern template int available<16, 32>(Capacity<48>);

template<class C, int(C::*M)(int &)> int apply_member(C &counter, int n);
extern template int apply_member<Counter, &Counter::add>(Counter &, int);

int adjusted_capacity(int used);

// The library supplies the fixed channel, the client supplies the payload.
template<class R, class... A> R on_channel(R (*fn)(int, A...), A... values);
extern template int on_channel<int, long>(int (*)(int, long), long);
