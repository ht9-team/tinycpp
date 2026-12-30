#include "inline.h"
const int *other_upper() { return upper; }
const int *other_limits() { return Reader::limits; }
const int *other_third() { return third_limit; }
int *other_address() { return &shared_value; }
int other_increment() { return increment(); }
