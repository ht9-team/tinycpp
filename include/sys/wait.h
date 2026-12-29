#ifndef TCPP_WAIT_H
#define TCPP_WAIT_H
#include <unistd.h>
extern "C" pid_t waitpid(pid_t, int *, int);
#define WIFEXITED(s) (((s) & 127) == 0)
#define WEXITSTATUS(s) (((s) >> 8) & 255)
#define WIFSIGNALED(s) (((s) & 127) != 0 && ((s) & 127) != 127)
#define WTERMSIG(s) ((s) & 127)
#endif
