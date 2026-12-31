#include <measure.h>

// This archive member deliberately exports only weak template definitions.
template bool Threshold::above<int>(int) const;
template bool Threshold::above<int>(int *) const;

template<class A> template<class B>
bool Range<A>::allows(B value) const { return value <= limit; }
template bool Range<int>::allows<long>(long) const;

template<class V, template<class> class Input>
int adjusted(const Input<V> &reading) {
    if constexpr (sizeof(Input<V>) == sizeof(V)) return reading.value;
    else return reading.value * reading.factor;
}
template int adjusted<int, Raw>(const Raw<int> &);
template int adjusted<int, Scaled>(const Scaled<int> &);

template<class T> T RunningSum<T>::value = 0;
template struct RunningSum<int>;
