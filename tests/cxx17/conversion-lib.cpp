#include "conversion-abi.h"

Missing::operator NullResult() const { ++*calls; return nullptr; }
Measure::operator long() const & { return n; }
Measure::operator double() && { return n + 0.5; }
Address::operator int *() const { return p; }
Cell::operator int &() & { return n; }
Cell::operator const int &() const & { return n; }
MovableCell::operator int &&() && { return static_cast<int &&>(*p); }
View::operator Item &() const { return *item; }
ItemSource::operator Item() const { return Item{n}; }
