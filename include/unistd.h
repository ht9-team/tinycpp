#ifndef TCPP_UNISTD_H
#define TCPP_UNISTD_H
#include <stddef.h>
typedef long ssize_t;
typedef int pid_t;
#define STDERR_FILENO 2
extern "C" int isatty(int);
extern "C" ssize_t read(int, void *, size_t);
extern "C" ssize_t write(int, const void *, size_t);
extern "C" int close(int);
extern "C" int unlink(const char *);
extern "C" int rmdir(const char *);
extern "C" pid_t fork();
extern "C" int execv(const char *, char **);
extern "C" void _exit(int);
#endif
