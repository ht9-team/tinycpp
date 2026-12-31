#include "weight.h"
int add_sample(int a, long b) { return weight<1>(a, b); }
int add_weighted(int a, long b) { return weighted(Factors<2, 3>{}, a, b); }
