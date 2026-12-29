#ifndef TCPP_LINK_H
#define TCPP_LINK_H
#include "tcpp.h"

// Borrow all object buffers through the synchronous link operation.
bool link_linux(ObjectImage *objects, size_t count, bool no_runtime,
                ObjectImage *output, const char **error);
#endif
