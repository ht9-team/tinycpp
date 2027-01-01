#ifndef TCPP_STDIO_H
#define TCPP_STDIO_H
#include <stddef.h>
#include <stdarg.h>
struct FILE;
#ifdef TCPP_FREESTANDING
#define stdin ((FILE *)1)
#define stdout ((FILE *)2)
#define stderr ((FILE *)3)
#else
extern "C" FILE *stdin;
extern "C" FILE *stdout;
extern "C" FILE *stderr;
#endif
#define EOF (-1)
#define SEEK_SET 0
#define SEEK_END 2
extern "C" FILE *fopen(const char *, const char *);
extern "C" int fclose(FILE *);
extern "C" int fseek(FILE *, long, int);
extern "C" long ftell(FILE *);
extern "C" size_t fread(void *, size_t, size_t, FILE *);
extern "C" size_t fwrite(const void *, size_t, size_t, FILE *);
extern "C" int fflush(FILE *);
extern "C" int rename(const char *, const char *);
extern "C" int puts(const char *);
extern "C" int fgetc(FILE *);
extern "C" int getchar();
extern "C" char *fgets(char *, int, FILE *);
extern "C" int fputc(int, FILE *);
extern "C" int scanf(const char *, ...);
extern "C" int sscanf(const char *, const char *, ...);
extern "C" int printf(const char *, ...);
extern "C" int fprintf(FILE *, const char *, ...);
extern "C" int sprintf(char *, const char *, ...);
extern "C" int snprintf(char *, size_t, const char *, ...);
extern "C" int vsprintf(char *, const char *, va_list);
extern "C" int vsnprintf(char *, size_t, const char *, va_list);
extern "C" int vfprintf(FILE *, const char *, va_list);
#endif
