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

class Limits {
    static constexpr int sizes[2] = {16, 32};
public:
    static constexpr int total = [] { return sizes[0] + sizes[1]; }();
};
int adjusted_capacity(int used) { return Limits::total - used; }

template<class Result, class... Fields>
Result on_channel(Result (*callback)(int, Fields...), Fields... data) {
    return callback(2, data...);
}
template int on_channel<int, long>(int (*)(int, long), long);
