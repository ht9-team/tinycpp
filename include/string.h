#ifndef TCPP_STRING_H
#define TCPP_STRING_H
#include <stddef.h>
extern "C" void *memset(void *, int, size_t);
extern "C" void *memcpy(void *, const void *, size_t);
extern "C" void *memmove(void *, const void *, size_t);
extern "C" const void *memchr(const void *, int, size_t);
extern "C" int memcmp(const void *, const void *, size_t);
extern "C" size_t strlen(const char *);
extern "C" int strcmp(const char *, const char *);
extern "C" const char *strrchr(const char *, int);
extern "C" char *strcpy(char *, const char *);
extern "C" char *strcat(char *, const char *);
extern "C" char *strerror(int);
extern "C" int strncmp(const char *, const char *, size_t);
#endif
