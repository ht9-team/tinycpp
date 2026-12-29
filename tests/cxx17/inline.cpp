#include "inline.h"
int *other_address() { return &shared_value; }
int other_increment() { return increment(); }
