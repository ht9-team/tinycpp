#include "inline.h"
const int *other_limits() { return Reader::limits; }
int *other_address() { return &shared_value; }
int other_increment() { return increment(); }
