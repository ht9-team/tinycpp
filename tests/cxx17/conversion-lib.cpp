#include "conversion-abi.h"

Missing::operator NullResult() const { ++*calls; return nullptr; }
Measure::operator long() const & { return n; }
Measure::operator double() && { return n + 0.5; }
Address::operator int *() const { return p; }
