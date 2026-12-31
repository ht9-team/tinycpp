#include "adapter.h"
template<class U> int adjust(U &counter, typename U::value_type amount) {
    return relay(counter, amount);
}
template int adjust<Counter>(Counter &, int);

template<int... N> int available(Capacity<(0 + ... + N)> block) {
    return (0 + ... + N) - block.used;
}
template int available<16, 32>(Capacity<48>);

template<class X, int(X::*Fn)(int &)> int apply_member(X &counter, int n) {
    return (counter.*Fn)(n);
}
template int apply_member<Counter, &Counter::add>(Counter &, int);
