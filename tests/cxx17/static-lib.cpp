#include "static-members.h"
int Meter::offset = unit;
int Meter::add(int n) { return count += n; }
int *other_count() { return &Meter::count; }
const int *other_limit() { return &Meter::limit; }
const long Meter::bias;
const long *other_bias() { return &Meter::bias; }
