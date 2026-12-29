#ifndef TCPP_MEM_H
#define TCPP_MEM_H

#include <stdint.h>
#include <stddef.h>

// Zero-filled blocks. No pointer into the function arena may outlive codegen.
struct Block;
struct Arena {
    Block *head;
    void *alloc(size_t bytes);
    void clear();
    ~Arena();
};

struct ObjectImage {
    unsigned char *data;
    size_t size, capacity;
    bool resize(size_t length);
    ~ObjectImage();
};

#endif
