#include <measure.h>

// This archive member deliberately exports only weak template definitions.
template bool Threshold::above<int>(int) const;
template bool Threshold::above<int>(int *) const;

template<class A> template<class B>
bool Range<A>::allows(B value) const { return value <= limit; }
template bool Range<int>::allows<long>(long) const;
