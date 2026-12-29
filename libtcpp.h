#ifndef LIBTCPP_H
#define LIBTCPP_H

#include <stddef.h>

#ifdef __cplusplus
#define TCPP_API extern "C"
#else
#define TCPP_API extern
#endif

enum TCPPStatus {
    TCPP_OK = 0,
    TCPP_INVALID_ARGUMENT,
    TCPP_SOURCE_ERROR,
    TCPP_BUFFER_TOO_SMALL
};

typedef struct TCPPResult {
    size_t size;          /* bytes written or required */
    size_t line;          /* 1-based position on source errors */
    size_t column;
    const char *message;  /* static text owned by the library, NULL on success */
} TCPPResult;

TCPP_API const char *tcpp_version(void);

/* Synchronous. Source need not be NUL-terminated. Pass NULL, 0 for sizing.
   No output bytes are written on failure. All buffers remain caller-owned. */
TCPP_API enum TCPPStatus tcpp_compile_buffer(const char *source, size_t length,
                                    unsigned char *output, size_t capacity,
                                    TCPPResult *result);

#undef TCPP_API
#endif
