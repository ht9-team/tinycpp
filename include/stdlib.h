#ifndef TCPP_STDLIB_H
#define TCPP_STDLIB_H
#include <stddef.h>
extern "C" void *malloc(size_t);
extern "C" void *calloc(size_t, size_t);
extern "C" void *realloc(void *, size_t);
extern "C" void free(void *);
#endif
