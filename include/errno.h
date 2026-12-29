#ifndef TCPP_ERRNO_H
#define TCPP_ERRNO_H
extern "C" int *__errno_location();
#define errno (*__errno_location())
#define ENOENT 2
#define EINTR 4
#define EINVAL 22
#endif
