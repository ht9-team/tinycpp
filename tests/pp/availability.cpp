#ifndef __has_include
#error missing feature detection
#endif
#define HEADER(x) <x.h>
#define LOCAL "include/nested.h"
#if !defined(__has_include) || !__has_include(LOCAL) || !__has_include(HEADER(value))
#error macro header lookup
#endif
#if __has_include(<tinycpp-absent.h>) || __has_include("absent.h")
#error missing header reported present
#elif not __has_include(<value.h>) or not __has_include("include/nested.h")
#error elif lookup
#endif
#ifdef ANSWER
#error probe expanded the header
#endif
#if 0xffffffff < -1 || (1 << 40) != 1099511627776 || 0xffffffffU + 1 != 4294967296
#error incorrect preprocessor integer width
#endif
#include <value.h>
int main() { return half(ANSWER) != 21; }
