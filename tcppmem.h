#ifndef TCPP_MEM_H
#define TCPP_MEM_H

#include <stdint.h>
#include <stddef.h>

// Zero-filled blocks. Retained constexpr bodies transfer their whole arena.
struct Block;
struct Arena {
    Block *head;
    void *alloc(size_t bytes);
    void absorb(Arena *source);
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
