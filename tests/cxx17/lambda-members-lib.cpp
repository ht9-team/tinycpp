#include "lambda-members.h"

Hook *other_slot() { return &Pipeline<int>::apply; }
int update_total(int x) { return Pipeline<int>::total += x; }
int run_hook(int x) { return Pipeline<int>::apply(x); }
