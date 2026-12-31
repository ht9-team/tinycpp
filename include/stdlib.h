#ifndef TCPP_STDLIB_H
#define TCPP_STDLIB_H
#include <stddef.h>
extern "C" void *malloc(size_t);
extern "C" void *calloc(size_t, size_t);
extern "C" void *aligned_alloc(size_t, size_t);
extern "C" void *realloc(void *, size_t);
extern "C" void free(void *);
extern "C" void abort();
extern "C" char *getenv(const char *);
extern "C" char *mkdtemp(char *);
extern "C" int mkstemp(char *);
#endif
