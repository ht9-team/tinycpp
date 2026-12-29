#include "static-members.h"
int Meter::offset = unit;
int Meter::add(int n) { return count += n; }
int *other_count() { return &Meter::count; }
const int *other_limit() { return &Meter::limit; }
