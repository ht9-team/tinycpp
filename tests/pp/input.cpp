#include <value.h>
#include <value.h>
#include "include/nested.h"
#define LOCAL 4
#if defined(ENABLED) && !defined(DISABLED) && (COUNT * 2 == 6)
#define EXPECTED SCALE(half(ANSWER), 2)
#elif COUNT == 8
#define EXPECTED 88
#else
#error missing flags
#endif
#undef LOCAL
#ifdef LOCAL
#error undef failed
#endif
#if 0 && (4 / 0)
#error no short circuit
#endif
int main() { return EXPECTED; }
